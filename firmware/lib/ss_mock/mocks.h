// Mock implementation of every HAL interface. Deterministic (seeded) so the
// simulator screenshots and the unit tests are repeatable.
#pragma once
#include <map>
#include <string>
#include <vector>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "hal.h"
#include "proto.h"
#include "mesh.h"
#include "ubx.h"
#include "clock.h"
namespace ss { namespace mock {

struct Rng { uint32_t s; explicit Rng(uint32_t seed = 12345) : s(seed) {}
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float uni() { return (next() & 0xFFFFFF) / 16777216.0f; }           // 0..1
  float noise(float amp) { return (uni() + uni() + uni() - 1.5f) * amp; } };

struct Clock { uint32_t ms = 0; };

struct Buttons : IButtons { uint16_t mask = 0; uint16_t read() override { return mask; } };
struct Led : ILed { uint8_t r = 0, g = 0, b = 0; void set(uint8_t r_, uint8_t g_, uint8_t b_) override { r = r_; g = g_; b = b_; } };
struct Backlight : IBacklight { uint8_t pct = 0; void set(uint8_t p) override { pct = p; } };
struct FuelGauge : IFuelGauge {
  bool ok = true; float volts = 3.92f, soc = 82.0f, rate = -11.5f;
  bool read(float& v, float& s, float& r) override { v = volts; s = soc; r = rate; return ok; } };
struct Charger : ICharger { bool chg = false, usb = false; bool charging() override { return chg; } bool usb_present() override { return usb; } };
struct Haptics : IHaptics { int plays = 0; uint8_t last = 0; void play(uint8_t e) override { plays++; last = e; } };
struct Siren : ISiren { bool on = false; uint16_t hz = 0; int changes = 0; void set(bool o, uint16_t h) override { on = o; hz = h; changes++; } };
struct Imu : IImu { float x = 0.04f, y = -0.02f; bool read(float& ax, float& ay, float& az) override { ax = x; ay = y; az = 1; return true; } };
struct EnvSensor : IEnv { bool ok = true; float temp = 21.4f; bool read(float& t, float& h, float& p) override { t = temp; h = 38; p = 934.2f; return ok; } };

struct Wifi : IWifiScanner {
  Clock& clk; Rng rng{77}; uint32_t t0 = 0; bool running = false; std::vector<WifiAp> aps;
  explicit Wifi(Clock& c) : clk(c) {
    add("Eduroam", 1, -45, AUTH_ENT, 0x10); add("ETLC-Lab", 6, -59, AUTH_WPA3, 0x11); add("Shaw-4F2A", 6, -65, AUTH_WPA2, 0x12);
    add("TELUS1837", 11, -68, AUTH_WPA2, 0x13); add("HP-Print-B3", 6, -70, AUTH_OPEN, 0x14); add("CompEng-IoT", 1, -73, AUTH_WPA2, 0x15); // the ESP32-S3 only hears 2.4 GHz
    add("Guest_WiFi", 4, -77, AUTH_OPEN, 0x16); add("", 9, -80, AUTH_WPA2, 0x17); add("TELUS-Guest", 11, -83, AUTH_WPA2, 0x18);
  }
  void add(const char* ssid, uint8_t ch, int8_t rssi, uint8_t auth, uint8_t id) {
    WifiAp a; memset(&a, 0, sizeof a); snprintf(a.ssid, sizeof a.ssid, "%s", ssid); a.channel = ch; a.rssi = rssi; a.auth = auth;
    uint8_t m[6] = {0x3C, 0x84, 0x6A, 0x20, id, (uint8_t)(id * 7)}; memcpy(a.bssid, m, 6); aps.push_back(a);
  }
  uint8_t only = 0; void start(uint8_t ch) override { running = true; t0 = clk.ms; only = ch; }
  int poll(WifiAp* out, int max) override {
    if (!running || clk.ms - t0 < (only ? 250u : 900u)) return -1;
    running = false; int n = 0;
    for (auto a : aps) { if (n >= max) break; if (only && a.channel != only) continue; a.rssi = (int8_t)(a.rssi + lroundf(rng.noise(5))); out[n++] = a; }
    return n;
  }
};
struct Ble : IBleScanner {
  Clock& clk; Rng rng{91}; uint32_t t0 = 0, dur = 0; bool running = false, extra = false; int count = 7;
  explicit Ble(Clock& c) : clk(c) {}
  void start(uint16_t ms) override { running = true; t0 = clk.ms; dur = ms; }
  int poll(BleDev* out, int max) override {
    if (!running || clk.ms - t0 < dur) return -1;
    running = false;
    static const char* names[] = {"Earbuds", "Watch", "", "Keyboard", "Headphones", "", "Thermostat"};
    static const int8_t rssi[] = {-52, -64, -71, -76, -79, -84, -88};
    int n = 0;
    for (int i = 0; i < count && n < max; i++) {
      BleDev d; memset(&d, 0, sizeof d); snprintf(d.name, sizeof d.name, "%s", names[i]);
      uint8_t a[6] = {(uint8_t)(0xD0 + i), 0x5F, (uint8_t)(i * 37), 0x9A, (uint8_t)(0x11 * i), 0xC2}; memcpy(d.addr, a, 6);
      d.rssi = (int8_t)(rssi[i] + lroundf(rng.noise(6))); d.stable = true; out[n++] = d;
    }
    if (extra && n < max) { BleDev d; memset(&d, 0, sizeof d); snprintf(d.name, sizeof d.name, "Tag"); const uint8_t a[6] = {0xFC, 0x21, 0x0E, 0xB4, 9, 1}; memcpy(d.addr, a, 6); d.rssi = (int8_t)(-61 + lroundf(rng.noise(4))); d.stable = true; out[n++] = d; }
    return n;
  }
};
// Emits UBX NAV-PVT at 1 Hz once it has seen a configuration frame.
struct Gnss : IGnss {
  Clock& ck; std::vector<uint8_t> out; uint32_t t_last = 0, t_cfg = 0; bool configured = false; int cfg_frames = 0;
  double lat = 53.52687, lon = -113.52921; uint32_t unix0 = 0; float speed = 1.25f, heading = 48.5f; int sats = 14; double dlat = 0.0000012, dlon = 0.0000021; uint32_t ttff_ms = 4000; bool silent = false;
  explicit Gnss(Clock& c) : ck(c) {}
  void reset() override { configured = false; }
  void write(const uint8_t* b, int n) override { if (n > 4 && b[0] == 0xB5 && b[2] == ubx::CLS_CFG) { if (!configured) t_cfg = ck.ms; configured = true; cfg_frames++; } }
  int read(uint8_t* buf, int max) override {
    if (configured && !silent && ck.ms - t_last >= 1000) {
      t_last = ck.ms; uint8_t p[92]; memset(p, 0, sizeof p);
      bool fix = ck.ms - t_cfg >= ttff_ms; uint32_t sec = ck.ms / 1000;
      p[4] = 2026 & 0xFF; p[5] = 2026 >> 8; p[6] = 11; p[7] = 16; p[8] = 21; p[9] = (uint8_t)(14 + sec / 60 % 40); p[10] = (uint8_t)(sec % 60); p[11] = 0x07;
      if (unix0) { clk::Civil c = clk::from_unix(unix0 + sec); p[4] = (uint8_t)c.year; p[5] = (uint8_t)(c.year >> 8); p[6] = c.month; p[7] = c.day; p[8] = c.hour; p[9] = c.minute; p[10] = c.second; }
      p[20] = fix ? 3 : 0; p[21] = fix ? 1 : 0; p[23] = (uint8_t)(fix ? sats : 3);
      lat += dlat; lon += dlon;
      put32(p + 24, (int32_t)llround(lon * 1e7)); put32(p + 28, (int32_t)llround(lat * 1e7));
      put32(p + 36, 668400); put32(p + 40, fix ? 2300 : 250000); put32(p + 60, (int32_t)(speed * 1000)); put32(p + 64, (int32_t)(heading * 1e5f));
      uint8_t f[100]; size_t n = ubx::frame(ubx::CLS_NAV, ubx::ID_NAV_PVT, p, 92, f, sizeof f); out.insert(out.end(), f, f + n);
    }
    int n = (int)out.size() < max ? (int)out.size() : max;
    if (n) { memcpy(buf, out.data(), (size_t)n); out.erase(out.begin(), out.begin() + n); }
    return n;
  }
  static void put32(uint8_t* p, int32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)((uint32_t)v >> (8 * i)); }
};
// Radio with a scripted peer two hops away.
struct LoRa : ILoRa {
  Clock& clk; bool fail = false, begun = false; LoraConfig cfg{}; std::vector<std::vector<uint8_t>> sent, rxq; uint32_t t_peer = 0, peer_every = 9000; int peer_i = 0;
  bool peer = true, answer = true, asleep = false; mesh::Node peer_node{0xB7C4, 99}; mesh::Position peer_pos{535380000, -1135270000, 64, mesh::FIX_LIVE, 0};
  void push_peer(uint32_t ahead = 3000) { uint8_t raw[mesh::MAX_PACKET]; size_t n; while ((n = peer_node.next_tx(clk.ms + ahead, raw, sizeof raw)) > 0) inject(raw, n); }
  void say_hello(const char* name) { uint8_t b[24]; b[0] = 64; size_t n = strlen(name); memcpy(b + 1, name, n); peer_node.originate(mesh::HELLO, b, (uint8_t)(n + 1), clk.ms); push_peer(); }
  void say(const char* m) { peer_node.originate(mesh::TEXT, (const uint8_t*)m, (uint8_t)strlen(m), clk.ms); push_peer(); }
  void place(mesh::Type t) { uint8_t b[12]; mesh::pack(peer_pos, b); peer_node.originate(t, b, 12, clk.ms); push_peer(); }
  void ask() { peer_node.originate(mesh::ASK_POS, nullptr, 0, clk.ms); push_peer(); }
  void sleep() override { asleep = true; }
  // The friend's own Signal Scout: it answers what is meant for it (and for everyone).
  void hear(const uint8_t* b, size_t n) {
    mesh::RxResult r = peer_node.on_receive(b, n, clk.ms); if (!r.deliver) { uint8_t raw[mesh::MAX_PACKET]; while (peer_node.next_tx(clk.ms + 9000, raw, sizeof raw)) {} return; }
    uint8_t raw[mesh::MAX_PACKET]; while (peer_node.next_tx(clk.ms + 9000, raw, sizeof raw)) {} // relays are not needed here
    uint8_t t = r.pkt.type; if (t == mesh::TEXT || t == mesh::POSITION || t == mesh::ASK_POS || t == mesh::SOS) peer_node.acknowledge(r.pkt, false, clk.ms);
    push_peer(); if (t == mesh::ASK_POS) place(mesh::POSITION);
  }
  explicit LoRa(Clock& c) : clk(c) {}
  bool begin(const LoraConfig& c) override { cfg = c; begun = !fail; if (begun) asleep = false; return begun; }
  bool send(const uint8_t* b, size_t n) override { sent.emplace_back(b, b + n); if (answer) hear(b, n); return true; }
  void inject(const uint8_t* b, size_t n) { rxq.emplace_back(b, b + n); }
  int receive(uint8_t* buf, size_t max, float& rssi, float& snr) override {
    if (peer && clk.ms - t_peer >= peer_every) {
      t_peer = clk.ms; static const char* msgs[] = {"At the trailhead, heading up", "Camp is at waypoint 2", "Weather turning, back by 5"};
      const char* m = msgs[peer_i++ % 3]; peer_node.originate(mesh::TEXT, (const uint8_t*)m, (uint8_t)strlen(m), clk.ms);
      uint8_t raw[mesh::MAX_PACKET]; size_t n = peer_node.next_tx(clk.ms, raw, sizeof raw); if (n) inject(raw, n);
    }
    if (rxq.empty()) return 0;
    std::vector<uint8_t> p = rxq.front(); rxq.erase(rxq.begin());
    size_t n = p.size() < max ? p.size() : max; memcpy(buf, p.data(), n); rssi = -97; snr = 6.5f; return (int)n;
  }
};
// Sled emulator: speaks the real protocol. Mostly ambient level with periodic
// strong bursts that the visible WiFi/BLE emitters cannot account for.
struct Sled : ISledLink {
  Clock& clk; Rng rng{5}; bool attached = true, silent = false, low = false, streaming = false, send_verdicts = false, woke = false; uint8_t seq = 0;
  std::vector<uint8_t> out; proto::Parser parser; uint32_t t_s = 0, t_hello = 0; float floor = -64.0f; int frames_rx = 0; proto::ScanSummary summary{};
  explicit Sled(Clock& c) : clk(c) {}
  void wake(bool on) override { woke = on; }
  void write(const uint8_t* b, int n) override {
    if (!attached) return;
    for (int i = 0; i < n; i++) if (parser.feed(b[i])) {
      frames_rx++; const proto::Frame& f = parser.frame;
      if (f.type == proto::T_WAKE) streaming = true; else if (f.type == proto::T_SLEEP) streaming = false;
      else if (f.type == proto::T_PING) emit(proto::T_PONG, nullptr, 0);
      else if (f.type == proto::T_HELLO) { uint8_t p[4]; proto::Hello h{proto::ROLE_SLED, proto::VERSION, 0x0100}; emit(proto::T_HELLO, p, (uint8_t)proto::pack(h, p)); }
      else if (f.type == proto::T_SCAN_SUMMARY) proto::unpack(f.payload, f.len, summary);
    }
  }
  float level(uint32_t t) {
    if (low) return floor + 2 + rng.noise(2);
    float ambient = -52.0f + 4.0f * sinf(t / 2300.0f) + rng.noise(2.5f);
    uint32_t ph = t % 16000;
    if (ph > 9000 && ph < 13500) return -31.0f + rng.noise(2.0f); // unexplained burst
    return ambient;
  }
  int read(uint8_t* buf, int max) override {
    if (attached && streaming && !silent && clk.ms - t_s >= 50) {
      t_s = clk.ms; float v = level(clk.ms);
      proto::RfSample s; s.t_ms = clk.ms; s.avg_cdbm = (int16_t)(v * 100); s.min_cdbm = (int16_t)((v - 2.5f) * 100);
      s.max_cdbm = (int16_t)((v + 3.0f) * 100); s.floor_cdbm = (int16_t)(floor * 100);
      uint8_t p[12]; emit(proto::T_RF_SAMPLE, p, (uint8_t)proto::pack(s, p));
    }
    int n = (int)out.size() < max ? (int)out.size() : max;
    if (n) { memcpy(buf, out.data(), (size_t)n); out.erase(out.begin(), out.begin() + n); }
    return n;
  }
  void emit(uint8_t type, const uint8_t* p, uint8_t n) { uint8_t f[80]; size_t len = proto::encode(type, seq++, p, n, f, sizeof f); out.insert(out.end(), f, f + len); }
};
struct Storage : IStorage {
  bool present = true, full = false; std::map<std::string, std::string> files;
  bool mounted() override { return present; }
  bool append(const char* path, const char* line) override { if (!present || full) return false; files[path] += line; files[path] += "\n"; return true; }
  int read(const char* path, char* buf, int max) override {
    auto it = files.find(path); if (!present || it == files.end()) return -1;
    int n = (int)it->second.size() < max ? (int)it->second.size() : max; memcpy(buf, it->second.data(), (size_t)n); return n;
  }
  bool write(const char* path, const char* data) override { if (!present) return false; files[path] = data; return true; }
};
struct Flash : IFlash {
  std::map<std::string, std::string> data;
  int read(const char* k, char* buf, int max) override { auto it = data.find(k); if (it == data.end()) return -1; int n = (int)it->second.size() < max ? (int)it->second.size() : max; memcpy(buf, it->second.data(), (size_t)n); return n; }
  bool erased = false; void erase() override { data.clear(); erased = true; }
  bool write(const char* k, const char* d) override { if (erased) return false; data[k] = d; return true; }
};
struct System : ISystem { bool slept = false, back = false, crash = false; bool crashed() override { return crash; } uint32_t seed = 4242; uint32_t random() override { return seed; } bool went_back() override { return back; } uint16_t node_id() override { return 0x51A7; } void deep_sleep() override { slept = true; } };

// Everything wired together.
// Wi-Fi station / hotspot / HTTPS / OTA. One known network ("HackerspaceYEG"), canned
// forecast and release manifest, OTA progress at ~1.2 %/100 ms.
struct Net : INet {
  Clock& clk; explicit Net(Clock& c) : clk(c) {}
  std::string known = "HackerspaceYEG", ssid; uint32_t t_join = 0; bool joining = false, ap = false; uint32_t t_ap = 0, t_ota = 0; bool ota = false;
  int gets = 0; int tz_s = -25200; bool offline = false; uint32_t unix_at_0 = 1794863640u; // 2026-11-16 21:14 UTC, same clock as the GNSS mock
  void sta_begin(const char* s, const char*) override { ssid = s; joining = true; t_join = clk.ms; }
  void sta_end() override { joining = false; ssid.clear(); }
  uint8_t sta_state() override {
    if (!joining) return NET_OFF;
    if (clk.ms - t_join < 1800) return NET_CONNECTING;
    return (ssid == known && !offline) ? NET_ONLINE : NET_FAILED;
  }
  int8_t sta_rssi() override { return -58; } int clients = 1;
  void ip(char* o, int cap) override { snprintf(o, (size_t)cap, "10.42.0.37"); }
  bool ap_begin(const char*, const char*) override { if (no_ap) return false; ap = true; t_ap = clk.ms; return true; } bool no_ap = false; int restarts = 0;
  void ap_end() override { ap = false; }
  uint8_t ap_clients() override { return ap && clk.ms - t_ap > 3000 ? (uint8_t)clients : 0; }
  int http_get(const char* url, char* buf, int cap) override {
    gets++; if (sta_state() != NET_ONLINE) return -1;
    const char* body = nullptr;
    if (strstr(url, "open-meteo")) body =
      "{\"latitude\":53.52,\"longitude\":-113.52,\"utc_offset_seconds\":-25200,\"current_units\":{\"temperature_2m\":\"\u00b0C\"},"
      "\"current\":{\"time\":\"2026-11-16T19:30\",\"temperature_2m\":-6.4,\"relative_humidity_2m\":71,\"weather_code\":2,\"wind_speed_10m\":14.2,\"surface_pressure\":928.6},"
      "\"hourly\":{\"time\":[\"a\",\"b\",\"c\",\"d\",\"e\",\"f\"],\"temperature_2m\":[-6.4,-7.1,-7.9,-8.6,-9.0,-9.3],\"weather_code\":[2,3,3,71,71,73]},"
      "\"daily\":{\"time\":[\"2026-11-16\",\"2026-11-17\",\"2026-11-18\"],\"weather_code\":[2,73,0],\"temperature_2m_max\":[-2.1,-4.8,-1.0],"
      "\"temperature_2m_min\":[-9.4,-12.6,-11.2],\"precipitation_probability_max\":[10,80,5]}}";
    else if (strstr(url, "manifest.json")) body =
      "{\"version\":\"2.1.0\",\"channel\":\"stable\",\"url\":\"https://github.com/SiliconBeast/SignalScout/releases/download/v1.2.0/firmware.bin\","
      "\"size\":1843200,\"sha256\":\"9f2c0d6e3b1a4f8e7d6c5b4a39281706f5e4d3c2b1a09f8e7d6c5b4a39281706\",\"min_version\":\"1.0.0\","
      "\"notes\":\"New Find screen, quieter alerts\"}";
    if (!body) return -1;
    std::string t = body; size_t at = t.find("-25200"); if (at != std::string::npos) t.replace(at, 6, std::to_string(tz_s)); int n = (int)t.size(); if (n >= cap) n = cap - 1; memcpy(buf, t.data(), (size_t)n); return n;
  }
  bool ntp(uint32_t& u) override { if (sta_state() != NET_ONLINE) return false; u = unix_at_0 + clk.ms / 1000; return true; }
  bool ota_begin(const char*, uint32_t, const char*) override { ota = true; t_ota = clk.ms; return true; }
  int ota_poll() override { if (!ota) return -1; uint32_t p = (clk.ms - t_ota) / 80; return p > 100 ? (p > 110 ? 101 : 100) : (int)p; }
  void restart() override { restarts++; }
};

struct Rig {
  Clock clk; Buttons buttons; Led led; Backlight backlight; FuelGauge gauge; Charger charger; Haptics haptics; Siren siren; Imu imu; EnvSensor env;
  Wifi wifi{clk}; Ble ble{clk}; Gnss gnss{clk}; LoRa lora{clk}; Sled sled{clk}; Storage storage; System sys; Net net{clk}; Flash flash;
  Hal hal{&buttons, &led, &backlight, &gauge, &charger, &haptics, &siren, &imu, &env, &wifi, &ble, &gnss, &lora, &sled, &storage, &sys, &net, &flash, 0};
};
}}
