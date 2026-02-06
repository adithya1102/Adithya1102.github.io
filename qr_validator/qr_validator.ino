#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include "secrets.h"
#include "camera_pins.h"
#include <ESP32QRCodeReader.h>

// Hardware Definitions
#define MOTOR_PIN 12
#define LED_PIN 33

// API Endpoint
const char* api_url = "https://api.qikserve.com/verify";

// Global Objects
// Assuming the library uses an enum or integer for camera model
ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

// Function Prototypes
void connectToWiFi();
void verifyToken(String token);
void onSuccess();
void onInvalid();
String escapeJson(String text);

void setup() {
  Serial.begin(115200);

  // Initialize GPIOs
  // GPIO 12 (Motor): Active HIGH. Initialize LOW.
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  // GPIO 33 (LED): Active LOW (Onboard). Initialize HIGH (OFF).
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);

  // Connect to WiFi
  connectToWiFi();

  // Initialize QR Reader
  Serial.println("Initializing QR Code Reader...");
  reader.setup();
  // reader.setDebug(true);
  Serial.println("QR Code Reader Initialized.");
}

void loop() {
  // Auto-reconnect WiFi
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi lost. Reconnecting...");
    connectToWiFi();
  }

  // Scan for QR Code
  struct QRCodeData qrCodeData;
  if (reader.receiveQrCode(&qrCodeData, 100)) {
    if (qrCodeData.valid) {
      // Extract payload
      String payload = (const char*)qrCodeData.payload;
      Serial.print("QR Detected: ");
      Serial.println(payload);

      verifyToken(payload);

      // Delay to prevent re-reading the same code immediately
      // The feedback actions (onSuccess/onInvalid) are blocking, so this is just extra safety
      delay(1000);
    }
  }
}

void connectToWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");

  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 10000) {
    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi Connected.");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nWiFi Connection Failed. Will retry in loop.");
  }
}

void verifyToken(String token) {
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClientSecure client;
    client.setInsecure(); // Skip certificate validation as per requirements

    HTTPClient http;

    // Construct JSON Payload manually
    // {"token": "value"}
    String jsonPayload = "{\"token\":\"" + escapeJson(token) + "\"}";

    Serial.println("Sending POST to " + String(api_url));

    if (http.begin(client, api_url)) {
      http.addHeader("Content-Type", "application/json");

      int httpCode = http.POST(jsonPayload);

      if (httpCode > 0) {
        Serial.printf("HTTP Response code: %d\n", httpCode);

        if (httpCode == 200) {
          onSuccess();
        } else if (httpCode == 403) {
          onInvalid();
        } else {
          Serial.printf("Unexpected HTTP Code: %d. Treating as error.\n", httpCode);
          // Optional: Blink differently or do nothing
        }
      } else {
        Serial.printf("HTTP POST failed, error: %s\n", http.errorToString(httpCode).c_str());
      }
      http.end();
    } else {
      Serial.println("Unable to connect to server");
    }
  } else {
    Serial.println("WiFi not connected, cannot verify token.");
  }
}

void onSuccess() {
  Serial.println("Token Valid. Printing Ticket...");

  // Blink LED twice
  for (int i = 0; i < 2; i++) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(200);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(200);
  }

  // Trigger Motor (GPIO 12 HIGH for 2000ms)
  digitalWrite(MOTOR_PIN, HIGH);
  delay(2000);
  digitalWrite(MOTOR_PIN, LOW);

  Serial.println("Done.");
}

void onInvalid() {
  Serial.println("Token Invalid!");

  // Blink LED rapidly for 5 seconds
  unsigned long startTime = millis();
  while (millis() - startTime < 5000) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(100);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(100);
  }
  Serial.println("Done.");
}

String escapeJson(String text) {
  String escaped = "";
  for (unsigned int i = 0; i < text.length(); i++) {
    char c = text[i];
    switch (c) {
      case '"': escaped += "\\\""; break;
      case '\\': escaped += "\\\\"; break;
      case '\b': escaped += "\\b"; break;
      case '\f': escaped += "\\f"; break;
      case '\n': escaped += "\\n"; break;
      case '\r': escaped += "\\r"; break;
      case '\t': escaped += "\\t"; break;
      default: escaped += c; break;
    }
  }
  return escaped;
}
