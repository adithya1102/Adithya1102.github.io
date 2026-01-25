#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ESP32QRCodeReader.h>

#include "secrets.h"

// Hardware Pin Definitions
#define MOTOR_PIN 12
#define LED_PIN 33

// API Configuration
const char* API_URL = "https://api.qikserve.com/verify";

// QR Code Reader Object
// CAMERA_MODEL_AI_THINKER is defined in the library's header or we assume it is available.
// If compilation fails, check board selection or library version.
ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

// Forward Declarations
void onQrCodeTask(void *pvParameters);
void handleQrCode(const char* payload);
void triggerSuccess();
void triggerInvalid();

void setup() {
  Serial.begin(115200);
  Serial.println();

  // Initialize GPIOs
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW); // Motor off

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // LED off (Active LOW for onboard LED)

  // Initialize WiFi
  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

  // Initialize QR Reader
  reader.setup();
  Serial.println("Setup QRCode Reader");

  reader.beginOnCore(1);
  Serial.println("Begin on Core 1");

  // Create QR Code Task
  // Increased stack size to 8KB to safely handle HTTPS operations within the task
  xTaskCreate(onQrCodeTask, "onQrCode", 8 * 1024, NULL, 4, NULL);
}

void loop() {
  // WiFi Auto-reconnect logic
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi Disconnected. Attempting to reconnect...");
    WiFi.disconnect();
    WiFi.reconnect();

    // Wait for reconnection
    unsigned long startAttempt = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 10000) {
        delay(500);
        Serial.print(".");
    }

    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("\nWiFi Reconnected");
    } else {
        Serial.println("\nReconnect failed");
    }
  }
  delay(1000);
}

void triggerSuccess() {
  Serial.println("Action: Access Granted");

  // Trigger Motor Driver (GPIO 12) HIGH for 2000ms
  digitalWrite(MOTOR_PIN, HIGH);
  delay(2000);
  digitalWrite(MOTOR_PIN, LOW);

  // Blink Onboard LED (GPIO 33) twice
  for (int i = 0; i < 2; i++) {
    digitalWrite(LED_PIN, LOW); // ON (Active LOW)
    delay(200);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(200);
  }
}

void triggerInvalid() {
  Serial.println("Action: Access Denied");

  // Blink LED rapidly for 5 seconds
  unsigned long startTime = millis();
  while (millis() - startTime < 5000) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(50);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(50);
  }
}

void handleQrCode(const char* payload) {
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClientSecure client;
    client.setInsecure(); // Note: For strictly secure production, use setCACert() with the root CA.

    HTTPClient http;

    Serial.print("Verifying token: ");
    Serial.println(payload);

    if (http.begin(client, API_URL)) {
      http.addHeader("Content-Type", "application/json");

      // Construct JSON payload
      // Escaping quotes in payload is recommended if it's arbitrary string,
      // but assuming Token ID is safe for simplicity here.
      String jsonPayload = "{\"token\": \"" + String(payload) + "\"}";

      int httpCode = http.POST(jsonPayload);

      if (httpCode > 0) {
        Serial.printf("HTTP Response code: %d\n", httpCode);

        if (httpCode == 200) {
          triggerSuccess();
        } else if (httpCode == 403) {
          triggerInvalid();
        } else {
          Serial.printf("Unexpected HTTP Code: %d\n", httpCode);
        }
      } else {
        Serial.printf("HTTP POST failed, error: %s\n", http.errorToString(httpCode).c_str());
      }
      http.end();
    } else {
      Serial.println("Unable to connect to server");
    }
  } else {
    Serial.println("WiFi not connected, cannot verify token");
  }
}

void onQrCodeTask(void *pvParameters) {
  struct QRCodeData qrCodeData;

  while (true) {
    if (reader.receiveQrCode(&qrCodeData, 100)) {
      if (qrCodeData.valid) {
        Serial.print("Valid payload: ");
        Serial.println((const char *)qrCodeData.payload);

        handleQrCode((const char *)qrCodeData.payload);

        // Delay to avoid immediate re-scan and allow user to move ticket
        vTaskDelay(2000 / portTICK_PERIOD_MS);
      } else {
        Serial.print("Invalid payload: ");
        Serial.println((const char *)qrCodeData.payload);
      }
    }
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}
