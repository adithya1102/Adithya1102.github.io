#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <ESP32QRCodeReader.h>
#include "secrets.h"

// Hardware Configuration
#define MOTOR_PIN 12      // Active HIGH
#define LED_PIN 33        // Active LOW (Onboard LED)

// API Configuration
const char* api_host = "api.qikserve.com";
const char* api_path = "/verify";
const int api_port = 443;

// Global Objects
ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

void setupWiFi();
void handleQrCode(String token);
void performSuccessSequence();
void performFailureSequence();
String escapeJson(String input);

void setup() {
  Serial.begin(115200);
  Serial.println("QR Validator Booting...");

  // Initialize GPIOs
  // Note: GPIO 12 is a strapping pin. Ensure it is not pulled HIGH during boot.
  // We initialize it here after boot.
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW); // Ensure motor is OFF

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // LED OFF (Active LOW)

  // Initialize WiFi
  setupWiFi();

  // Initialize QR Reader
  // ESP32QRCodeReader handles camera initialization
  Serial.println("Initializing Camera and QR Reader...");
  reader.setup();
  reader.begin();
  Serial.println("QR Reader Ready.");
}

void loop() {
  // WiFi Auto-reconnect
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi lost. Reconnecting...");
    WiFi.disconnect();
    WiFi.reconnect();

    // Simple wait loop to avoid hammering
    int retries = 0;
    while (WiFi.status() != WL_CONNECTED && retries < 20) {
      delay(500);
      Serial.print(".");
      retries++;
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED) {
       Serial.println("WiFi Reconnected.");
    }
  }

  // reader.loop() is often required by the library to process background tasks
  // However, receiveQrCode is the main entry point for getting data
  // Check library documentation pattern. Assuming standard pattern:

  struct QRCodeData qrCodeData;
  // Scan for QR code with a small timeout (e.g. 100ms) to keep loop responsive
  if (reader.receiveQrCode(&qrCodeData, 100)) {
    if (qrCodeData.valid) {
      String payload = (const char*)qrCodeData.payload;
      Serial.print("QR Detected: ");
      Serial.println(payload);

      // Stop scanning momentarily to process
      handleQrCode(payload);
    }
  }
}

void setupWiFi() {
  Serial.print("Connecting to WiFi SSID: ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi Connected.");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

void handleQrCode(String token) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Cannot verify: WiFi not connected.");
    return;
  }

  WiFiClientSecure client;
  client.setInsecure(); // Bypass SSL certificate validation

  Serial.println("Connecting to API...");
  if (!client.connect(api_host, api_port)) {
    Serial.println("Connection to API failed.");
    // Optional: Blink rapidly to indicate error, or just return.
    // Requirement 5 says "If API returns 403... Blink rapidly".
    // It doesn't specify connection error. I'll treat it as a failure for feedback.
    performFailureSequence();
    return;
  }

  // Construct JSON Payload
  // Simple manual JSON construction: {"token":"<token>"}
  String jsonPayload = "{\"token\":\"" + escapeJson(token) + "\"}";

  // Send HTTPS POST Request
  client.println("POST " + String(api_path) + " HTTP/1.1");
  client.println("Host: " + String(api_host));
  client.println("Content-Type: application/json");
  client.println("Connection: close");
  client.print("Content-Length: ");
  client.println(jsonPayload.length());
  client.println();
  client.println(jsonPayload);

  // Read Response
  bool headersEnded = false;
  int statusCode = -1;
  String line;

  // Read Status Line
  while (client.connected() || client.available()) {
    if (client.available()) {
      line = client.readStringUntil('\n');
      line.trim();

      if (line.startsWith("HTTP/1.")) {
        // Parse Status Code (e.g., "HTTP/1.1 200 OK")
        int firstSpace = line.indexOf(' ');
        int secondSpace = line.indexOf(' ', firstSpace + 1);
        if (firstSpace > 0 && secondSpace > firstSpace) {
           statusCode = line.substring(firstSpace + 1, secondSpace).toInt();
        } else if (firstSpace > 0) {
           // Fallback if no second space
           statusCode = line.substring(firstSpace + 1).toInt();
        }
        Serial.print("API Response Code: ");
        Serial.println(statusCode);
        break; // We have the status code, that's what we need
      }
    }
  }

  client.stop();

  // Process Result
  if (statusCode == 200) {
    performSuccessSequence();
  } else if (statusCode == 403) {
    performFailureSequence();
  } else {
    Serial.print("Unknown Status: ");
    Serial.println(statusCode);
    performFailureSequence(); // Default to failure
  }
}

void performSuccessSequence() {
  Serial.println("Result: SUCCESS");

  // Turn Motor ON (GPIO 12 HIGH)
  digitalWrite(MOTOR_PIN, HIGH);

  // Blink LED Twice concurrently with the 2000ms Motor ON time
  // Sequence:
  // 0ms: Motor ON, LED ON (Active Low -> LOW)
  // 500ms: LED OFF
  // 1000ms: LED ON
  // 1500ms: LED OFF
  // 2000ms: Motor OFF

  unsigned long startTime = millis();

  // Blink 1 ON
  digitalWrite(LED_PIN, LOW);
  delay(500);

  // Blink 1 OFF
  digitalWrite(LED_PIN, HIGH);
  delay(500);

  // Blink 2 ON
  digitalWrite(LED_PIN, LOW);
  delay(500);

  // Blink 2 OFF
  digitalWrite(LED_PIN, HIGH);
  delay(500); // Reaches ~2000ms

  // Ensure we wait at least the full 2000ms if timing was slightly fast
  while (millis() - startTime < 2000) {
    delay(10);
  }

  // Turn Motor OFF
  digitalWrite(MOTOR_PIN, LOW);
}

void performFailureSequence() {
  Serial.println("Result: FAILURE");
  // Do NOT print (Motor stays LOW)
  digitalWrite(MOTOR_PIN, LOW);

  // Blink LED rapidly for 5 seconds
  // 100ms ON, 100ms OFF
  unsigned long startTime = millis();
  while (millis() - startTime < 5000) {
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
