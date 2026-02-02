#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <ESP32QRCodeReader.h>

#include "secrets.h"
#include "camera_pins.h"

// Hardware Pin Definitions
// GPIO 12: Motor Driver (Active HIGH)
// NOTE: GPIO 12 is a strapping pin (MTDI). Ensure it is not pulled HIGH during boot
// if your module requires 3.3V flash voltage, otherwise boot may fail.
#define MOTOR_PIN 12

// GPIO 33: Onboard LED (Active LOW on AI Thinker)
#define LED_PIN 33

// Initialize the QR Code Reader with the AI Thinker Camera Model
ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

// API Configuration
const char* api_host = "api.qikserve.com";
const char* api_endpoint = "/verify";

// Function Prototypes
void connectWiFi();
void handleSuccess();
void handleFailure();
void verifyToken(String token);
String escapeJson(String value);

void setup() {
  Serial.begin(115200);
  Serial.println("Starting QR Validator...");

  // 1. Initialize Hardware Pins
  // Initialize Motor Pin LOW explicitly
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  // Initialize LED Pin HIGH (OFF for Active LOW)
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);

  // 2. Initialize Camera & QR Reader
  Serial.println("Initializing QR Reader...");
  reader.setup();

  Serial.println("Starting QR Reader...");
  reader.begin();

  // 3. Connect to WiFi
  connectWiFi();
}

void loop() {
  // Auto-reconnect WiFi if disconnected
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected. Reconnecting...");
    connectWiFi();
  }

  // Scan for QR Code
  struct QRCodeData qrCodeData;

  // receiveQrCode returns true if a QR is detected and decoded
  if (reader.receiveQrCode(&qrCodeData, 100)) {
    Serial.println("QR Code Detected!");

    if (qrCodeData.valid) {
      String token = (const char*)qrCodeData.payload;
      Serial.print("Extracted Token: ");
      Serial.println(token);

      // Verify the token against the API
      verifyToken(token);

      // Small delay to prevent immediate re-scanning of the same code
      delay(1000);
    } else {
      Serial.println("Invalid QR Payload.");
    }
  }
}

// --- Helper Functions ---

void connectWiFi() {
  Serial.print("Connecting to WiFi SSID: ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Wait for connection
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("WiFi Connected.");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

void verifyToken(String token) {
  WiFiClientSecure client;
  // Use setInsecure() for HTTPS without certificate validation (appropriate for this scope)
  // For strict production security, upload Root CA and use setCACert()
  client.setInsecure();

  Serial.print("Connecting to API: ");
  Serial.println(api_host);

  if (client.connect(api_host, 443)) {
    Serial.println("Connected to server.");

    // Construct JSON Payload
    String jsonPayload = "{\"token\":\"" + escapeJson(token) + "\"}";

    // Send HTTP POST Request
    client.println("POST " + String(api_endpoint) + " HTTP/1.1");
    client.println("Host: " + String(api_host));
    client.println("Content-Type: application/json");
    client.print("Content-Length: ");
    client.println(jsonPayload.length());
    client.println("Connection: close");
    client.println();
    client.println(jsonPayload);

    // Read Response
    bool headersReceived = false;
    while (client.connected() || client.available()) {
      if (client.available()) {
        String line = client.readStringUntil('\n');

        // Parse Status Line (e.g., "HTTP/1.1 200 OK")
        if (line.startsWith("HTTP/1.1 ") || line.startsWith("HTTP/1.0 ")) {
           int statusCode = line.substring(9, 12).toInt();
           Serial.print("API Response Code: ");
           Serial.println(statusCode);

           // Discard headers
           while(client.available()) {
             String header = client.readStringUntil('\n');
             if(header == "\r") break;
           }

           // Handle based on Status Code
           if (statusCode == 200) {
             handleSuccess();
           } else if (statusCode == 403) {
             handleFailure();
           } else {
             Serial.println("Unknown response code. Treating as failure.");
             handleFailure();
           }
           client.stop();
           return;
        }
      }
    }
    client.stop();
  } else {
    Serial.println("Connection to API failed.");
    // Optional: Blink rapidly to indicate network/server error?
    // For now, we do nothing or could treat as failure.
  }
}

void handleSuccess() {
  Serial.println("Access Granted. Printing Ticket...");

  // Trigger GPIO 12 HIGH for 2000ms
  // Also Blink LED twice.
  // We'll manage the timing to do both.

  digitalWrite(MOTOR_PIN, HIGH);
  unsigned long motorStartTime = millis();

  // Blink 1
  digitalWrite(LED_PIN, LOW); // ON
  delay(200);
  digitalWrite(LED_PIN, HIGH); // OFF
  delay(200);

  // Blink 2
  digitalWrite(LED_PIN, LOW); // ON
  delay(200);
  digitalWrite(LED_PIN, HIGH); // OFF

  // Wait remainder of 2000ms for Motor
  while (millis() - motorStartTime < 2000) {
    delay(10);
  }

  digitalWrite(MOTOR_PIN, LOW); // Motor OFF
  Serial.println("Ticket Printed.");
}

void handleFailure() {
  Serial.println("Access Denied (403).");

  // Blink LED rapidly for 5 seconds
  unsigned long startTime = millis();
  while (millis() - startTime < 5000) {
    digitalWrite(LED_PIN, !digitalRead(LED_PIN)); // Toggle
    delay(100); // Fast blink speed
  }
  digitalWrite(LED_PIN, HIGH); // Ensure OFF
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
