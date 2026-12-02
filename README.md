# SAFETYBAND

ESP32 firmware for a safety wearable built by Team VISIONGUARDS in 48 hours at Hacksagon 2026 (ABV-IIITM Gwalior), where the team was a national finalist among more than 2,100 registered teams.

The band has one button. In an emergency it sends an SMS with a Google Maps link to the wearer's location, it can raise the alarm by itself after a fall, and when there's no mobile network it can broadcast a LoRa beacon that a rescue team's receiver can pick up.

## Modes

The wearer switches mode by holding the button for 3 seconds, or from a phone over Bluetooth. The LED shows the current mode.

| Mode | LED | What it does |
|---|---|---|
| 1. SOS | Red | A short press sends the saved message and a Google Maps link to the saved phone number by SMS. |
| 2. LoRa beacon | Cyan | Broadcasts `SOS|<phone number>|<location>` on 865 MHz every 5 seconds, for when there's no mobile network. |
| 3. Fall detection | Green | Watches the MPU6050 for a free fall (under 0.4 g) followed by an impact (over 2.5 g). |

After a fall, the band vibrates and blinks orange for 10 seconds. If the wearer presses the button in that time, the alarm is cancelled. If not, it sends a "FALL DETECTED!" SMS with the location. A purple LED and three short vibrations confirm that an SMS went out.

## Setting it up from a phone

The band shows up over Bluetooth as `SafetyBand`. Send it one line at a time:

```text
NUM:+91XXXXXXXXXX     save the emergency contact
MSG:Need help         save the SOS message
MODE:2                switch mode (1, 2 or 3)
```

It replies with `ACK:...` and keeps the settings in flash, so they survive a restart.

## Hardware

| Part | Used for | ESP32 pins |
|---|---|---|
| ESP32 | Controller and Bluetooth | |
| SIM800L | SMS over GSM | RX 17, TX 16 |
| GPS module | Location, read with TinyGPS++ | RX 25, TX 26 |
| LoRa SX1278 (865 MHz) | Off-grid beacon | SS 5, RST 14, DIO0 2 |
| MPU6050 | Fall detection | SDA 21, SCL 22 |
| WS2812 LED | Mode and status | 4 |
| Vibration motor | Alerts | 32 |
| Push button | SOS and mode switch | 15 |

## Building it

Open `VisionGuard - SafetyBand - Hacksagon/SafetyBand_2.0.ino` in the Arduino IDE with the ESP32 board package and these libraries: TinyGSM, TinyGPSPlus, LoRa (Sandeep Mistry), MPU6050, Adafruit NeoPixel. Set `DEBUG` to `0` before running on battery.

## Limits

This is a hackathon prototype. The beacon needs a LoRa receiver in range, and there's no receiver code in this repo.

## Team VISIONGUARDS

Dhruv Mishra, Manann Suneja, Hridyansh Bansal and Kuldeep Singh.
