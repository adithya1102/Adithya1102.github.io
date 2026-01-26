#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ESP32QRCodeReader.h>
#include "secrets.h"

// Define Hardware Pins
// WARNING: GPIO 12 is a Strapping Pin (MTDI). If pulled HIGH during boot,
// the ESP32 might fail to boot (waiting for 1.8V flash).
// Ensure the Motor Driver does not pull this pin HIGH at startup.
#define MOTOR_PIN 12
#define LED_PIN 33

// Motor Active State (Assuming Active HIGH for Motor Driver)
#define MOTOR_ACTIVE HIGH
#define MOTOR_INACTIVE LOW

// LED Active State (Assuming Active LOW for Onboard LED on ESP32-CAM)
#define LED_ACTIVE LOW
#define LED_INACTIVE HIGH

ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

// Function Declarations
void onQrCode(const char* payload);
String escapeJsonString(const String& input);

void setup() {
  Serial.begin(115200);
  Serial.println("QR Validator Starting...");

  // Initialize GPIOs
  // Note: Care must be taken with GPIO 12 during boot.
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, MOTOR_INACTIVE);

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LED_INACTIVE);

  // Connect to Wi-Fi
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi Connected.");

  // Initialize QR Reader
  reader.setup();
  reader.setQRCallback(onQrCode);
  reader.begin();

  Serial.println("Camera Initialized. Scanning...");
}

void loop() {
  // Check Wi-Fi connection and auto-reconnect
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi Lost. Reconnecting...");
    WiFi.disconnect();
    WiFi.reconnect();
    unsigned long startAttempt = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 10000) {
        delay(500);
        Serial.print(".");
    }
    if(WiFi.status() == WL_CONNECTED) {
        Serial.println("\nReconnected.");
    } else {
        Serial.println("\nReconnect failed. Will try again.");
    }
  }

  reader.loop();
  delay(10);
}

void onQrCode(const char* payload) {
  Serial.printf("QR Detected: %s\n", payload);

  if (WiFi.status() == WL_CONNECTED) {
    WiFiClientSecure *client = new WiFiClientSecure;
    if(client) {
      client->setInsecure(); // PRODUCTION NOTE: In real deployment, use client->setCACert(root_ca);

      HTTPClient https;
      String url = "https://api.qikserve.com/verify";

      Serial.print("Sending HTTPS POST to: ");
      Serial.println(url);

      if (https.begin(*client, url)) {
        https.addHeader("Content-Type", "application/json");

        // Construct JSON Payload safely
        String jsonPayload = "{\"token\": \"" + escapeJsonString(String(payload)) + "\"}";

        // This request blocks the camera loop.
        // This is intentional to prevent double-scanning while verifying.
        int httpCode = https.POST(jsonPayload);

        Serial.printf("HTTP Response code: %d\n", httpCode);

        if (httpCode == HTTP_CODE_OK) { // 200
          String response = https.getString();
          Serial.println("Verification Successful.");

          Serial.println("Printing Ticket...");
          digitalWrite(MOTOR_PIN, MOTOR_ACTIVE);

          // Execute Success Sequence (Blocking)
          // Blink LED twice (approx 400ms each cycle = 800ms total)
          // Motor runs for 2000ms total.

          unsigned long motorStart = millis();

          // Blink 1
          digitalWrite(LED_PIN, LED_ACTIVE);
          delay(200);
          digitalWrite(LED_PIN, LED_INACTIVE);
          delay(200);

          // Blink 2
          digitalWrite(LED_PIN, LED_ACTIVE);
          delay(200);
          digitalWrite(LED_PIN, LED_INACTIVE);

          // Wait for remainder of Motor time
          while(millis() - motorStart < 2000) {
            delay(10);
          }

          digitalWrite(MOTOR_PIN, MOTOR_INACTIVE);
          Serial.println("Ticket Printed.");

        } else if (httpCode == 403) {
          Serial.println("Invalid Token (403).");
          // Blink LED rapidly for 5 seconds (Blocking)
          unsigned long startBlink = millis();
          while (millis() - startBlink < 5000) {
            digitalWrite(LED_PIN, LED_ACTIVE);
            delay(100);
            digitalWrite(LED_PIN, LED_INACTIVE);
            delay(100);
          }
        } else {
          Serial.printf("Unexpected HTTP Code: %d\n", httpCode);
        }
        https.end();
      } else {
        Serial.println("Unable to connect to server");
      }
      delete client;
    } else {
      Serial.println("Unable to create client");
    }
  } else {
    Serial.println("Wi-Fi not connected. Cannot verify.");
  }
}

// Simple JSON string escape helper
String escapeJsonString(const String& input) {
  String output = "";
  for (unsigned int i = 0; i < input.length(); i++) {
    char c = input.charAt(i);
    switch (c) {
      case '"': output += "\\\""; break;
      case '\\': output += "\\\\"; break;
      case '\b': output += "\\b"; break;
      case '\f': output += "\\f"; break;
      case '\n': output += "\\n"; break;
      case '\r': output += "\\r"; break;
      case '\t': output += "\\t"; break;
      default:
        // Filter control characters
        if (c >= 0 && c <= 0x1f) {
           // Skip or format as unicode if strictly needed, but usually skipping is safer for simple tokens
        } else {
           output += c;
        }
        break;
    }
  }
  return output;
}
