#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ESP32QRCodeReader.h>
#include "camera_pins.h"
#include "secrets.h"

// Hardware Pin Definitions
#define MOTOR_PIN 12      // Active HIGH to trigger motor driver
#define LED_PIN 33        // Onboard LED (typically Active LOW on AI Thinker)

// API Configuration
const char* api_url = "https://api.qikserve.com/verify";

// QR Code Reader Instance
// Assuming the library takes the camera model in constructor or setup
ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

// Function Prototypes
void connectToWiFi();
void verifyToken(String token);
void handleSuccess();
void handleInvalid();
String escapeJson(String input);

void setup() {
  Serial.begin(115200);
  Serial.println("\n--- QR Validator Starting ---");

  // Initialize GPIOs
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW); // Ensure motor is off

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // Turn off LED (assuming Active LOW)

  // Connect to Wi-Fi
  connectToWiFi();

  // Initialize QR Reader
  Serial.println("Initializing Camera and QR Reader...");
  reader.setup();

  // Optional: Set debug to see library output
  // reader.setDebug(true);

  Serial.println("System Ready. Scanning...");
}

void loop() {
  // Auto-reconnect Wi-Fi if disconnected
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi disconnected. Reconnecting...");
    connectToWiFi();
  }

  // Scan for QR Code
  struct QRCodeData qrCodeData;
  if (reader.receiveQrCode(&qrCodeData, 100)) {
    Serial.println("QR Code Detected!");
    if (qrCodeData.valid) {
      String payload = (const char*)qrCodeData.payload;
      Serial.print("Payload: ");
      Serial.println(payload);

      // Verify the token
      verifyToken(payload);
    } else {
      Serial.println("Invalid QR Code data.");
    }
  }
}

void connectToWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");

  int retry_count = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
    retry_count++;
    if (retry_count > 20) {
      Serial.println("\nFailed to connect. Retrying...");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      retry_count = 0;
    }
  }
  Serial.println("\nConnected to Wi-Fi.");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

void verifyToken(String token) {
  WiFiClientSecure client;
  client.setInsecure(); // Bypass SSL certificate validation for simplicity/reliability

  HTTPClient http;

  Serial.println("Verifying token with API...");

  // Begin connection
  if (http.begin(client, api_url)) {
    http.addHeader("Content-Type", "application/json");

    // Construct JSON payload manually
    // Basic escaping for the token to prevent JSON injection
    String jsonPayload = "{\"token\": \"" + escapeJson(token) + "\"}";

    int httpResponseCode = http.POST(jsonPayload);

    if (httpResponseCode > 0) {
      Serial.print("API Response: ");
      Serial.println(httpResponseCode);

      if (httpResponseCode == 200) {
        handleSuccess();
      } else if (httpResponseCode == 403) {
        handleInvalid();
      } else {
        Serial.print("Unexpected response: ");
        Serial.println(httpResponseCode);
        // Treat unexpected errors as invalid or ignore?
        // Requirement says "If 403 (Invalid)...".
        // We'll just blink rapidly for other errors too to indicate failure.
        handleInvalid();
      }
    } else {
      Serial.print("Error on sending POST: ");
      Serial.println(httpResponseCode);
      handleInvalid(); // Network error treated as failure
    }
    http.end();
  } else {
    Serial.println("Unable to connect to API server.");
    handleInvalid();
  }
}

// Success Sequence: HTTP 200
void handleSuccess() {
  Serial.println("Token Valid! Printing ticket...");

  // Trigger Motor: GPIO 12 HIGH for 2000ms
  digitalWrite(MOTOR_PIN, HIGH);

  // Blink LED twice while motor is running (or sequentially)
  // Requirement: "Blink the Onboard LED (GPIO 33) twice."
  // Requirement: "Trigger GPIO 12 ... for 2000ms"
  // We can do them concurrently or essentially within the same block.

  // Blink 1
  digitalWrite(LED_PIN, LOW); // ON
  delay(200);
  digitalWrite(LED_PIN, HIGH); // OFF
  delay(200);

  // Blink 2
  digitalWrite(LED_PIN, LOW); // ON
  delay(200);
  digitalWrite(LED_PIN, HIGH); // OFF
  delay(200); // Wait after second blink

  // The blinks took ~800ms (200 * 4). We need to hold the motor for 2000ms total.
  // We have 1200ms left.
  delay(1200);

  digitalWrite(MOTOR_PIN, LOW);
  Serial.println("Print complete.");
}

// Failure Sequence: HTTP 403 (Invalid)
void handleInvalid() {
  Serial.println("Token Invalid! Access Denied.");

  // Blink LED rapidly for 5 seconds
  // Rapid blink: 100ms ON, 100ms OFF = 200ms period.
  // 5000ms / 200ms = 25 cycles.

  for (int i = 0; i < 25; i++) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(100);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(100);
  }
}

String escapeJson(String input) {
  String output = "";
  for (int i = 0; i < input.length(); i++) {
    char c = input.charAt(i);
    if (c == '"') {
      output += "\\\"";
    } else if (c == '\\') {
      output += "\\\\";
    } else if (c == '\b') {
      output += "\\b";
    } else if (c == '\f') {
      output += "\\f";
    } else if (c == '\n') {
      output += "\\n";
    } else if (c == '\r') {
      output += "\\r";
    } else if (c == '\t') {
      output += "\\t";
    } else {
      output += c;
    }
  }
  return output;
}
