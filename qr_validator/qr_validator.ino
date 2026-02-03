#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <ESP32QRCodeReader.h>

#define CAMERA_MODEL_AI_THINKER
#include "camera_pins.h"
#include "secrets.h"

// Hardware Pinout
#define MOTOR_PIN 12 // Active HIGH
#define LED_PIN 33   // Active LOW

// API Configuration
const char* api_host = "api.qikserve.com";

ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

void connectToWiFi() {
  Serial.print("Connecting to WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 20000) {
    delay(500);
    Serial.print(".");
  }

  if(WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi Connected.");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nWiFi Connection Failed.");
  }
}

String escapeJson(String input) {
  String output = "";
  for (unsigned int i = 0; i < input.length(); i++) {
    char c = input.charAt(i);
    switch (c) {
      case '\"': output += "\\\""; break;
      case '\\': output += "\\\\"; break;
      case '\b': output += "\\b"; break;
      case '\f': output += "\\f"; break;
      case '\n': output += "\\n"; break;
      case '\r': output += "\\r"; break;
      case '\t': output += "\\t"; break;
      default: output += c; break;
    }
  }
  return output;
}

void onSuccess() {
  Serial.println("Access Granted (200).");

  // Trigger Motor (GPIO 12 HIGH for 2000ms)
  digitalWrite(MOTOR_PIN, HIGH);
  delay(2000);
  digitalWrite(MOTOR_PIN, LOW);

  // Blink LED twice (Active LOW)
  // Blink 1
  digitalWrite(LED_PIN, LOW); // On
  delay(200);
  digitalWrite(LED_PIN, HIGH); // Off
  delay(200);
  // Blink 2
  digitalWrite(LED_PIN, LOW); // On
  delay(200);
  digitalWrite(LED_PIN, HIGH); // Off
  delay(200);
}

void onFailure() {
  Serial.println("Access Denied (403).");

  // Blink LED rapidly for 5 seconds
  unsigned long startTime = millis();
  while (millis() - startTime < 5000) {
    digitalWrite(LED_PIN, LOW); // On
    delay(100);
    digitalWrite(LED_PIN, HIGH); // Off
    delay(100);
  }
}

void verifyToken(String token) {
  if (WiFi.status() != WL_CONNECTED) {
    connectToWiFi();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Skipping verification due to no WiFi.");
      return;
    }
  }

  WiFiClientSecure client;
  client.setInsecure(); // Skip certificate validation

  Serial.println("Verifying token: " + token);

  if (!client.connect(api_host, 443)) {
    Serial.println("Connection to API failed.");
    return;
  }

  String jsonPayload = "{\"token\": \"" + escapeJson(token) + "\"}";

  client.println("POST /verify HTTP/1.1");
  client.print("Host: "); client.println(api_host);
  client.println("Content-Type: application/json");
  client.print("Content-Length: "); client.println(jsonPayload.length());
  client.println("Connection: close");
  client.println();
  client.println(jsonPayload);

  // Wait for response
  unsigned long timeout = millis();
  while (client.available() == 0) {
    if (millis() - timeout > 5000) {
      Serial.println("Client Timeout !");
      client.stop();
      return;
    }
  }

  // Read Status Line
  String statusLine = client.readStringUntil('\n');
  Serial.println("API Response: " + statusLine);

  // Parse Status Code (e.g., "HTTP/1.1 200 OK")
  int statusCode = 0;
  int firstSpace = statusLine.indexOf(' ');
  if (firstSpace > 0) {
    int secondSpace = statusLine.indexOf(' ', firstSpace + 1);
    if (secondSpace > 0) {
      statusCode = statusLine.substring(firstSpace + 1, secondSpace).toInt();
    }
  }

  // Clear buffer
  while (client.available()) {
    client.read();
  }
  client.stop();

  if (statusCode == 200) {
    onSuccess();
  } else if (statusCode == 403) {
    onFailure();
  } else {
    Serial.print("Received unexpected status code: ");
    Serial.println(statusCode);
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("QR Validator Starting...");

  // Initialize GPIOs
  // GPIO 12: Motor Driver (Active HIGH)
  // Note: GPIO 12 is MTDI, strapping pin. Must be low at boot for 3.3V flash voltage.
  // We explicitly set it LOW.
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  // GPIO 33: Onboard LED (Active LOW)
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // OFF

  // Initialize QR Reader
  reader.setup();
  reader.begin();
  Serial.println("QR Reader Initialized.");

  // Connect to WiFi
  connectToWiFi();
}

void loop() {
  // Auto-reconnect WiFi if lost
  if (WiFi.status() != WL_CONNECTED) {
    connectToWiFi();
  }

  struct QRCodeData qrCodeData;

  // Scan for QR code
  if (reader.receiveQrCode(&qrCodeData, 100)) {
    if (qrCodeData.valid) {
      String payload = (const char*)qrCodeData.payload;
      Serial.println("QR Detected: " + payload);

      verifyToken(payload);

      // Small delay to prevent immediate re-trigger on same QR code if not moved
      delay(1000);
    }
  }
}
