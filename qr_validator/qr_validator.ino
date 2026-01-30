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

// QR Code Reader Instance
// Assuming AI Thinker model which is standard for ESP32-CAM
ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

// Function Prototypes
void handleSuccess();
void handleFailure();
void verifyToken(String token);
String escapeJson(String raw);

void setup() {
  Serial.begin(115200);
  Serial.println("Starting QR Validator...");

  // Initialize GPIOs
  // GPIO 12 is a strapping pin (MTDI). If pulled HIGH at boot, it sets flash voltage to 1.8V.
  // Ensure it is not floating or pulled high externally during boot if using 3.3V flash.
  // We initialize it LOW here to keep the motor off.
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  // LED_PIN (GPIO 33) is usually active LOW on ESP32-CAM (on-board red LED).
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // Turn OFF (assuming active LOW)

  // Connect to WiFi
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");

  // Wait for connection with a simple timeout/retry loop
  int retryCount = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
    retryCount++;
    if (retryCount > 20) {
      Serial.println("\nWiFi connect timeout. Retrying...");
      retryCount = 0;
    }
  }
  Serial.println("\nWiFi Connected.");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  // Initialize QR Reader
  reader.setup();
  reader.begin();
  Serial.println("QR Reader Initialized. Scanning...");
}

void loop() {
  // Check WiFi connectivity and reconnect if needed
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi lost. Reconnecting...");
    WiFi.disconnect();
    WiFi.reconnect();
    // Wait for connection
    unsigned long startAttempt = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 10000) {
        delay(100);
    }
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("Reconnected.");
    } else {
        Serial.println("Reconnect failed.");
        return; // Skip this loop iteration
    }
  }

  // Scan for QR Codes
  struct QRCodeData qrCodeData;
  // receiveQrCode returns true if a QR code is detected and decoded
  if (reader.receiveQrCode(&qrCodeData, 100)) {
    Serial.println("QR Code Detected!");
    if (qrCodeData.valid) {
      String payload = (const char*)qrCodeData.payload;
      Serial.print("Payload: ");
      Serial.println(payload);

      verifyToken(payload);

      // Add a small delay to prevent double reading immediately or to allow user to remove code
      delay(2000);
    } else {
      Serial.println("Invalid QR Data");
    }
  }
}

// Helper to escape JSON string to prevent injection
String escapeJson(String raw) {
  String escaped = "";
  for (unsigned int i = 0; i < raw.length(); i++) {
    char c = raw[i];
    if (c == '"') escaped += "\\\"";
    else if (c == '\\') escaped += "\\\\";
    else escaped += c;
  }
  return escaped;
}

void verifyToken(String token) {
  WiFiClientSecure client;
  client.setInsecure(); // Skip certificate validation

  HTTPClient https;

  Serial.println("Verifying token with API...");

  if (https.begin(client, API_URL)) {
    https.addHeader("Content-Type", "application/json");

    // Construct JSON payload: {"token": "extracted_token"}
    String jsonPayload = "{\"token\":\"" + escapeJson(token) + "\"}";

    int httpCode = https.POST(jsonPayload);

    if (httpCode > 0) {
      Serial.printf("API Response Code: %d\n", httpCode);

      if (httpCode == 200) {
        handleSuccess();
      } else if (httpCode == 403) {
        Serial.println("Token Invalid (403).");
        handleFailure();
      } else {
        Serial.printf("Unexpected Response: %d\n", httpCode);
        handleFailure(); // Default to failure for other codes
      }
    } else {
      Serial.printf("POST failed, error: %s\n", https.errorToString(httpCode).c_str());
      // Maybe blink differently for network error?
      // Requirement only specifies 403 behavior. We will just log error.
    }

    https.end();
  } else {
    Serial.println("Unable to connect to API");
  }
}

void handleSuccess() {
  Serial.println("Access Granted!");

  // Trigger Motor (GPIO 12 HIGH for 2000ms)
  digitalWrite(MOTOR_PIN, HIGH);
  delay(2000);
  digitalWrite(MOTOR_PIN, LOW);

  // Blink LED twice
  // Assuming Active LOW: LOW is ON, HIGH is OFF
  for (int i = 0; i < 2; i++) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(200);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(200);
  }
}

void handleFailure() {
  Serial.println("Access Denied!");

  // Blink LED rapidly for 5 seconds
  // 5 seconds = 5000ms. Toggle every 100ms.
  unsigned long startTime = millis();
  while (millis() - startTime < 5000) {
    digitalWrite(LED_PIN, !digitalRead(LED_PIN)); // Toggle
    delay(100);
  }
  digitalWrite(LED_PIN, HIGH); // Ensure OFF at end
}
