#include <Arduino.h>
#include <WiFi.h>
#include "esp_camera.h"
#include "esp_http_server.h"
#include "photos.h"
#include "page.h"
#include "wifi_local.h"

namespace {
constexpr char kApName[] = "XIAO-CAMERA";
constexpr char kApPassword[] = MWAMBACAM_WIFI_PASSWORD;
static_assert(sizeof(kApPassword) >= 9 && sizeof(kApPassword) <= 64,
              "Wi-Fi password must contain 8 to 63 characters");

// Seeed Studio XIAO ESP32S3 Sense camera pinout.
constexpr int kPinPwdn = -1;
constexpr int kPinReset = -1;
constexpr int kPinXclk = 10;
constexpr int kPinSiod = 40;
constexpr int kPinSioc = 39;
constexpr int kPinY9 = 48;
constexpr int kPinY8 = 11;
constexpr int kPinY7 = 12;
constexpr int kPinY6 = 14;
constexpr int kPinY5 = 16;
constexpr int kPinY4 = 18;
constexpr int kPinY3 = 17;
constexpr int kPinY2 = 15;
constexpr int kPinVsync = 38;
constexpr int kPinHref = 47;
constexpr int kPinPclk = 13;

httpd_handle_t webServer = nullptr;
httpd_handle_t streamServer = nullptr;

esp_err_t indexHandler(httpd_req_t* request) {
  httpd_resp_set_type(request, "text/html; charset=utf-8");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  return httpd_resp_send(request, kIndexHtml, HTTPD_RESP_USE_STRLEN);
}

esp_err_t captureHandler(httpd_req_t* request) {
  camera_fb_t* frame = esp_camera_fb_get();
  if (!frame) return httpd_resp_send_500(request);
  httpd_resp_set_type(request, "image/jpeg");
  httpd_resp_set_hdr(request, "Content-Disposition", "inline; filename=capture.jpg");
  esp_err_t result = httpd_resp_send(request,
      reinterpret_cast<const char*>(frame->buf), frame->len);
  esp_camera_fb_return(frame);
  return result;
}

esp_err_t streamHandler(httpd_req_t* request) {
  static constexpr char kBoundary[] = "\r\n--frame\r\n";
  static constexpr char kPartHeader[] =
      "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";
  char header[64];

  esp_err_t result = httpd_resp_set_type(
      request, "multipart/x-mixed-replace;boundary=frame");
  httpd_resp_set_hdr(request, "Access-Control-Allow-Origin", "*");
  while (result == ESP_OK) {
    camera_fb_t* frame = esp_camera_fb_get();
    if (!frame) return ESP_FAIL;
    const size_t headerLength = snprintf(header, sizeof(header), kPartHeader, frame->len);
    result = httpd_resp_send_chunk(request, kBoundary, strlen(kBoundary));
    if (result == ESP_OK) result = httpd_resp_send_chunk(request, header, headerLength);
    if (result == ESP_OK) {
      result = httpd_resp_send_chunk(request,
          reinterpret_cast<const char*>(frame->buf), frame->len);
    }
    esp_camera_fb_return(frame);
  }
  return result;
}

void startWebServers() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.max_uri_handlers = 12;
  config.stack_size = 8192;
  config.send_wait_timeout = 2;
  config.server_port = 80;
  httpd_uri_t indexUri = { .uri = "/", .method = HTTP_GET,
      .handler = indexHandler, .user_ctx = nullptr };
  httpd_uri_t captureUri = { .uri = "/capture", .method = HTTP_GET,
      .handler = captureHandler, .user_ctx = nullptr };
  if (httpd_start(&webServer, &config) == ESP_OK) {
    httpd_register_uri_handler(webServer, &indexUri);
    httpd_register_uri_handler(webServer, &captureUri);
    for (const char* path : {"/start", "/stop", "/shot", "/erase", "/format"}) {
      httpd_uri_t uri = { .uri = path, .method = HTTP_POST, .handler = photos::control };
      httpd_register_uri_handler(webServer, &uri);
    }
    httpd_uri_t info = { .uri = "/info", .method = HTTP_GET, .handler = photos::info };
    httpd_uri_t photo = { .uri = "/photo", .method = HTTP_GET, .handler = photos::preview };
    httpd_register_uri_handler(webServer, &info);
    httpd_register_uri_handler(webServer, &photo);
  }

  config.server_port = 81;
  config.ctrl_port += 1;
  httpd_uri_t streamUri = { .uri = "/stream", .method = HTTP_GET,
      .handler = streamHandler, .user_ctx = nullptr };
  if (httpd_start(&streamServer, &config) == ESP_OK) {
    httpd_register_uri_handler(streamServer, &streamUri);
  }
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(1200);

  camera_config_t cameraConfig = {};
  cameraConfig.ledc_channel = LEDC_CHANNEL_0;
  cameraConfig.ledc_timer = LEDC_TIMER_0;
  cameraConfig.pin_d0 = kPinY2;
  cameraConfig.pin_d1 = kPinY3;
  cameraConfig.pin_d2 = kPinY4;
  cameraConfig.pin_d3 = kPinY5;
  cameraConfig.pin_d4 = kPinY6;
  cameraConfig.pin_d5 = kPinY7;
  cameraConfig.pin_d6 = kPinY8;
  cameraConfig.pin_d7 = kPinY9;
  cameraConfig.pin_xclk = kPinXclk;
  cameraConfig.pin_pclk = kPinPclk;
  cameraConfig.pin_vsync = kPinVsync;
  cameraConfig.pin_href = kPinHref;
  cameraConfig.pin_sccb_sda = kPinSiod;
  cameraConfig.pin_sccb_scl = kPinSioc;
  cameraConfig.pin_pwdn = kPinPwdn;
  cameraConfig.pin_reset = kPinReset;
  cameraConfig.xclk_freq_hz = 20000000;
  cameraConfig.pixel_format = PIXFORMAT_JPEG;
  cameraConfig.frame_size = psramFound() ? FRAMESIZE_SVGA : FRAMESIZE_VGA;
  cameraConfig.jpeg_quality = psramFound() ? 12 : 15;
  cameraConfig.fb_count = psramFound() ? 2 : 1;
  cameraConfig.grab_mode = CAMERA_GRAB_LATEST;
  cameraConfig.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;

  const esp_err_t cameraResult = esp_camera_init(&cameraConfig);
  if (cameraResult != ESP_OK) {
    Serial.printf("Erreur caméra: 0x%x\n", cameraResult);
    return;
  }
  sensor_t* sensor = esp_camera_sensor_get();
  if (sensor) sensor->set_hmirror(sensor, 1);
  SPI.begin(7, 8, 9, photos::cs);
  photos::mount();
  Serial.printf("SD : %s\n", photos::mounted ? "OK" : "indisponible");

  WiFi.mode(WIFI_AP);
  WiFi.setSleep(false);
  if (!WiFi.softAP(kApName, kApPassword)) {
    Serial.println("Erreur de création du point d'accès Wi-Fi");
    return;
  }
  startWebServers();
  Serial.printf("Wi-Fi : %s\nAdresse : http://%s\n", kApName,
                WiFi.softAPIP().toString().c_str());
}

void loop() {
  photos::tick();
  delay(20);
}
