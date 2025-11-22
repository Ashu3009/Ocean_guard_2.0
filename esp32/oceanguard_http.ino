/*
 * OceanGuard ESP32-CAM - HTTP Version (No MQTT!)
 *
 * Features:
 * - Manual Capture Mode: Button press
 * - Live Stream Mode: Auto-capture every 4 seconds
 * - Direct HTTP upload to backend
 * - NO BROKER NEEDED!
 *
 * Hardware:
 * - ESP32-CAM (AI-Thinker)
 * - Push button on GPIO 12
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include "esp_camera.h"

// WiFi credentials
const char* ssid = "The Student Scoop";
const char* password = "TSS@2023";

// Backend server
const char* serverUrl = "http://192.168.0.177:8001/api/upload";
const char* triggerCheckUrl = "http://192.168.0.177:8001/api/check-trigger";

// GPIO Pins
#define BUTTON_PIN 12
#define FLASH_LED 4

// Timing
unsigned long lastLiveCapture = 0;
const unsigned long LIVE_CAPTURE_INTERVAL = 4000;  // 4 seconds

unsigned long lastTriggerCheck = 0;
const unsigned long TRIGGER_CHECK_INTERVAL = 1000;  // Check every 1 second

// Button tracking
bool buttonPressed = false;
unsigned long lastButtonPress = 0;
const unsigned long DEBOUNCE_DELAY = 300;

// Camera pins for AI-Thinker ESP32-CAM
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

void setup() {
  Serial.begin(115200);
  Serial.println("\n\n=== OceanGuard ESP32-CAM (HTTP Mode) ===");

  // Setup button
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(FLASH_LED, OUTPUT);
  digitalWrite(FLASH_LED, LOW);

  // Initialize camera
  if (!initCamera()) {
    Serial.println("Camera init failed!");
    while (1) delay(1000);
  }

  // Connect to WiFi
  connectWiFi();

  Serial.println("\n✓ System Ready!");
  Serial.println("✨ HTTP Mode - No MQTT broker needed!");
  Serial.println("→ Live Mode: Auto-capture every 4 seconds");
  Serial.println("→ Press button for manual capture");

  // Flash LED to indicate ready
  blinkLED(3);
}

void loop() {
  unsigned long now = millis();

  // Check physical button
  checkButton();

  // Check remote trigger from frontend
  if (now - lastTriggerCheck >= TRIGGER_CHECK_INTERVAL) {
    lastTriggerCheck = now;
    checkRemoteTrigger();
  }

  // Live mode auto-capture
  if (now - lastLiveCapture >= LIVE_CAPTURE_INTERVAL) {
    lastLiveCapture = now;
    captureAndUpload("live");
  }
}

bool initCamera() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;

  // Image quality
  if (psramFound()) {
    config.frame_size = FRAMESIZE_SVGA;  // 800x600
    config.jpeg_quality = 12;
    config.fb_count = 2;
  } else {
    config.frame_size = FRAMESIZE_VGA;  // 640x480
    config.jpeg_quality = 15;
    config.fb_count = 1;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed: 0x%x\n", err);
    return false;
  }

  // Sensor settings
  sensor_t* s = esp_camera_sensor_get();
  s->set_brightness(s, 0);
  s->set_contrast(s, 0);
  s->set_saturation(s, 0);
  s->set_whitebal(s, 1);
  s->set_awb_gain(s, 1);
  s->set_wb_mode(s, 0);
  s->set_exposure_ctrl(s, 1);
  s->set_aec2(s, 0);
  s->set_gain_ctrl(s, 1);
  s->set_agc_gain(s, 0);
  s->set_gainceiling(s, (gainceiling_t)0);
  s->set_bpc(s, 0);
  s->set_wpc(s, 1);
  s->set_raw_gma(s, 1);
  s->set_lenc(s, 1);
  s->set_hmirror(s, 0);
  s->set_vflip(s, 0);
  s->set_dcw(s, 1);
  s->set_colorbar(s, 0);

  Serial.println("✓ Camera initialized!");
  return true;
}

void connectWiFi() {
  Serial.print("Connecting to WiFi");
  WiFi.begin(ssid, password);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✓ WiFi connected!");
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\n✗ WiFi connection failed!");
  }
}

void checkButton() {
  int buttonState = digitalRead(BUTTON_PIN);
  unsigned long now = millis();

  // Button pressed (LOW because of pull-up)
  if (buttonState == LOW && !buttonPressed && (now - lastButtonPress > DEBOUNCE_DELAY)) {
    buttonPressed = true;
    lastButtonPress = now;

    Serial.println("\n>>> MANUAL CAPTURE <<<");
    blinkLED(1);
    captureAndUpload("manual");
  }

  // Button released
  if (buttonState == HIGH) {
    buttonPressed = false;
  }
}

void captureAndUpload(const char* mode) {
  // Flash LED during capture
  digitalWrite(FLASH_LED, HIGH);

  // Wait for LED to stabilize before capturing
  delay(200);  // 200ms delay for proper illumination

  // Capture image
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("✗ Camera capture failed!");
    digitalWrite(FLASH_LED, LOW);
    return;
  }

  Serial.printf("📸 Captured: %d bytes (%s)\n", fb->len, mode);

  // Upload via HTTP
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;

    http.begin(serverUrl);
    http.setTimeout(10000);  // 10 second timeout

    // Create multipart form data
    String boundary = "OceanGuardBoundary";
    String contentType = "multipart/form-data; boundary=" + boundary;
    http.addHeader("Content-Type", contentType);

    // Build multipart body
    String bodyStart = "--" + boundary + "\r\n";
    bodyStart += "Content-Disposition: form-data; name=\"mode\"\r\n\r\n";
    bodyStart += String(mode) + "\r\n";
    bodyStart += "--" + boundary + "\r\n";
    bodyStart += "Content-Disposition: form-data; name=\"file\"; filename=\"image.jpg\"\r\n";
    bodyStart += "Content-Type: image/jpeg\r\n\r\n";

    String bodyEnd = "\r\n--" + boundary + "--\r\n";

    // Calculate total length
    int totalLen = bodyStart.length() + fb->len + bodyEnd.length();

    // Prepare payload
    uint8_t* payload = (uint8_t*)malloc(totalLen);
    if (payload) {
      // Copy parts
      memcpy(payload, bodyStart.c_str(), bodyStart.length());
      memcpy(payload + bodyStart.length(), fb->buf, fb->len);
      memcpy(payload + bodyStart.length() + fb->len, bodyEnd.c_str(), bodyEnd.length());

      // Send POST request
      int httpCode = http.POST(payload, totalLen);

      if (httpCode == 200) {
        String response = http.getString();
        Serial.printf("✓ Upload success! %s\n", response.c_str());

        // Blink confirmation
        if (strcmp(mode, "manual") == 0) {
          blinkLED(2);
        }
      } else {
        Serial.printf("✗ Upload failed: HTTP %d\n", httpCode);
      }

      free(payload);
    } else {
      Serial.println("✗ Memory allocation failed!");
    }

    http.end();
  } else {
    Serial.println("✗ WiFi not connected!");
  }

  // Release camera buffer
  esp_camera_fb_return(fb);
  digitalWrite(FLASH_LED, LOW);
}

void blinkLED(int times) {
  for (int i = 0; i < times; i++) {
    digitalWrite(FLASH_LED, HIGH);
    delay(100);
    digitalWrite(FLASH_LED, LOW);
    delay(100);
  }
}

void checkRemoteTrigger() {
  // Check if frontend triggered a capture
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.begin(triggerCheckUrl);
    http.setTimeout(2000);  // 2 second timeout

    int httpCode = http.GET();

    if (httpCode == 200) {
      String response = http.getString();

      // Parse simple JSON: {"capture": true/false}
      if (response.indexOf("\"capture\":true") > 0 || response.indexOf("\"capture\": true") > 0) {
        Serial.println("\n>>> REMOTE CAPTURE TRIGGERED <<<");
        blinkLED(2);
        captureAndUpload("manual");
      }
    }

    http.end();
  }
}