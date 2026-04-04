#define TINY_GSM_MODEM_SIM800
#include <TinyGsmClient.h>
#include <TinyGPS++.h>
#include <SPI.h>
#include <LoRa.h>
#include <Wire.h>
#include <MPU6050.h>
#include <Adafruit_NeoPixel.h>
#include <BluetoothSerial.h>
#include <Preferences.h>

// Set to 0 for battery use, 1 for PC testing
#define DEBUG 1 

#if DEBUG
  #define DEBUG_PRINTLN(x) Serial.println(x)
#else
  #define DEBUG_PRINTLN(x)
#endif

// ─── PIN DEFINITIONS ───────────────────────────────────────────────
#define SOS_BUTTON    15   
#define VIBRATION     32  
#define LED_PIN       4   
#define LORA_SS       5   
#define LORA_RST      14  
#define LORA_DIO0     2   
#define SIM_RX        17  
#define SIM_TX        16  
#define GPS_RX        25  
#define GPS_TX        26  

// ─── OBJECTS ───────────────────────────────────────────────────────
BluetoothSerial SerialBT;
Preferences prefs;
HardwareSerial simSerial(2);   
HardwareSerial gpsSerial(1);   
TinyGsm modem(simSerial);
TinyGPSPlus gps;
MPU6050 mpu;
Adafruit_NeoPixel led(1, LED_PIN, NEO_GRB + NEO_KHZ800);

// ─── STATE VARIABLES ───────────────────────────────────────────────
String phoneNumber   = "+910000000000";
String message       = "Emergency! I need help.";
int    mode          = 1;
bool   isLoRaReady   = false;
bool   lastBtnState  = HIGH;
unsigned long buttonPressStart = 0;
unsigned long lastModeSwitchTime = 0;
bool   btnCurrentlyPressed = false;
bool   isLedOn       = false;
unsigned long ledTurnOffTime = 0;
bool   isFallWaiting = false;
unsigned long fallDetectedTime = 0;
unsigned long lastVibrateToggle = 0;
bool   motorState    = false;
bool   freeFallPhase = false;
unsigned long freeFallStart = 0;

// ─── PROTOTYPES ───────────────────────────────────────────────────
void checkBluetooth();
void detectButtonPress();
void setLED(uint8_t r, uint8_t g, uint8_t b, int duration = 2000);
void setLEDByMode(int m);
void handleLEDTimer();
void sendSOS();
void sendLoRaBeacon();
void checkFall();
void handleFallAlarm();
void updateGPS();
String getLocation();

// ─── SETUP ─────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("--- DEBUG START ---");

  pinMode(SOS_BUTTON, INPUT_PULLUP); 
  pinMode(VIBRATION, OUTPUT);
  digitalWrite(VIBRATION, LOW);

  led.begin();
  led.setPixelColor(0, led.Color(255, 255, 255)); 
  led.show();
  Serial.println("1. LED White - OK");

  Serial.println("2. Initializing Bluetooth...");
  SerialBT.begin("SafetyBand");

  Serial.println("3. Initializing SIM800L...");
  simSerial.begin(9600, SERIAL_8N1, SIM_RX, SIM_TX);
  if(modem.init()) {
    Serial.println("   SIM800L OK");
  } else {
    Serial.println("   SIM800L FAILED");
  }

  Serial.println("4. Initializing LoRa...");
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);
  if (LoRa.begin(865E6)) {
    Serial.println("   LoRa OK");
    isLoRaReady = true; 
  } else {
    Serial.println("   LoRa FAILED");
  }

  Serial.println("5. Initializing GPS...");
  gpsSerial.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);

  Serial.println("6. Initializing MPU6050...");
  Wire.begin(21, 22);
  Wire.setClock(100000);
  mpu.initialize();
  if(!mpu.testConnection()) {
    Serial.println("   MPU6050 FAILED");
  }

  prefs.begin("safety", false);
  mode = prefs.getInt("mode", 1);
  phoneNumber = prefs.getString("num", "+910000000000");
  message = prefs.getString("msg", "Emergency! I need help.");

  Serial.println("--- SETUP COMPLETE ---");
  setLEDByMode(mode); 
}

// ─── MAIN LOOP ─────────────────────────────────────────────────────
void loop() {
  updateGPS();
  checkBluetooth();
  detectButtonPress();
  handleLEDTimer();
  handleFallAlarm();
  
  if (mode == 2) sendLoRaBeacon();
  if (mode == 3) checkFall();
}

// ─── BUTTON LOGIC ──────────────────────────────────────────────────
void detectButtonPress() {
  bool currentState = digitalRead(SOS_BUTTON);
  unsigned long now = millis();

  if (lastBtnState == HIGH && currentState == LOW) {
    buttonPressStart = now;
    lastModeSwitchTime = now; 
    btnCurrentlyPressed = true;

    // Canceling the fall alarm
    if (isFallWaiting) {
      isFallWaiting = false;
      digitalWrite(VIBRATION, LOW);
      btnCurrentlyPressed = false;
      led.clear(); led.show();
      
      // Reset the fall timer to give the MPU6050 a 5-second cooldown
      // so picking it up doesn't immediately trigger another fall
      fallDetectedTime = millis(); 
    }
  }

  if (currentState == LOW && btnCurrentlyPressed) {
    unsigned long heldTime = now - buttonPressStart;
    if (heldTime > 300) setLEDByMode(mode);

    if (heldTime >= 3000 && (now - lastModeSwitchTime >= 3000)) {
      mode = (mode >= 3) ? 1 : mode + 1;
      prefs.putInt("mode", mode);
      setLEDByMode(mode); 
      lastModeSwitchTime = now; 
      digitalWrite(VIBRATION, HIGH); delay(50); digitalWrite(VIBRATION, LOW);
    }
  }

  if (lastBtnState == LOW && currentState == HIGH) {
    unsigned long duration = now - buttonPressStart;
    if (btnCurrentlyPressed && duration < 3000 && duration > 50) {
      if (mode == 1) sendSOS(); 
    }
    btnCurrentlyPressed = false;
    ledTurnOffTime = millis() + 2000; 
  }
  
  // Safely update state every loop
  lastBtnState = currentState;
}

// ─── BLUETOOTH RECEIVER ───────────────────────────────────────────
void checkBluetooth() {
  if (!SerialBT.available()) return;

  String data = SerialBT.readStringUntil('\n');
  data.trim();

  if (data.length() == 0) return;

  // ---- PHONE NUMBER ----
  if (data.startsWith("NUM:")) {
    phoneNumber = data.substring(4);
    prefs.putString("num", phoneNumber);
    SerialBT.println("ACK:PHONE_SAVED");
  } 

  // ---- MESSAGE ----
  else if (data.startsWith("MSG:")) {
    message = data.substring(4);
    message.trim();
    prefs.putString("msg", message);
    SerialBT.println("ACK:MSG_SAVED");
  }

  // ---- MODE CONTROL ----
  else if (data.startsWith("MODE:")) {
    int newMode = data.substring(5).toInt();

    if (newMode >= 1 && newMode <= 3) {
      mode = newMode;
      prefs.putInt("mode", mode);
      setLEDByMode(mode);

      SerialBT.println("ACK:MODE_SET_" + String(mode));
      DEBUG_PRINTLN("Mode changed to: " + String(mode));
    } else {
      SerialBT.println("ERR:INVALID_MODE");
    }
  }
}

// ─── LED FEEDBACK ──────────────────────────────────────────────────
void setLEDByMode(int m) {
  if (m == 1) setLED(255, 0, 0);     // Red
  if (m == 2) setLED(0, 255, 255);   // Cyan
  if (m == 3) setLED(0, 255, 0);     // Green
}

void setLED(uint8_t r, uint8_t g, uint8_t b, int duration) {
  led.setPixelColor(0, led.Color(r, g, b));
  led.show();
  isLedOn = true;
  ledTurnOffTime = millis() + duration; 
}

void handleLEDTimer() {
  if (isLedOn && !isFallWaiting && millis() > ledTurnOffTime && !btnCurrentlyPressed) {
    led.clear();
    led.show();
    isLedOn = false;
  }
}

// ─── FALL DETECTION ────────────────────────────────────────────────
void checkFall() {
  // 5-second cooldown to prevent physical movement of canceling 
  // from triggering a brand new fall immediately.
  if (isFallWaiting || (millis() - fallDetectedTime < 5000)) return;

  int16_t ax, ay, az;
  mpu.getAcceleration(&ax, &ay, &az);
  float mag = sqrt(pow(ax/16384.0,2) + pow(ay/16384.0,2) + pow(az/16384.0,2));
  
  if (mag < 0.4 && !freeFallPhase) { 
    freeFallPhase = true; 
    freeFallStart = millis(); 
  }
  
  if (freeFallPhase) {
    unsigned long elapsed = millis() - freeFallStart;
    if (mag > 2.5 && elapsed > 80) { 
      freeFallPhase = false; 
      isFallWaiting = true; 
      fallDetectedTime = millis(); 
      lastVibrateToggle = millis(); 
    }
    if (elapsed > 500) freeFallPhase = false;
  }
}

void handleFallAlarm() {
  if (!isFallWaiting) return;
  
  unsigned long elapsed = millis() - fallDetectedTime;

  // --- Orange Blinking Logic (10 seconds) ---
  if ((elapsed % 1000) < 500) {
    led.setPixelColor(0, led.Color(255, 100, 0)); // Orange ON
  } else {
    led.setPixelColor(0, led.Color(0, 0, 0));     // OFF
  }
  led.show();

  // --- Vibrate Logic ---
  if (millis() - lastVibrateToggle >= 1000) { 
    motorState = !motorState; 
    digitalWrite(VIBRATION, motorState ? HIGH : LOW); 
    lastVibrateToggle = millis(); 
  }
  
  // --- 10 Second Warning Time ---
  if (elapsed >= 10000) { 
    isFallWaiting = false; 
    digitalWrite(VIBRATION, LOW); 
    led.clear(); led.show();
    sendSOS(); 
  }
}

// ─── SENDING SOS ───────────────────────────────────────────────────
void sendSOS() {
  String activeMessage = (mode == 3) ? "FALL DETECTED!" : message;
  String fullMessage = activeMessage + "  " + getLocation();
  
  if (modem.sendSMS(phoneNumber, fullMessage)) {
    setLED(128, 0, 128, 3000); // Purple confirmation
    for (int i = 0; i < 3; i++) { 
      digitalWrite(VIBRATION, HIGH); delay(200); 
      digitalWrite(VIBRATION, LOW); delay(200); 
    }
  }
}

// ─── LORA BEACON ───────────────────────────────────────────────────
void sendLoRaBeacon() {
  if (!isLoRaReady) return;
  static unsigned long lastLoRa = 0;
  if (millis() - lastLoRa < 5000) return;
  lastLoRa = millis();
  
  LoRa.beginPacket(); 
  LoRa.print("SOS|" + phoneNumber + "|" + getLocation()); 
  LoRa.endPacket(true); 
}

// ─── GPS UTILS ─────────────────────────────────────────────────────
void updateGPS() { 
  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read()); 
  }
}

String getLocation() {
  if (gps.location.isValid()) {
    return "https://maps.google.com/?q=" + String(gps.location.lat(), 6) + "," + String(gps.location.lng(), 6);
  }
  return "Location unavailable";
}
