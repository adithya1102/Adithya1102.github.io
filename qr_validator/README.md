# QR Validator - ESP32-CAM

This is an Arduino sketch for the ESP32-CAM module acting as a QR code validator.

## Requirements

*   **Hardware**: ESP32-CAM module (AI-Thinker model).
*   **Libraries**:
    *   `ESP32QRCodeReader` (Author: alvarowolfx). Available in the Arduino Library Manager.
    *   `WiFi` (Standard ESP32 library).
    *   `WiFiClientSecure` (Standard ESP32 library).

## Configuration

1.  Open `secrets.h` and update the `WIFI_SSID` and `WIFI_PASSWORD` with your network credentials.
2.  The API endpoint is configured in `qr_validator.ino` as `https://api.qikserve.com/verify`.

## Pinout

*   **Camera**: Standard AI-Thinker pinout (defined in `camera_pins.h`).
*   **Motor Driver**: GPIO 12 (Active HIGH).
*   **Onboard LED**: GPIO 33 (Active LOW usually, but code handles blinking).

## Functionality

1.  Connects to Wi-Fi.
2.  Scans for QR codes.
3.  On detection, sends the payload to the API.
4.  If valid (HTTP 200):
    *   Activates Motor for 2 seconds.
    *   Blinks LED twice.
5.  If invalid (HTTP 403):
    *   Blinks LED rapidly for 5 seconds.
