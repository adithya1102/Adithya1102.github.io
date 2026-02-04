#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ESP32QRCodeReader.h>

#include "secrets.h"
#include "camera_pins.h"

// Hardware Pin Definitions
#define MOTOR_PIN 12
#define LED_PIN 33

// API Endpoint
const char* api_url = "https://api.qikserve.com/verify";

// Initialize QR Reader with AI Thinker model (standard ESP32-CAM)
ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

void connectToWiFi() {
  Serial.print("Connecting to WiFi...");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nConnected to WiFi");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nFailed to connect to WiFi");
  }
}

String escapeJson(String value) {
    String escaped = "";
    for (unsigned int i = 0; i < value.length(); i++) {
        char c = value.charAt(i);
        if (c == '"') escaped += "\\\"";
        else if (c == '\\') escaped += "\\\\";
        else if (c == '\b') escaped += "\\b";
        else if (c == '\f') escaped += "\\f";
        else if (c == '\n') escaped += "\\n";
        else if (c == '\r') escaped += "\\r";
        else if (c == '\t') escaped += "\\t";
        else escaped += c;
    }
    return escaped;
}

void onSuccess() {
    Serial.println("Verification Successful. Printing ticket...");

    // Trigger Motor (GPIO 12) HIGH for 2000ms
    digitalWrite(MOTOR_PIN, HIGH);
    delay(2000);
    digitalWrite(MOTOR_PIN, LOW);

    // Blink LED (GPIO 33) twice
    // Active LOW: LOW is ON, HIGH is OFF
    for(int i=0; i<2; i++) {
        digitalWrite(LED_PIN, LOW); // ON
        delay(200);
        digitalWrite(LED_PIN, HIGH); // OFF
        delay(200);
    }
}

void onFailure() {
    Serial.println("Verification Failed / Invalid Token.");

    // Blink LED rapidly for 5 seconds
    unsigned long startTime = millis();
    while (millis() - startTime < 5000) {
        digitalWrite(LED_PIN, LOW); // ON
        delay(100);
        digitalWrite(LED_PIN, HIGH); // OFF
        delay(100);
    }
}

void verifyToken(String token) {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("WiFi not connected, cannot verify.");
        // Attempt reconnect before giving up? The loop handles reconnects.
        // Failing here is safer than blocking indefinitely.
        return;
    }

    WiFiClientSecure client;
    client.setInsecure(); // Skip certificate validation for simplicity/compatibility

    HTTPClient http;

    Serial.print("Connecting to API: ");
    Serial.println(api_url);

    if (http.begin(client, api_url)) {
        http.addHeader("Content-Type", "application/json");

        String payload = "{\"token\": \"" + escapeJson(token) + "\"}";

        Serial.print("Sending payload: ");
        Serial.println(payload);

        int httpResponseCode = http.POST(payload);

        Serial.print("HTTP Response code: ");
        Serial.println(httpResponseCode);

        if (httpResponseCode == 200) {
            onSuccess();
        } else {
             // 403 or any other error
             Serial.println("Token Rejected or API Error");
             onFailure();
        }

        http.end();
    } else {
        Serial.println("Unable to connect to API server");
        onFailure();
    }
}

void setup() {
  Serial.begin(115200);
  Serial.println("Booting QR Validator...");

  // Initialize GPIOs
  // GPIO 12 is a strapping pin (MTDI). Ensure it's LOW at boot if possible,
  // but here we are in setup(), boot is done.
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // LED OFF (Active LOW)

  // Initialize QR Reader
  // The library handles camera init.
  reader.setup();

  Serial.println("Camera Initialized.");

  // Connect to WiFi
  connectToWiFi();

  // Start QR Scanning
  reader.begin();
  Serial.println("QR Scanning Started.");
}

void loop() {
  // Auto-reconnect Wi-Fi logic
  if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi disconnected. Attempting reconnect...");
      connectToWiFi();
  }

  struct QRCodeData qrCodeData;

  // Scan for QR code
  if (reader.receiveQrCode(&qrCodeData, 100)) {
    Serial.println("QR Code Detected");
    if (qrCodeData.valid) {
        String token = (const char*)qrCodeData.payload;
        if (token.length() > 0) {
            Serial.print("Token Found: ");
            Serial.println(token);
            verifyToken(token);
        }
    } else {
        Serial.println("Invalid QR Data");
    }

    // Slight delay to prevent immediate re-scanning of the same code
    // (though verification delay usually covers this)
    delay(1000);
  }
}
