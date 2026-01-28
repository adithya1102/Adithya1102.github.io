#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <ESP32QRCodeReader.h>
#include "secrets.h"

// Hardware Pin Definitions
#define MOTOR_PIN 12 // CAUTION: Strap pin (MTDI). Must not be pulled HIGH during boot.
#define LED_PIN 33   // Onboard LED (Active LOW on AI-Thinker ESP32-CAM)

// API Configuration
const char* api_host = "api.qikserve.com";
const int api_port = 443;
const char* api_path = "/verify";

// Camera Model
ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

// Forward Declarations
void scanAndVerifyTask(void *pvParameters);
void verifyToken(String token);
void handleSuccess();
void handleFailure();

void setup() {
  Serial.begin(115200);
  Serial.println();
  Serial.println("Starting QR Validator...");

  // Initialize Pins
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW); // Ensure motor is off

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // Turn off LED (Active LOW)

  // Connect to WiFi
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("WiFi connected. IP: ");
  Serial.println(WiFi.localIP());

  // Initialize QR Reader
  reader.setup();
  Serial.println("QR Reader Setup Complete");

  reader.beginOnCore(1);
  Serial.println("QR Reader Started on Core 1");

  // Create Task
  xTaskCreate(scanAndVerifyTask, "scanAndVerify", 4 * 1024, NULL, 4, NULL);
}

void loop() {
  // Main loop does nothing, scanning happens in the task
  delay(1000);
}

void scanAndVerifyTask(void *pvParameters) {
  struct QRCodeData qrCodeData;

  while (true) {
    if (reader.receiveQrCode(&qrCodeData, 100)) {
      if (qrCodeData.valid) {
        String payload = (const char *)qrCodeData.payload;
        Serial.print("QR Detected: ");
        Serial.println(payload);

        verifyToken(payload);
      } else {
        Serial.print("Invalid QR payload: ");
        Serial.println((const char *)qrCodeData.payload);
      }
    }
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}

void verifyToken(String token) {
  // Check WiFi Connection and Auto-reconnect
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected. Reconnecting...");
    WiFi.disconnect();
    WiFi.reconnect();
    unsigned long startAttempt = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 10000) {
       delay(500);
       Serial.print(".");
    }
    Serial.println();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi reconnect failed. Skipping verification.");
      return;
    }
  }

  WiFiClientSecure client;
  client.setInsecure(); // TODO: Add Root CA for production security

  Serial.println("Connecting to API...");
  if (!client.connect(api_host, api_port)) {
    Serial.println("Connection failed!");
    return;
  }

  // Construct JSON Payload
  // Escaping quotes in token is recommended but for simplicity assuming token is safe string
  String jsonPayload = "{\"token\":\"" + token + "\"}";

  // Send POST Request
  client.println(String("POST ") + api_path + " HTTP/1.1");
  client.println(String("Host: ") + api_host);
  client.println("Content-Type: application/json");
  client.print("Content-Length: ");
  client.println(jsonPayload.length());
  client.println("Connection: close");
  client.println();
  client.println(jsonPayload);

  // Read Response Status
  while (client.connected()) {
    String line = client.readStringUntil('\n');
    if (line.startsWith("HTTP/1.1 ") || line.startsWith("HTTP/1.0 ")) {
       // Extract status code (e.g., "HTTP/1.1 200 OK")
       int statusCode = line.substring(9, 12).toInt();
       Serial.print("API Status Code: ");
       Serial.println(statusCode);

       // Flush headers
       while (client.connected()) {
         String header = client.readStringUntil('\n');
         if (header == "\r") break;
       }

       if (statusCode == 200) {
          handleSuccess();
       } else if (statusCode == 403) {
          handleFailure();
       } else {
         Serial.println("Received unexpected status code.");
         // Optionally handle other codes (e.g. 500)
       }
       client.stop();
       return;
    }
  }
  client.stop();
}

void handleSuccess() {
  Serial.println("Action: Success (Printing Ticket)");

  // Trigger Motor (GPIO 12) HIGH for 2000ms
  digitalWrite(MOTOR_PIN, HIGH);
  delay(2000);
  digitalWrite(MOTOR_PIN, LOW);

  // Blink Onboard LED (GPIO 33) twice
  // LED is Active LOW (LOW = ON, HIGH = OFF)
  for (int i = 0; i < 2; i++) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(200);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(200);
  }
}

void handleFailure() {
  Serial.println("Action: Failure (Invalid Token)");

  // Blink LED rapidly for 5 seconds
  unsigned long start = millis();
  while (millis() - start < 5000) {
    digitalWrite(LED_PIN, LOW); // ON
    delay(100);
    digitalWrite(LED_PIN, HIGH); // OFF
    delay(100);
  }
}
