#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <ESP32QRCodeReader.h>
#include "secrets.h"

// Define Camera Model
// CAMERA_MODEL_AI_THINKER is standard for ESP32-CAM
#define CAMERA_MODEL_AI_THINKER

// GPIO Definitions
#define MOTOR_PIN 12 // Connected to Motor Driver (Active HIGH)
#define LED_PIN 33   // Onboard LED (Active LOW)

// API Configuration
const char* api_host = "api.qikserve.com";
const char* api_path = "/verify";
const int api_port = 443;

// Global Objects
ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

// Function Prototypes
void validateToken(const char* token);
void blinkLed(int times, int durationMs);
void connectWiFi();

// Task for scanning and processing QR codes
void onQrCodeTask(void *pvParameters) {
  struct QRCodeData qrCodeData;

  while (true) {
    // Ensure Wi-Fi is connected
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("[Task] Wi-Fi disconnected. Reconnecting...");
      connectWiFi();
    }

    // Check for QR Code
    // reader.receiveQrCode blocks for the timeout duration (100ms here)
    if (reader.receiveQrCode(&qrCodeData, 100)) {
      if (qrCodeData.valid) {
        Serial.print("QR Detected. Payload: ");
        String payload = (const char*)qrCodeData.payload;
        Serial.println(payload);

        // Process the token (Blocking verification as per requirements)
        validateToken(payload.c_str());
      } else {
        Serial.println("Invalid QR Code detected (ECC failure or format error).");
      }
    }

    // Small delay to yield to other tasks if necessary, though receiveQrCode yields too.
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}

void setup() {
  // Initialize Serial
  Serial.begin(115200);
  Serial.println("\n--- ESP32-CAM QR Validator Starting ---");

  // Initialize GPIOs
  // GPIO 12: Motor (Active HIGH). Ensure LOW at startup.
  // Note: GPIO 12 is a strapping pin (MTDI). Must be LOW during boot (handled by hardware/circuit).
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  // GPIO 33: Onboard LED (Active LOW). Start OFF (HIGH).
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);

  // Connect to Wi-Fi
  connectWiFi();

  // Initialize Camera & QR Reader
  Serial.println("Initializing QR Reader...");
  reader.setup();
  reader.beginOnCore(1); // Run detection on Core 1 to offload from WiFi/System tasks
  Serial.println("QR Reader Initialized.");

  // Create Task for QR Processing
  // Stack size 4KB should be sufficient for HTTPS stack
  xTaskCreate(onQrCodeTask, "onQrCode", 4 * 1024, NULL, 4, NULL);
}

void loop() {
  // Main loop is empty as the application runs in the FreeRTOS task.
  vTaskDelay(1000 / portTICK_PERIOD_MS);
}

// Function to handle Wi-Fi connection with retry loop
void connectWiFi() {
  Serial.print("Connecting to Wi-Fi SSID: ");
  Serial.println(WIFI_SSID);

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Blink LED slowly while connecting
  while (WiFi.status() != WL_CONNECTED) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(250);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(250);
    Serial.print(".");
  }

  Serial.println("\nWi-Fi Connected.");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  // Ensure LED is OFF
  digitalWrite(LED_PIN, HIGH);
}

// Function to validate token with the API
void validateToken(const char* token) {
  Serial.println("Validating token with API...");

  WiFiClientSecure client;
  client.setInsecure(); // Disable certificate validation for simplicity

  if (!client.connect(api_host, api_port)) {
    Serial.println("Connection to API failed!");
    return;
  }

  // Construct JSON Payload
  // Simple JSON construction: {"token": "THE_TOKEN"}
  String jsonPayload = "{\"token\":\"" + String(token) + "\"}";

  // Send HTTPS POST Request
  client.println(String("POST ") + api_path + " HTTP/1.1");
  client.println(String("Host: ") + api_host);
  client.println("Content-Type: application/json");
  client.println("Connection: close");
  client.print("Content-Length: ");
  client.println(jsonPayload.length());
  client.println();
  client.println(jsonPayload);

  // Read Response Status Line
  // Example: HTTP/1.1 200 OK
  String statusLine = client.readStringUntil('\n');
  Serial.println("API Response: " + statusLine);

  // Simple parsing of status code
  if (statusLine.indexOf("200") > 0) {
    Serial.println(">> Token VALID (200)");

    // 1. Trigger Motor (GPIO 12) HIGH for 2000ms
    Serial.println("Printing Ticket...");
    digitalWrite(MOTOR_PIN, HIGH);
    delay(2000);
    digitalWrite(MOTOR_PIN, LOW);

    // 2. Blink Onboard LED (GPIO 33) twice
    Serial.println("Blinking Success...");
    blinkLed(2, 300); // 2 times, 300ms duration

  } else if (statusLine.indexOf("403") > 0) {
    Serial.println(">> Token INVALID (403)");

    // Blink LED rapidly for 5 seconds
    Serial.println("Blinking Failure...");
    // 5000ms total / (100ms ON + 100ms OFF) = 25 cycles
    blinkLed(25, 100);

  } else {
    Serial.println(">> Unexpected Response Code");
    // Optional: Log body for debugging
    while (client.connected() || client.available()) {
      if (client.available()) {
        String line = client.readStringUntil('\n');
        // Serial.println(line);
      }
    }
  }

  client.stop();
  Serial.println("Validation complete.");
}

// Helper to blink LED
// times: number of blinks
// durationMs: duration of ON and OFF states (half cycle)
void blinkLed(int times, int durationMs) {
  for (int i = 0; i < times; i++) {
    digitalWrite(LED_PIN, LOW); // ON (Active LOW)
    delay(durationMs);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(durationMs);
  }
}
