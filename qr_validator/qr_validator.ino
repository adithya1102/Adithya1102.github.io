#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <ESP32QRCodeReader.h>
#include "camera_pins.h"
#include "secrets.h"

// -----------------------------------------------------------------------------
// Hardware Pin Definitions
// -----------------------------------------------------------------------------
#define MOTOR_PIN 12      // Motor Driver (Active HIGH)
#define LED_PIN   33      // Onboard LED (Active LOW)

// -----------------------------------------------------------------------------
// Constants & Objects
// -----------------------------------------------------------------------------
const char* API_HOST = "api.qikserve.com";
const char* API_PATH = "/verify";
const int   API_PORT = 443;

// Initialize the QR Code Reader with the specific camera model
// CAMERA_MODEL_AI_THINKER is the standard for generic ESP32-CAM modules
ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

// Secure WiFi Client
WiFiClientSecure client;

// -----------------------------------------------------------------------------
// Helper Functions
// -----------------------------------------------------------------------------

/**
 * Escapes a string for use in a JSON value.
 * Escapes quotes, backslashes, and control characters.
 */
String escapeJson(String text) {
  String escaped = "";
  for (int i = 0; i < text.length(); i++) {
    char c = text[i];
    switch (c) {
      case '\"': escaped += "\\\""; break;
      case '\\': escaped += "\\\\"; break;
      case '\b': escaped += "\\b"; break;
      case '\f': escaped += "\\f"; break;
      case '\n': escaped += "\\n"; break;
      case '\r': escaped += "\\r"; break;
      case '\t': escaped += "\\t"; break;
      default:   escaped += c; break;
    }
  }
  return escaped;
}

/**
 * Connects to WiFi.
 * Blocks until connected.
 */
void connectToWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  Serial.println();
  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
    // Blink LED while connecting
    digitalWrite(LED_PIN, !digitalRead(LED_PIN));
  }

  Serial.println("");
  Serial.println("WiFi connected");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

  // Ensure LED is OFF (High) after connection
  digitalWrite(LED_PIN, HIGH);
}

/**
 * Sends the token to the API for verification.
 * Returns true if the server responds with HTTP 200, false otherwise.
 */
bool verifyToken(String token) {
  if (WiFi.status() != WL_CONNECTED) {
    connectToWiFi();
  }

  Serial.println("Verifying Token...");

  // Set insecure to bypass SSL certificate validation (as per requirements)
  client.setInsecure();

  if (!client.connect(API_HOST, API_PORT)) {
    Serial.println("Connection failed!");
    return false;
  }

  // Construct JSON payload
  String jsonPayload = "{\"token\": \"" + escapeJson(token) + "\"}";

  // Make HTTP POST request
  client.println("POST " + String(API_PATH) + " HTTP/1.1");
  client.println("Host: " + String(API_HOST));
  client.println("Content-Type: application/json");
  client.print("Content-Length: ");
  client.println(jsonPayload.length());
  client.println();
  client.println(jsonPayload);

  // Read response status line
  // Example: HTTP/1.1 200 OK
  String statusLine = client.readStringUntil('\n');
  Serial.println("Response: " + statusLine);

  // Parse HTTP Status Code
  int statusCode = 0;
  int firstSpace = statusLine.indexOf(' ');
  int secondSpace = statusLine.indexOf(' ', firstSpace + 1);
  if (firstSpace > 0 && secondSpace > firstSpace) {
    statusCode = statusLine.substring(firstSpace + 1, secondSpace).toInt();
  }

  // Consume the rest of the response to clear buffer
  while (client.available()) {
    client.read();
  }
  client.stop();

  if (statusCode == 200) {
    return true;
  } else {
    Serial.print("Verification Failed with Code: ");
    Serial.println(statusCode);
    return false;
  }
}

/**
 * Sequence for successful verification.
 * Trigger Motor (GPIO 12) HIGH for 2000ms.
 * Blink LED (GPIO 33) twice.
 */
void onSuccess() {
  Serial.println("Access Granted!");

  // Motor ON
  digitalWrite(MOTOR_PIN, HIGH);

  // Blink LED Twice
  for(int i=0; i<2; i++) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(200);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(200);
  }

  // Wait for the remainder of the 2000ms for motor (800ms elapsed in blinking)
  // 2 iterations * (200ms ON + 200ms OFF) = 800ms
  delay(1200);

  // Motor OFF
  digitalWrite(MOTOR_PIN, LOW);
}

/**
 * Sequence for failed verification (HTTP 403 or other).
 * Blink LED (GPIO 33) rapidly for 5 seconds.
 */
void onFailure() {
  Serial.println("Access Denied!");

  unsigned long startTime = millis();
  while (millis() - startTime < 5000) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(100);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(100);
  }
}

// -----------------------------------------------------------------------------
// Setup & Loop
// -----------------------------------------------------------------------------

void setup() {
  Serial.begin(115200);

  // Initialize Pins
  // GPIO 12: Motor Driver
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW); // Start OFF

  // GPIO 33: Onboard LED
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // Start OFF (Active LOW)

  // Explicitly set strapping pin LOW if needed for boot,
  // though we are past boot here, it ensures known state.

  // Connect to WiFi
  connectToWiFi();

  // Initialize QR Reader
  Serial.println("Initializing Camera and QR Reader...");
  reader.setup();
  reader.begin();
  Serial.println("System Ready. Scanning...");
}

void loop() {
  // Auto-reconnect WiFi if lost
  if (WiFi.status() != WL_CONNECTED) {
    connectToWiFi();
  }

  // Scan for QR Code
  struct QRCodeData qrCodeData;
  if (reader.receiveQrCode(&qrCodeData, 100)) {
    if (qrCodeData.valid) {
      Serial.println("QR Code Detected!");

      String payload = (const char*)qrCodeData.payload;
      Serial.print("Payload: ");
      Serial.println(payload);

      // Verify the token
      if (verifyToken(payload)) {
        onSuccess();
      } else {
        onFailure();
      }

      // Delay to avoid immediate re-triggering
      delay(2000);
      Serial.println("Ready to scan again.");
    }
  }
}
