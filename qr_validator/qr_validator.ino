#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ESP32QRCodeReader.h>

// -------------------------------------------------------------------------
// Configuration Constants
// -------------------------------------------------------------------------

// Wi-Fi Credentials - REPLACE WITH YOUR CREDENTIALS
const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// API Endpoint
const char* API_URL = "https://api.qikserve.com/verify";

// Hardware Pin Definitions
// Note: On AI-Thinker ESP32-CAM:
// GPIO 33 is the onboard Red LED (Active LOW usually, but we will handle logic generic)
// GPIO 4 is the Flash LED (High power)
// GPIO 12 is connected to the Motor Driver as per requirements
const int PIN_MOTOR = 12;
const int PIN_LED = 33;

// LED Logic (Adjust if your LED is Active LOW)
// For onboard ESP32-CAM LED (GPIO 33), it is typically Active LOW (LOW = ON, HIGH = OFF).
// However, the prompt asks to "Blink", implying visible change.
// I will define macros for ON/OFF to be easily swapped.
#define LED_ON LOW
#define LED_OFF HIGH

// Camera Model - Select the correct one for your board
// Options: CAMERA_MODEL_AI_THINKER, CAMERA_MODEL_WROVER_KIT, etc.
#define CAMERA_MODEL_AI_THINKER

// -------------------------------------------------------------------------
// Objects and Globals
// -------------------------------------------------------------------------

ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);
bool isProcessing = false; // Flag to prevent double scanning during validation

// -------------------------------------------------------------------------
// Function Prototypes
// -------------------------------------------------------------------------
void setupWiFi();
void verifyToken(String token);
void handleSuccess();
void handleFailure();
void onQrCodeTask(void *pvParameters);

// -------------------------------------------------------------------------
// Main Setup
// -------------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  Serial.println("\n--- ESP32-CAM QR Validator Starting ---");

  // Initialize GPIOs
  pinMode(PIN_MOTOR, OUTPUT);
  digitalWrite(PIN_MOTOR, LOW); // Ensure motor is off

  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LED_OFF); // Ensure LED is off

  // Initialize Wi-Fi
  setupWiFi();

  // Initialize QR Reader
  Serial.println("Initializing Camera...");
  reader.setup();

  Serial.println("Starting QR Code Reader Task...");
  reader.beginOnCore(1); // Run on Core 1
  xTaskCreate(onQrCodeTask, "onQrCode", 4 * 1024, NULL, 4, NULL);

  Serial.println("System Ready. Scanning for QR Codes...");
}

void loop() {
  // Main loop handles Wi-Fi reconnection if needed
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi Connection Lost. Reconnecting...");
    WiFi.disconnect();
    WiFi.reconnect();

    // Wait a bit before checking again to avoid spamming
    unsigned long startAttempt = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 10000) {
      delay(500);
      Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("Reconnected to Wi-Fi.");
    } else {
      Serial.println("Reconnection failed. Retrying in loop.");
    }
  }
  delay(1000);
}

// -------------------------------------------------------------------------
// QR Processing Task
// -------------------------------------------------------------------------

void onQrCodeTask(void *pvParameters) {
  struct QRCodeData qrCodeData;

  while (true) {
    // Only scan if we are not currently processing a token
    if (!isProcessing) {
      if (reader.receiveQrCode(&qrCodeData, 100)) {
        if (qrCodeData.valid) {
          String payload = (const char *)qrCodeData.payload;
          Serial.print("QR Detected. Payload: ");
          Serial.println(payload);

          // Set processing flag to true to pause scanning
          isProcessing = true;

          // Process the token
          verifyToken(payload);

          // Clear flag after processing
          isProcessing = false;
          Serial.println("Ready to scan next.");
        } else {
          Serial.println("Invalid QR Code detected.");
        }
      }
    }
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}

// -------------------------------------------------------------------------
// Business Logic
// -------------------------------------------------------------------------

void verifyToken(String token) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Cannot verify: No Wi-Fi connection.");
    handleFailure(); // Indicate error locally
    return;
  }

  WiFiClientSecure *client = new WiFiClientSecure;
  if (!client) {
    Serial.println("Unable to create WiFiClientSecure object.");
    return;
  }

  // INSECURE: For production with specific requirements, you should use setCACert()
  // with the root certificate of api.qikserve.com.
  // For this sketch, we use setInsecure() to ensure connectivity without managing cert updates.
  client->setInsecure();

  HTTPClient http;

  Serial.print("Sending request to: ");
  Serial.println(API_URL);

  if (http.begin(*client, API_URL)) {
    http.addHeader("Content-Type", "application/json");

    // Construct JSON Payload
    // Assumption: The API expects { "token": "THE_TOKEN_ID" }
    // Adjust key name "token" based on actual API documentation if available.
    String jsonPayload = "{\"token\": \"" + token + "\"}";

    int httpCode = http.POST(jsonPayload);

    if (httpCode > 0) {
      Serial.printf("API Response Code: %d\n", httpCode);

      if (httpCode == HTTP_CODE_OK) { // 200
        handleSuccess();
      } else if (httpCode == 403) { // Forbidden / Invalid
        Serial.println("Token Rejected (403).");
        handleFailure();
      } else {
        Serial.printf("Unexpected Response: %d\n", httpCode);
        // Treat unexpected codes as failure or just ignore?
        // Requirements only specify 200 and 403 actions.
        // We will do a short error blink for others to indicate 'something went wrong'
        // but not the full 'Invalid' sequence.
        digitalWrite(PIN_LED, LED_ON);
        delay(200);
        digitalWrite(PIN_LED, LED_OFF);
      }
    } else {
      Serial.printf("POST failed, error: %s\n", http.errorToString(httpCode).c_str());
      handleFailure(); // Network error treated as failure to validate
    }
    http.end();
  } else {
    Serial.println("Unable to connect to API server.");
    handleFailure();
  }

  delete client;
}

void handleSuccess() {
  Serial.println("SUCCESS: Ticket Valid. Printing...");

  // 1. Trigger GPIO 12 (Motor) to HIGH for 2000ms
  digitalWrite(PIN_MOTOR, HIGH);
  delay(2000);
  digitalWrite(PIN_MOTOR, LOW);

  // 2. Blink Onboard LED (GPIO 33) twice
  // Blink 1
  digitalWrite(PIN_LED, LED_ON);
  delay(200);
  digitalWrite(PIN_LED, LED_OFF);
  delay(200);
  // Blink 2
  digitalWrite(PIN_LED, LED_ON);
  delay(200);
  digitalWrite(PIN_LED, LED_OFF);

  Serial.println("Print sequence complete.");
}

void handleFailure() {
  Serial.println("FAILURE: Invalid Token or Error.");

  // Blink LED rapidly for 5 seconds
  unsigned long startTime = millis();
  while (millis() - startTime < 5000) {
    digitalWrite(PIN_LED, LED_ON);
    delay(100);
    digitalWrite(PIN_LED, LED_OFF);
    delay(100);
  }
}

void setupWiFi() {
  Serial.print("Connecting to Wi-Fi: ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Enable auto-reconnect
  WiFi.setAutoReconnect(true);

  // Wait for connection with a timeout
  int attempt = 0;
  while (WiFi.status() != WL_CONNECTED && attempt < 20) {
    delay(500);
    Serial.print(".");
    attempt++;
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("Wi-Fi Connected!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("Wi-Fi Connection Failed. Will retry in background.");
  }
}
