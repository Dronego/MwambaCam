#pragma once
#include <SD.h>
#include <esp_timer.h>
#include "ff.h"
#include "sd_diskio.h"
#include <mutex>

namespace photos {
constexpr int cs = 21;
constexpr int speed = 4000000;
constexpr char folder[] = "/XIAOCAM";
std::mutex lock;
bool mounted, running;
uint64_t interval, nextShot, endTime;
unsigned long lastId;
const char* status = "Prêt";

bool validName(const char* name, unsigned long& id) {
  char canonical[24];
  if (sscanf(name, "P%lu.JPG", &id) != 1 || !id || id > 99999999) return false;
  snprintf(canonical, sizeof(canonical), "P%08lu.JPG", id);
  return strcmp(name, canonical) == 0;
}

void mount() {
  mounted = SD.begin(cs, SPI, speed) && SD.cardType() != CARD_NONE;
  lastId = 0;
  if (!mounted) return;
  if (!SD.exists(folder) && !SD.mkdir(folder)) {
    mounted = false;
    return;
  }
  File dir = SD.open(folder);
  mounted = dir && dir.isDirectory();
  if (!mounted) return;
  while (File file = dir.openNextFile()) {
    unsigned long id;
    if (!file.isDirectory() && validName(file.name(), id) && id > lastId) lastId = id;
  }
}

bool save() {
  if (!mounted || lastId >= 99999999) return false;
  camera_fb_t* frame = esp_camera_fb_get();
  if (!frame) return false;
  char path[40];
  snprintf(path, sizeof(path), "%s/P%08lu.JPG", folder, lastId + 1);
  constexpr char temp[] = "/XIAOCAM/TEMP.TMP";
  File file = SD.open(temp, FILE_WRITE);
  bool ok = file && file.write(frame->buf, frame->len) == frame->len;
  esp_camera_fb_return(frame);
  file.close();
  if (ok) ok = !SD.exists(path) && SD.rename(temp, path);
  if (ok) ++lastId;
  else SD.remove(temp);
  return ok;
}

void tick() {
  std::unique_lock<std::mutex> guard(lock, std::try_to_lock);
  if (!guard || !running) return;
  const uint64_t now = esp_timer_get_time();
  if (endTime && now >= endTime) {
    running = false;
    status = "Série terminée";
  } else if (now >= nextShot) {
    running = save();
    status = running ? "Série en cours" : "Échec de capture ou d’écriture SD";
    nextShot += ((now - nextShot) / interval + 1) * interval;
  }
}

bool erasePhotos() {
  File dir = SD.open(folder);
  if (!dir || !dir.isDirectory()) return false;
  bool ok = true;
  while (File file = dir.openNextFile()) {
    unsigned long id;
    if (file.isDirectory() || !validName(file.name(), id)) continue;
    String path = file.path();
    file.close();
    if (!SD.remove(path)) ok = false;
  }
  if (ok) lastId = 0;
  return ok;
}

bool formatCard() {
  SD.end();
  mounted = false;
  const uint8_t drive = sdcard_init(cs, &SPI, speed);
  if (drive == 0xff) return false;
  char volume[] = {static_cast<char>('0' + drive), ':', 0};
  MKFS_PARM options{};
  options.fmt = FM_FAT32;
  const FRESULT result = f_mkfs(volume, &options, nullptr, 4096);
  sdcard_uninit(drive);
  mount();
  return result == FR_OK && mounted;
}

bool number(httpd_req_t* req, const char* key, unsigned long& value) {
  char query[96], field[16], *end;
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK ||
      httpd_query_key_value(query, key, field, sizeof(field)) != ESP_OK ||
      field[0] < '0' || field[0] > '9') return false;
  errno = 0;
  value = strtoul(field, &end, 10);
  return !errno && !*end;
}

esp_err_t control(httpd_req_t* req) {
  char token[8];
  if (httpd_req_get_hdr_value_str(req, "X-Camera", token, sizeof(token)) != ESP_OK ||
      strcmp(token, "local")) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Requête refusée");
  std::lock_guard<std::mutex> guard(lock);
  String action(req->uri);
  action = action.substring(0, action.indexOf('?') < 0 ? action.length() : action.indexOf('?'));
  if (action == "/stop") {
    running = false;
    status = "Série arrêtée";
  } else if (running) {
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Arrêtez la série d’abord");
  } else if (action == "/format") {
    status = formatCard() ? "Carte formatée en FAT32" : "Échec du formatage";
  } else if (!mounted) {
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Carte SD indisponible");
  } else if (action == "/erase") {
    status = erasePhotos() ? "Clichés effacés" : "Effacement incomplet";
  } else if (action == "/shot") {
    status = save() ? "Cliché enregistré" : "Échec de capture ou d’écriture SD";
  } else {
    unsigned long seconds, duration;
    if (!number(req, "i", seconds) || !number(req, "d", duration) ||
        seconds < 1 || seconds > 86400 || duration > 31536000)
      return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Réglages invalides");
    nextShot = esp_timer_get_time();
    interval = seconds * 1000000ULL;
    endTime = duration ? nextShot + duration * 1000000ULL : 0;
    running = true;
    status = "Série en cours";
  }
  return httpd_resp_sendstr(req, status);
}

esp_err_t info(httpd_req_t* req) {
  std::lock_guard<std::mutex> guard(lock);
  char json[240];
  snprintf(json, sizeof(json), "{\"sd\":%s,\"running\":%s,\"last\":%lu,\"status\":\"%s\"}",
           mounted ? "true" : "false", running ? "true" : "false", lastId, status);
  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_sendstr(req, json);
}

esp_err_t preview(httpd_req_t* req) {
  unsigned long id;
  if (!number(req, "id", id) || !id || id > 99999999) return httpd_resp_send_404(req);
  std::lock_guard<std::mutex> guard(lock);
  if (!mounted) return httpd_resp_send_404(req);
  char path[40];
  snprintf(path, sizeof(path), "%s/P%08lu.JPG", folder, id);
  File file = SD.open(path);
  if (!file) return httpd_resp_send_404(req);
  httpd_resp_set_type(req, "image/jpeg");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  char buffer[2048];
  while (file.available()) {
    const size_t count = file.readBytes(buffer, sizeof(buffer));
    if (!count || httpd_resp_send_chunk(req, buffer, count) != ESP_OK) return ESP_FAIL;
  }
  return httpd_resp_send_chunk(req, nullptr, 0);
}
}
