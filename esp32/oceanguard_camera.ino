/*
 * OceanGuard ESP32-CAM
 *
 * Features:
 * - Manual Capture Mode: Button press to capture and store permanently
 * - Live Stream Mode: Auto-capture every 4 seconds (auto-delete in 4 min)
 * - MQTT Communication with backend
 *
 * Hardware:
 * - ESP32-CAM (AI-Thinker)
 * - Push button on GPIO 12 (with 10K pull-up resistor)
 *
 * Connections:
 * - Button: GPIO 12 -> Button -> GND
 * - Built-in LED: GPIO 4 (Flash LED)
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include "esp_camera.h"
#include <ArduinoJson.h>
#include <base64.h>

// WiFi credentials
const char* ssid = "The Student Scoop";
const char* password = "TSS@2023";

// MQTT Broker
const char* mqtt_server = "192.168.0.177";  // Your PC's IP address
const int mqtt_port = 1883;
const char* mqtt_topic = "oceanguard/images";

// GPIO Pins
#define BUTTON_PIN 12
#define FLASH_LED 4

// Timing
unsigned long lastLiveCapture = 0;
const unsigned long LIVE_CAPTURE_INTERVAL = 4000;  // 4 seconds

// Mode tracking
bool liveMode = true;  // Start in live mode by default
bool buttonPressed = false;
unsigned long lastButtonPress = 0;
const unsigned long DEBOUNCE_DELAY = 300;  // 300ms debounce

WiFiClient espClient;
PubSubClient client(espClient);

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
  Serial.println("\n\n=== OceanGuard ESP32-CAM ===");

  // Setup button
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(FLASH_LED, OUTPUT);
  digitalWrite(FLASH_LED, LOW);

  // Initialize camera
  if (!initCamera()) {
    Serial.println("Camera init failed!");
    while (1) {
      delay(1000);
    }
  }

  // Connect to WiFi
  connectWiFi();

  // Connect to MQTT
  client.setServer(mqtt_server, mqtt_port);
  client.setBufferSize(65536);  // Increase buffer for large images
  reconnectMQTT();

  Serial.println("System Ready!");
  Serial.println("Live Mode: Auto-capture every 4 seconds");
  Serial.println("Press button for manual capture");

  // Flash LED to indicate ready
  blinkLED(3);
}

void loop() {
  if (!client.connected()) {
    reconnectMQTT();
  }
  client.loop();

  // Check button state
  checkButton();

  // Live mode auto-capture
  if (liveMode) {
    unsigned long now = millis();
    if (now - lastLiveCapture >= LIVE_CAPTURE_INTERVAL) {
      lastLiveCapture = now;
      captureAndSend("live");
    }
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

  // Image quality settings
  if (psramFound()) {
    config.frame_size = FRAMESIZE_SVGA;  // 800x600
    config.jpeg_quality = 12;  // 0-63, lower = better quality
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
  s->set_brightness(s, 0);     // -2 to 2
  s->set_contrast(s, 0);       // -2 to 2
  s->set_saturation(s, 0);     // -2 to 2
  s->set_whitebal(s, 1);       // white balance
  s->set_awb_gain(s, 1);       // auto white balance gain
  s->set_wb_mode(s, 0);        // white balance mode
  s->set_exposure_ctrl(s, 1);  // auto exposure
  s->set_aec2(s, 0);           // auto exposure correction
  s->set_gain_ctrl(s, 1);      // auto gain
  s->set_agc_gain(s, 0);       // auto gain value
  s->set_gainceiling(s, (gainceiling_t)0);  // gain ceiling
  s->set_bpc(s, 0);            // black pixel correction
  s->set_wpc(s, 1);            // white pixel correction
  s->set_raw_gma(s, 1);        // gamma correction
  s->set_lenc(s, 1);           // lens correction
  s->set_hmirror(s, 0);        // horizontal mirror
  s->set_vflip(s, 0);          // vertical flip
  s->set_dcw(s, 1);            // downsize enable
  s->set_colorbar(s, 0);       // test pattern

  Serial.println("Camera initialized successfully!");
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
    Serial.println("\nWiFi connected!");
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nWiFi connection failed!");
  }
}

void reconnectMQTT() {
  while (!client.connected()) {
    Serial.print("Connecting to MQTT...");

    String clientId = "ESP32CAM_" + String(random(0xffff), HEX);

    if (client.connect(clientId.c_str())) {
      Serial.println("connected!");
      blinkLED(2);
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" retrying in 5s");
      delay(5000);
    }
  }
}

void checkButton() {
  int buttonState = digitalRead(BUTTON_PIN);
  unsigned long now = millis();

  // Button pressed (LOW because of pull-up)
  if (buttonState == LOW && !buttonPressed && (now - lastButtonPress > DEBOUNCE_DELAY)) {
    buttonPressed = true;
    lastButtonPress = now;

    Serial.println("\n>>> MANUAL CAPTURE TRIGGERED <<<");
    blinkLED(1);
    captureAndSend("manual");
  }

  // Button released
  if (buttonState == HIGH) {
    buttonPressed = false;
  }
}

void captureAndSend(const char* mode) {
  // Flash LED during capture
  digitalWrite(FLASH_LED, HIGH);

  // Capture image
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("Camera capture failed!");
    digitalWrite(FLASH_LED, LOW);
    return;
  }

  Serial.printf("Image captured: %d bytes (%s mode)\n", fb->len, mode);

  // Convert to base64
  String imageBase64 = base64::encode(fb->buf, fb->len);

  // Create JSON message
  StaticJsonDocument<200> doc;
  doc["mode"] = mode;
  doc["image"] = imageBase64;
  doc["timestamp"] = millis();
  doc["size"] = fb->len;

  String jsonString;
  serializeJson(doc, jsonString);

  // Publish to MQTT
  bool success = client.publish(mqtt_topic, jsonString.c_str());

  if (success) {
    Serial.printf("✓ Published to MQTT (%s)\n", mode);
  } else {
    Serial.println("✗ MQTT publish failed!");
  }

  // Release camera buffer
  esp_camera_fb_return(fb);
  digitalWrite(FLASH_LED, LOW);

  // Visual feedback
  if (strcmp(mode, "manual") == 0) {
    blinkLED(2);  // 2 blinks for manual
  }
}

void blinkLED(int times) {
  for (int i = 0; i < times; i++) {
    digitalWrite(FLASH_LED, HIGH);
    delay(100);
    digitalWrite(FLASH_LED, LOW);
    delay(100);
  }
}
