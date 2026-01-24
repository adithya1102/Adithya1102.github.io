#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <ESP32QRCodeReader.h>
#include "secrets.h"
#include "camera_pins.h"

// GPIO Definitions
#define MOTOR_PIN 12
#define LED_PIN 33

// API Configuration
const char* api_host = "api.qikserve.com";
const char* api_endpoint = "/verify";
const int api_port = 443;

// Global Objects
// Assuming the library allows passing the model directly.
// If specific pin config is needed, it acts as a default for AI_THINKER.
ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

WiFiClientSecure client;

// Function Prototypes
void connectToWiFi();
bool verifyToken(String token);
void handleSuccess();
void handleFailure();

void setup() {
  // Initialize Serial
  Serial.begin(115200);
  Serial.println("QR Validator Starting...");

  // Initialize GPIO
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW); // Ensure motor is off

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // LED OFF (assuming active LOW)

  // Initialize Camera & QR Reader
  // The reader.setup() typically handles camera init
  if (!reader.setup()) {
    Serial.println("ERR: Camera Setup Failed!");
    // Blink LED to indicate hardware failure
    while(true) {
        digitalWrite(LED_PIN, !digitalRead(LED_PIN));
        delay(100);
    }
  }

  // Initialize WiFi
  connectToWiFi();

  // Begin Reader
  reader.begin();
  Serial.println("Setup Complete. Scanning...");
}

void loop() {
  // Check WiFi connection
  if (WiFi.status() != WL_CONNECTED) {
    connectToWiFi();
  }

  // Scan for QR Code
  struct QRCodeData qrCodeData;
  if (reader.receiveQrCode(&qrCodeData, 100)) {
    Serial.println("QR Code Detected");
    if (qrCodeData.valid) {
      String payload = (const char*)qrCodeData.payload;
      Serial.print("Payload: ");
      Serial.println(payload);

      if (verifyToken(payload)) {
        handleSuccess();
      } else {
        handleFailure();
      }
    }
  }
}

// Placeholder for helper functions to be implemented in next steps
void connectToWiFi() {
  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Wait up to 15 seconds for connection
  unsigned long startAttemptTime = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttemptTime < 15000) {
    delay(500);
    Serial.print(".");
  }

  if(WiFi.status() == WL_CONNECTED){
      Serial.println("\nWiFi Connected");
      Serial.print("IP Address: ");
      Serial.println(WiFi.localIP());
  } else {
      Serial.println("\nWiFi Connection Failed. Will retry in loop.");
  }
}

bool verifyToken(String token) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Error: WiFi not connected");
    return false;
  }

  // Use insecure mode for demo purposes. In production, load the Root CA.
  client.setInsecure();

  Serial.print("Verifying token with ");
  Serial.println(api_host);

  if (!client.connect(api_host, api_port)) {
    Serial.println("Connection failed!");
    return false;
  }

  // Prepare JSON Payload
  // Assuming the API expects {"token": "THE_TOKEN_ID"}
  String payload = "{\"token\":\"" + token + "\"}";

  // Send HTTPS POST Request
  client.println(String("POST ") + api_endpoint + " HTTP/1.1");
  client.println(String("Host: ") + api_host);
  client.println("User-Agent: ESP32-CAM-Validator");
  client.println("Content-Type: application/json");
  client.print("Content-Length: ");
  client.println(payload.length());
  client.println("Connection: close");
  client.println();
  client.println(payload);

  // Wait for response
  unsigned long timeout = millis();
  while (client.available() == 0) {
    if (millis() - timeout > 5000) {
      Serial.println("Gateway Timeout!");
      client.stop();
      return false;
    }
  }

  // Read Status Line
  String statusLine = client.readStringUntil('\n');
  statusLine.trim();
  Serial.println("API Response: " + statusLine);

  // Extract Status Code (e.g., "HTTP/1.1 200 OK")
  int statusCode = 0;
  int firstSpace = statusLine.indexOf(' ');
  int secondSpace = statusLine.indexOf(' ', firstSpace + 1);

  if (firstSpace > 0 && secondSpace > firstSpace) {
      statusCode = statusLine.substring(firstSpace + 1, secondSpace).toInt();
  } else if (firstSpace > 0) {
      // Handle case where there is no reason phrase (e.g. "HTTP/1.1 200")
      statusCode = statusLine.substring(firstSpace + 1).toInt();
  }

  // Read remaining headers and body to clear buffer
  while (client.available()) {
    client.read();
  }
  client.stop();

  if (statusCode == 200) {
    return true;
  } else {
    Serial.print("Verification Failed. Status: ");
    Serial.println(statusCode);
    return false;
  }
}

void handleSuccess() {
  Serial.println("Action: SUCCESS (Printing Ticket)");

  // Trigger Motor (GPIO 12 HIGH) for 2000ms
  digitalWrite(MOTOR_PIN, HIGH);
  delay(2000);
  digitalWrite(MOTOR_PIN, LOW);

  // Blink Onboard LED (GPIO 33) twice
  // Assuming Active LOW for Onboard LED (LOW is ON)
  // If Active HIGH, swap LOW/HIGH.
  // Standard ESP32-CAM (AI-Thinker) LED on GPIO 33 is Active LOW.
  for(int i=0; i<2; i++) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(200);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(200);
  }
}

void handleFailure() {
  Serial.println("Action: FAILURE (Access Denied)");

  // Blink LED rapidly for 5 seconds
  unsigned long start = millis();
  while(millis() - start < 5000) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(100);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(100);
  }
  // Ensure LED is OFF
  digitalWrite(LED_PIN, HIGH);
}
