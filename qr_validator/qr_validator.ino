#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include "ESP32QRCodeReader.h"
#include "secrets.h"
#include "camera_pins.h"

// Hardware Pin Definitions
#define MOTOR_PIN 12
#define LED_PIN 33 // Onboard LED on AI Thinker ESP32-CAM (Active LOW)

// API Configuration
const char* api_url = "https://api.qikserve.com/verify";

// Initialize the QR Reader with the camera model
// We assume the library supports passing the model directly or via config.
// Using generic constructor or setup method as per common usage.
ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

// Function Prototypes
void verifyToken(String token);
void handleSuccess();
void handleFailure();
String escapeJson(String value);

void setup() {
  Serial.begin(115200);
  Serial.println("Starting QR Validator...");

  // Initialize GPIOs
  // GPIO 12: Motor Driver (Active HIGH)
  // Ensure we initialize LOW.
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  // GPIO 33: Onboard LED (Active LOW)
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // Turn OFF

  // Connect to Wi-Fi
  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  // Initialize QR Reader
  reader.setup();
  reader.begin();
  Serial.println("QR Reader initialized and started.");
}

void loop() {
  // Auto-reconnect Wi-Fi if disconnected
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected. Reconnecting...");
    WiFi.disconnect();
    WiFi.reconnect();
    // Wait for connection or timeout?
    // We'll just loop and check again, but let's add a small delay to avoid spamming
    delay(1000);
    return;
  }

  // Scan for QR Code
  struct QRCodeData qrCodeData;
  // receiveQrCode returns true if a QR code was detected and decoded
  if (reader.receiveQrCode(&qrCodeData, 100)) {
    Serial.println("QR Code Detected!");
    if (qrCodeData.valid) {
      String payload = (const char*)qrCodeData.payload;
      Serial.print("Payload: ");
      Serial.println(payload);

      verifyToken(payload);
    } else {
      Serial.println("Invalid QR Code Data");
    }
  }
}

void verifyToken(String token) {
  WiFiClientSecure client;
  client.setInsecure(); // Skip SSL certificate validation for simplicity/robustness in this context

  HTTPClient https;

  Serial.println("Verifying token with API...");

  if (https.begin(client, api_url)) {
    https.addHeader("Content-Type", "application/json");

    // Construct JSON payload manually
    String jsonPayload = "{\"token\":\"" + escapeJson(token) + "\"}";

    int httpCode = https.POST(jsonPayload);

    if (httpCode > 0) {
      Serial.printf("API Response code: %d\n", httpCode);
      String payload = https.getString();
      Serial.println(payload);

      if (httpCode == 200) {
        handleSuccess();
      } else if (httpCode == 403) {
        handleFailure();
      } else {
        Serial.println("Unexpected HTTP Code.");
        // Optional: blink differently for other errors?
        // For now, treat as non-success, maybe do nothing or short blink.
      }
    } else {
      Serial.printf("POST failed, error: %s\n", https.errorToString(httpCode).c_str());
    }

    https.end();
  } else {
    Serial.println("Unable to connect to API");
  }
}

void handleSuccess() {
  Serial.println("Verification Success. Printing ticket...");

  // Trigger Motor (GPIO 12 HIGH for 2000ms)
  digitalWrite(MOTOR_PIN, HIGH);

  // Blink LED twice during the process or concurrently?
  // "Trigger ... to HIGH for 2000ms ... Blink ... twice."
  // We can do them in sequence or overlap.
  // Let's turn motor ON, then blink while waiting.

  // Blink 1
  digitalWrite(LED_PIN, LOW); // ON
  delay(250);
  digitalWrite(LED_PIN, HIGH); // OFF
  delay(250);

  // Blink 2
  digitalWrite(LED_PIN, LOW); // ON
  delay(250);
  digitalWrite(LED_PIN, HIGH); // OFF
  delay(250);

  // Remaining delay to reach 2000ms (1000ms passed in blinks)
  delay(1000);

  digitalWrite(MOTOR_PIN, LOW);
  Serial.println("Ticket printed.");
}

void handleFailure() {
  Serial.println("Verification Failed (403). Blinking LED...");

  // Blink LED rapidly for 5 seconds
  unsigned long startTime = millis();
  while (millis() - startTime < 5000) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(100);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(100);
  }
}

// Helper to escape JSON string characters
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
