// Wi-Fi station + hotspot, HTTPS (ESP-IDF CA bundle), SNTP, OTA with a
// SHA-256 check against the release manifest, and the hotspot web console.
#include "net_device.h"
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <SD.h>
#include <esp_http_client.h>
// The ESP-IDF certificate bundle is built into the Arduino S3 SDK (CONFIG_MBEDTLS_CERTIFICATE_BUNDLE);
// its header is shadowed by WiFiClientSecure's copy, so declare the IDF function directly.
extern "C" esp_err_t esp_crt_bundle_attach(void* conf);
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include <time.h>
#include "board.h"
#include "services.h"

using namespace ss;
namespace dev {

static SemaphoreHandle_t sd_mutex = nullptr;
void sd_lock() { if (!sd_mutex) sd_mutex = xSemaphoreCreateRecursiveMutex(); xSemaphoreTakeRecursive(sd_mutex, portMAX_DELAY); }
void sd_unlock() { xSemaphoreGiveRecursive(sd_mutex); }

static Bus* g_bus = nullptr; static Shared* g_sh = nullptr; static IFlash* g_flash = nullptr;
void net_attach(Bus* bus, Shared* shared, IFlash* flash) { g_bus = bus; g_sh = shared; g_flash = flash; }

// ------------------------------------------------------------------ HTTPS GET into a buffer
struct Sink { char* buf; int cap, len; };
static esp_err_t on_http(esp_http_client_event_t* e) {
  if (e->event_id == HTTP_EVENT_ON_DATA && e->user_data) {
    Sink* s = (Sink*)e->user_data; int n = e->data_len; if (s->len + n > s->cap) n = s->cap - s->len;
    if (n > 0) { memcpy(s->buf + s->len, e->data, (size_t)n); s->len += n; }
  }
  return ESP_OK;
}

// ------------------------------------------------------------------ OTA task
static volatile int ota_prog = -1; static char ota_url[192], ota_sha[65]; static uint32_t ota_size = 0;
static void ota_task(void*) {
  ota_prog = 0;
  esp_http_client_config_t cfg = {}; cfg.url = ota_url; cfg.crt_bundle_attach = esp_crt_bundle_attach; cfg.timeout_ms = 15000; cfg.buffer_size = 4096;
  esp_http_client_handle_t c = esp_http_client_init(&cfg);
  const esp_partition_t* part = esp_ota_get_next_update_partition(nullptr);
  esp_ota_handle_t h = 0; bool ok = c && part;
  int status = 0;
  for (int r = 0; ok && r < 6; r++) { // GitHub release assets redirect to a CDN
    if (esp_http_client_open(c, 0) != ESP_OK) { ok = false; break; }
    esp_http_client_fetch_headers(c); status = esp_http_client_get_status_code(c);
    if (status >= 301 && status <= 308 && status != 304) { esp_http_client_set_redirection(c); esp_http_client_close(c); continue; }
    break;
  }
  ok = ok && status == 200 && esp_ota_begin(part, ota_size, &h) == ESP_OK;
  mbedtls_sha256_context sha; mbedtls_sha256_init(&sha); mbedtls_sha256_starts(&sha, 0);
  static uint8_t buf[4096]; uint32_t got = 0;
  while (ok) {
    int n = esp_http_client_read(c, (char*)buf, sizeof buf);
    if (n < 0) { ok = false; break; }
    if (n == 0) break;
    mbedtls_sha256_update(&sha, buf, (size_t)n);
    if (esp_ota_write(h, buf, (size_t)n) != ESP_OK) { ok = false; break; }
    got += (uint32_t)n; ota_prog = ota_size ? (int)((uint64_t)got * 99 / ota_size) : 50;
  }
  uint8_t dig[32]; mbedtls_sha256_finish(&sha, dig); mbedtls_sha256_free(&sha);
  char hex[65]; for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", dig[i]);
  if (ok) { ota_prog = 100; ok = got == ota_size && !strcasecmp(hex, ota_sha); }        // the manifest's hash, not just the image's own
  if (h) { if (esp_ota_end(h) != ESP_OK) ok = false; }                                   // image header + appended hash
  if (ok) ok = esp_ota_set_boot_partition(part) == ESP_OK;
  if (c) { esp_http_client_close(c); esp_http_client_cleanup(c); }
  ota_prog = ok ? 101 : -1;
  vTaskDelete(nullptr);
}

// ------------------------------------------------------------------ web console (hotspot only)
static WebServer* web = nullptr;
static const char PAGE_HEAD[] = R"HTML(<!doctype html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Signal Scout</title><style>
:root{color-scheme:dark}*{box-sizing:border-box}body{margin:0 auto;background:#000;color:#e0dfd6;font:600 16px/1.45 Archivo,"Helvetica Neue",Arial,sans-serif;padding:18px 16px 60px;max-width:560px}
h1{font-size:30px;line-height:1.1;font-weight:800;margin:0 0 4px}h2{font-size:20px;font-weight:800;margin:30px 0 8px}
a{color:#c9982b}.card{background:#17191c;padding:14px;margin:4px 0}.dim{color:#a9acaf;font-weight:500}label{display:block;margin:8px 0 2px}
input,textarea,button{font:inherit;color:inherit;background:#25282c;border:0;padding:12px;width:100%;min-height:46px;margin:2px 0}
input:focus,textarea:focus{outline:3px solid #c9982b}button{background:#c9982b;color:#0a0a0b;font-weight:800;margin-top:8px}td{padding:3px 14px 3px 0}
</style></head><body><h1>Signal Scout</h1>)HTML";

static void send_page(const String& body) { web->send(200, "text/html", String(PAGE_HEAD) + body + "</body></html>"); }
static String esc(const String& s) { String o; for (char c : s) { if (c == '<') o += "&lt;"; else if (c == '&') o += "&amp;"; else if (c == '"') o += "&quot;"; else o += c; } return o; }

// name<TAB>... lists kept inside the device ("places": name,lat,lon  "names": id,mine,name)
static String kept(const char* key) { static char b[1024]; int n = g_flash ? g_flash->read(key, b, sizeof b - 1) : -1; b[n > 0 ? n : 0] = 0; return String(b); }
template <class F> static void each_line(const String& t, F f) { int at = 0, i = 0; while (at < (int)t.length()) { int e = t.indexOf('\n', at); if (e < 0) e = t.length(); if (e > at) f(t.substring(at, e), i++); at = e + 1; } }
static void h_root() {
  String b = "<div class=dim>SignalOS " SS_FW_VERSION "</div>"; Settings st; if (g_sh) st = g_sh->settings;
  b += "<h2>You</h2><form class=card method=post action=/me><label>Your name, as friends see it</label><input name=name maxlength=15 value=\"" + esc(st.name) + "\"><label>Your own place names, offered first when you save one</label><input name=a maxlength=15 value=\"" + esc(st.label[0]) + "\"><input name=b maxlength=15 value=\"" + esc(st.label[1]) + "\"><button>Save</button></form>";
  b += "<h2>Friends</h2><form class=card method=post action=/friend>";
  int n = 0; each_line(kept("names"), [&](const String& l, int) { int c = l.indexOf(','), d = l.indexOf(',', c + 1); if (c < 1 || d < 0) return; n++; b += "<label>" + esc(l.substring(0, c)) + "</label><input maxlength=15 name=f" + esc(l.substring(0, c)) + " value=\"" + esc(l.substring(d + 1)) + "\">"; });
  b += "<label>Add one by the code on its About screen</label><input name=id maxlength=4 placeholder=7C21><input name=nm maxlength=15 placeholder=Name><button>Save</button></form>";
  b += "<h2>Places</h2><form class=card method=post action=/place>"; n = 0;
  each_line(kept("places"), [&](const String& l, int i) { int c = l.indexOf(','); if (c < 1) return; n++; b += "<input maxlength=15 name=p" + String(i) + " value=\"" + esc(l.substring(0, c)) + "\"><span class=dim>" + esc(l.substring(c + 1)) + "</span>"; });
  b += n ? "<button>Save names</button></form>" : "<span class=dim>None saved yet.</span></form>";
  b += "<h2>Add a Wi-Fi network</h2><form class=card method=post action=/wifi><input name=ssid placeholder='Network name' maxlength=32 required>"
       "<input name=pass type=password placeholder='Password, empty if open' maxlength=63><button>Save</button></form>";
  b += "<h2>Files on the card</h2><div class=card>";
  sd_lock(); bool any = false;
  File root = SD.open("/");
  if (root) { for (File f = root.openNextFile(); f; f = root.openNextFile()) { if (f.isDirectory()) continue; String q = f.name(); if (!q.startsWith("/")) q = "/" + q;
      if (q == "/wifi.txt") continue; // never served: holds passwords
      any = true; b += "<a href='/f?p=" + esc(q) + "'>" + esc(q.substring(1)) + "</a> <span class=dim>" + String((unsigned)((f.size() + 1023) / 1024)) + " KB</span><br>"; } }
  sd_unlock(); if (!any) b += "<span class=dim>Nothing here, or no card.</span>";
  b += "</div>";
  char tx[800] = ""; settings_to_text(st, tx, sizeof tx);
  b += "<h2>All settings</h2><form class=card method=post action=/settings><textarea name=t rows=12>" + esc(tx) + "</textarea><button>Apply</button></form>";
  b += "<h2>Firmware from a file</h2><form class=card method=post action=/update enctype=multipart/form-data><input type=file name=f accept='.bin' required>"
       "<button>Send and install</button><div class=dim>It goes into the spare slot. Restart from the device.</div></form>";
  send_page(b);
}
static void saved_page() { web->sendHeader("Location", "/"); web->send(303); }
static void h_me() {
  if (!g_sh || !g_bus) { web->send(503, "text/plain", "not ready"); return; }
  Settings s = g_sh->settings; auto put = [&](char (&d)[16], const char* k) { snprintf(d, sizeof d, "%s", web->arg(k).c_str()); clean_name(d); }; put(s.name, "name"); put(s.label[0], "a"); put(s.label[1], "b");
  Cmd c(CMD_SET_SETTINGS); c.settings = s; g_bus->cmds.push(c); delay(120); saved_page();
}
static void name_friend(const String& id, const String& nm) { char* e; unsigned long v = strtoul(id.c_str(), &e, 16); if (*e || !v || v > 0xFFFE || !nm.length() || !g_bus) return; Cmd c(CMD_NAME, (int32_t)(v | 0x10000)); snprintf(c.text, sizeof c.text, "%s", nm.c_str()); g_bus->cmds.push(c); delay(30); }
static void h_friend() {
  String was = kept("names"); each_line(was, [&](const String& l, int) { int c = l.indexOf(','), d = l.indexOf(',', c + 1); if (c < 1 || d < 0) return; String id = l.substring(0, c), k = "f" + id; if (web->hasArg(k) && web->arg(k) != l.substring(d + 1)) name_friend(id, web->arg(k)); }); // only what was changed
  name_friend(web->arg("id"), web->arg("nm")); delay(100); saved_page();
}
static void h_place() {
  String was = kept("places"); each_line(was, [&](const String& l, int i) { int c = l.indexOf(','); String k = "p" + String(i); if (c < 1 || !web->hasArg(k) || web->arg(k) == l.substring(0, c) || !web->arg(k).length() || !g_bus) return; Cmd m(CMD_WP_RENAME, i); snprintf(m.text, sizeof m.text, "%.15s", web->arg(k).c_str()); g_bus->cmds.push(m); delay(30); });
  delay(100); saved_page();
}
static void h_file() {
  String p = web->arg("p");
  if (p.indexOf("..") >= 0 || p == "/wifi.txt" || !p.startsWith("/")) { web->send(403, "text/plain", "no"); return; }
  sd_lock(); File f = SD.open(p, FILE_READ);
  if (!f) { sd_unlock(); web->send(404, "text/plain", "not found"); return; }
  web->streamFile(f, p.endsWith(".csv") ? "text/csv" : "text/plain"); f.close(); sd_unlock();
}
static void h_wifi() {
  String s = web->arg("ssid"), p = web->arg("pass");
  if (!s.length() || s.length() > 32 || p.length() > 63 || s.indexOf('\t') >= 0 || s.indexOf('\n') >= 0 || p.indexOf('\n') >= 0) { web->send(400, "text/plain", "bad network"); return; }
  if (g_bus) { Cmd c(CMD_WIFI_ADD); snprintf(c.text, sizeof c.text, "%s\t%s", s.c_str(), p.c_str()); g_bus->cmds.push(c); }
  send_page("<div class=card>Saved <b>" + esc(s) + "</b>. Turn on Wi-Fi on the device to join.</div><a href=/>back</a>");
}
static void h_settings() {
  if (!g_sh || !g_bus) { web->send(503, "text/plain", "not ready"); return; }
  Settings s = g_sh->settings; settings_from_text(web->arg("t").c_str(), s);
  Cmd c(CMD_SET_SETTINGS); c.settings = s; g_bus->cmds.push(c);
  send_page("<div class=card>Applied.</div><a href=/>back</a>");
}
static bool upload_ok = false;
static void h_update_data() {
  HTTPUpload& u = web->upload();
  if (u.status == UPLOAD_FILE_START) upload_ok = !(g_sh && g_sh->sos) && Update.begin(UPDATE_SIZE_UNKNOWN);
  else if (u.status == UPLOAD_FILE_WRITE && upload_ok) upload_ok = Update.write(u.buf, u.currentSize) == u.currentSize;
  else if (u.status == UPLOAD_FILE_END && upload_ok) upload_ok = Update.end(true);
  else if (u.status == UPLOAD_FILE_ABORTED) { Update.abort(); upload_ok = false; }
}
static void h_update_done() {
  if (upload_ok) ota_prog = 101;
  if (upload_ok && g_bus) { Event e(EV_OTA, millis()); e.u.ota.state = OTA_READY; e.u.ota.progress = 100; snprintf(e.u.ota.version, sizeof e.u.ota.version, "uploaded"); g_bus->events.push(e); }
  send_page(upload_ok ? "<div class=card>Firmware verified and armed. Restart from the device (Updates).</div>" : "<div class=card>Upload failed (or SOS is active). Nothing was changed.</div>");
}
static void web_start() {
  if (web) return;
  web = new WebServer(80);
  web->on("/", HTTP_GET, h_root); web->on("/f", HTTP_GET, h_file);
  web->on("/wifi", HTTP_POST, h_wifi); web->on("/me", HTTP_POST, h_me); web->on("/friend", HTTP_POST, h_friend); web->on("/place", HTTP_POST, h_place); web->on("/settings", HTTP_POST, h_settings);
  web->on("/update", HTTP_POST, h_update_done, h_update_data);
  web->onNotFound([] { web->sendHeader("Location", "/"); web->send(302); }); // captive-portal style
  web->begin();
}
static void web_stop() { if (!web) return; web->stop(); delete web; web = nullptr; }
void net_poll() { if (web) web->handleClient(); }

// ------------------------------------------------------------------ INet
struct Net : INet {
  bool sta_ = false, ap_ = false, ntp_started_ = false;
  void mode() { WiFi.mode(ap_ ? WIFI_AP_STA : WIFI_STA); }
  void sta_begin(const char* ssid, const char* pass) override { sta_ = true; mode(); WiFi.begin(ssid, pass); }
  void sta_end() override { if (sta_) WiFi.disconnect(false, false); sta_ = false; ntp_started_ = false; }
  uint8_t sta_state() override {
    if (!sta_) return NET_OFF;
    wl_status_t s = WiFi.status();
    if (s == WL_CONNECTED) return NET_ONLINE;
    if (s == WL_CONNECT_FAILED || s == WL_NO_SSID_AVAIL) return NET_FAILED;
    return NET_CONNECTING;
  }
  int8_t sta_rssi() override { return (int8_t)WiFi.RSSI(); }
  void ip(char* out, int cap) override { snprintf(out, (size_t)cap, "%s", WiFi.localIP().toString().c_str()); }
  bool ap_begin(const char* ssid, const char* pass) override {
    ap_ = true; mode();
    if (!WiFi.softAP(ssid, pass, 6, 0, 4)) { ap_ = false; mode(); return false; }
    web_start(); return true;
  }
  void ap_end() override { web_stop(); WiFi.softAPdisconnect(true); ap_ = false; mode(); }
  uint8_t ap_clients() override { return ap_ ? (uint8_t)WiFi.softAPgetStationNum() : 0; }
  int http_get(const char* url, char* buf, int cap) override {
    Sink s{buf, cap, 0};
    esp_http_client_config_t cfg = {}; cfg.url = url; cfg.crt_bundle_attach = esp_crt_bundle_attach; cfg.timeout_ms = 10000;
    cfg.event_handler = on_http; cfg.user_data = &s; cfg.buffer_size = 2048;
    esp_http_client_handle_t c = esp_http_client_init(&cfg); if (!c) return -1;
    esp_err_t err = esp_http_client_perform(c); int st = esp_http_client_get_status_code(c);
    esp_http_client_cleanup(c);
    return (err == ESP_OK && st == 200) ? s.len : -1;
  }
  bool ntp(uint32_t& utc) override {
    if (!ntp_started_) { configTime(0, 0, "pool.ntp.org", "time.google.com"); ntp_started_ = true; }
    time_t t = time(nullptr); if (t < 1700000000) return false;
    utc = (uint32_t)t; return true;
  }
  bool ota_begin(const char* url, uint32_t size, const char* sha256) override {
    if (ota_prog >= 0 && ota_prog <= 100) return false; // already running
    snprintf(ota_url, sizeof ota_url, "%s", url); snprintf(ota_sha, sizeof ota_sha, "%s", sha256); ota_size = size; ota_prog = 0;
    return xTaskCreatePinnedToCore(ota_task, "ota", 8192, nullptr, 1, nullptr, 0) == pdPASS;
  }
  int ota_poll() override { return ota_prog; }
  void restart() override { ota_mark_good(); delay(200); ESP.restart(); }
};
static Net net;
INet* net_device() { return &net; }

// ------------------------------------------------------------------ boot: rollback and safe mode
// B held for 3 s while switching on: start the other slot (previous firmware). A short press only switches on,
// and our own restart does not count, or a finger left on B would swap the two versions back and forth.
void ota_boot_check(IButtons& keys) {
  if (esp_reset_reason() == ESP_RST_SW) return;
  for (uint32_t t0 = millis(); keys.read() & KEY_B; delay(20)) {
    if (millis() - t0 < 3000) continue;
    const esp_partition_t* other = esp_ota_get_next_update_partition(esp_ota_get_running_partition()); esp_ota_img_states_t st;
    if (other && esp_ota_get_state_partition(other, &st) == ESP_OK && (st == ESP_OTA_IMG_VALID || st == ESP_OTA_IMG_UNDEFINED) && esp_ota_set_boot_partition(other) == ESP_OK) ESP.restart(); // undefined: put there over USB
    return;
  }
}
void ota_mark_good() {
  esp_ota_img_states_t st; const esp_partition_t* run = esp_ota_get_running_partition();
  if (esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) esp_ota_mark_app_valid_cancel_rollback();
}
}
// The Arduino core accepts every update the moment it starts, unless this says to wait. ota_mark_good() accepts it after 30 s.
extern "C" bool verifyRollbackLater() { return true; }
