#include "services.h"
#include "battery.h"
#include "board.h"
#include "clock.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
namespace ss {

static inline bool due(uint32_t now, uint32_t& t, uint32_t period) {
  if ((uint32_t)(now - t) < period && t != 0) return false;
  t = now ? now : 1; return true;
}

void clean_name(char* s) {
  char* o = s; for (char* p = s; *p; p++) if ((unsigned char)*p >= 32 && *p != ',' && (o != s || *p != ' ')) *o++ = *p;
  while (o > s && o[-1] == ' ') o--;
  *o = 0;
  // a cut in the middle of a two- or three-byte letter leaves half of it: drop that too
  size_t n = strlen(s), k = n; while (k && ((unsigned char)s[k - 1] & 0xC0) == 0x80) k--;
  if (k && (unsigned char)s[k - 1] >= 0xC0) { int need = (unsigned char)s[k - 1] >= 0xF0 ? 3 : (unsigned char)s[k - 1] >= 0xE0 ? 2 : 1; if ((int)(n - k) < need) s[k - 1] = 0; }
}
uint16_t Shared::place_age_min(uint32_t now) const {
  if (fix) return 0;
  uint32_t s;
  if (last_fix_ms) s = (now - last_fix_ms) / 1000;
  else if (last_fix_utc && utc(now) > last_fix_utc) s = utc(now) - last_fix_utc;
  else return mesh::AGE_UNKNOWN;
  s /= 60; return (uint16_t)(s > 0xFFFE ? 0xFFFE : s);
}

// ---------------------------------------------------------------- input
void InputSvc::tick(uint32_t now) {
  uint16_t raw = hal_.buttons->read();
  bool settled = (raw == last_raw_); last_raw_ = raw;
  if (!settled) return; // two equal reads 10 ms apart = debounced
  if (first_) { // report the lock switch position at boot
    first_ = false; stable_ = raw & KEY_LOCK;
    Event e(EV_KEY, now); e.u.key.keys = stable_; bus_.events.push(e);
  }
  if (raw != stable_) {
    Event e(EV_KEY, now);
    e.u.key.keys = raw; e.u.key.pressed = (uint16_t)(raw & ~stable_); e.u.key.released = (uint16_t)(stable_ & ~raw);
    stable_ = raw; bus_.events.push(e);
    if (e.u.key.pressed & KEY_SOS) { sos_since_ = now; sos_fired_ = false; }
  }
  // SOS works on any screen and with the lock switch on: hold 2 s to toggle.
  if ((stable_ & KEY_SOS) && !sos_fired_ && (uint32_t)(now - sos_since_) >= SOS_HOLD_MS) {
    sos_fired_ = true; bus_.cmds.push(Cmd(CMD_SOS, 2));
  }
}

// ---------------------------------------------------------------- housekeeping
void HouseSvc::tick(uint32_t now) {
  int16_t want_bl = sh_.brightness_override >= 0 ? sh_.brightness_override : (int16_t)(sh_.settings.saver && sh_.settings.brightness > 30 ? 30 : sh_.settings.brightness);
  if (rev_ != sh_.settings_rev || !started_ || want_bl != bl_) { started_ = true; rev_ = sh_.settings_rev; bl_ = want_bl; hal_.backlight->set((uint8_t)want_bl); }
  if (due(now, t_power_, 2000)) {
    Event e(EV_POWER, now); Power& p = e.u.power; float rate = 0;
    p.gauge_ok = hal_.gauge->read(p.volts, p.pct, rate);
    p.charging = hal_.charger->charging(); p.usb = hal_.charger->usb_present();
    if (!p.gauge_ok) { p.pct = 0; p.minutes = -1; } else p.minutes = battery::minutes_remaining(p.pct, rate);
    sh_.batt_pct = (uint8_t)lroundf(p.pct);
    if (p.usb && sh_.settings.saver) { Cmd c(CMD_SET_SETTINGS); c.settings = sh_.settings; c.settings.saver = false; bus_.cmds.push(c); }
    bus_.events.push(e);
  }
  if (due(now, t_env_, 5000)) {
    Event e(EV_ENV, now); e.u.env.ok = hal_.env->read(e.u.env.temp_c, e.u.env.rh, e.u.env.hpa); bus_.events.push(e);
    if (e.u.env.ok) {
      env_ = e.u.env; if (!env_seen_) { env_seen_ = true; alt_seen_ = sh_.have_alt; }
      if (sh_.have_alt != alt_seen_) { alt_seen_ = sh_.have_alt; if (alt_seen_) plog = wx::PressureLog(); } // readings from before the height was known do not compare
      plog.add(now / 1000, wx::sea_level_hpa(env_.hpa, sh_.alt_m, env_.temp_c));
    }
  }
  if (env_.ok && due(now, t_wx_, 60000)) publish_local_weather(now);
  if (sh_.mode == MODE_LEVEL && due(now, t_tilt_, 50)) { // bubble level, 20 Hz, low-passed
    float ax, ay, az;
    if (hal_.imu->read(ax, ay, az)) {
      float p = atan2f(ay, sqrtf(ax * ax + az * az)) * 57.29578f, r = atan2f(-ax, az) * 57.29578f;
      pitch_ += 0.35f * (p - pitch_); roll_ += 0.35f * (r - roll_);
      if (sh_.level_zero) {
        sh_.level_zero = false; Cmd c(CMD_SET_SETTINGS); c.settings = sh_.settings;
        c.settings.level_p = (int16_t)lroundf(pitch_ * 100); c.settings.level_r = (int16_t)lroundf(roll_ * 100); bus_.cmds.push(c);
      }
      Event e(EV_TILT, now); e.u.tilt.pitch = pitch_ - sh_.settings.level_p / 100.0f; e.u.tilt.roll = roll_ - sh_.settings.level_r / 100.0f; bus_.events.push(e);
    }
  }
  if (due(now, t_led_, 250)) {
    bool blink = (now / 250) & 1;
    if (sh_.sos) hal_.led->set(blink ? 255 : 0, 0, 0);
    else if (sh_.mode == MODE_SWEEP && sh_.rf_state == corr::UNEXPLAINED) hal_.led->set(160, 0, 200);
    else if (hal_.charger->charging()) hal_.led->set(40, 16, 0);
    else hal_.led->set(0, 0, 0);
  }
}

void HouseSvc::publish_local_weather(uint32_t now) {
  Event e(EV_WEATHER, now); Weather& w = e.u.wx; memset(&w, 0, sizeof w);
  w.online = false; w.temp_c = env_.temp_c; w.rh = (uint8_t)env_.rh; w.hpa = wx::sea_level_hpa(env_.hpa, sh_.alt_m, env_.temp_c);
  float dp = 0; bool have = plog.trend(dp); w.dp3h = have ? dp : 0;
  uint32_t t = sh_.utc(now); wx::Local l = wx::local_forecast(sh_.have_alt ? w.hpa : 1013.0f, // without the height only the trend means something
    w.dp3h, t ? clk::from_unix(t).month : 6, !sh_.have_pos || sh_.last_lat_e7 >= 0);
  w.cond = have ? l.cond : wx::UNKNOWN; w.trend = have ? l.trend : 0;
  snprintf(w.text, sizeof w.text, "%s", have ? l.text : "Learning the pressure trend");
  bus_.events.push(e);
}

// ---------------------------------------------------------------- network
int NetSvc::load_networks(const char* t, char ssid[][33], char pass[][64], int max) {
  int n = 0;
  while (t && *t && n < max) {
    const char* nl = strchr(t, '\n'); size_t len = nl ? (size_t)(nl - t) : strlen(t);
    const char* tab = (const char*)memchr(t, '\t', len);
    if (tab && tab > t && *t != '#') {
      size_t a = (size_t)(tab - t), b = len - a - 1; if (b && t[a + b] == '\r') b--;
      if (a < 33 && b < 64) { memcpy(ssid[n], t, a); ssid[n][a] = 0; memcpy(pass[n], tab + 1, b); pass[n][b] = 0; n++; }
    }
    t = nl ? nl + 1 : nullptr;
  }
  return n;
}
void NetSvc::publish(uint32_t now) {
  Event e(EV_NET, now); NetStatus& s = e.u.net;
  s.state = state_; s.known = (uint8_t)n_nets_; s.ap = ap_; s.ap_clients = ap_ ? hal_.net->ap_clients() : 0; s.ap_failed = ap_failed_;
  s.rssi = state_ == NET_ONLINE ? hal_.net->sta_rssi() : 0;
  if (state_ == NET_ONLINE || state_ == NET_CONNECTING) snprintf(s.ssid, sizeof s.ssid, "%s", ssid_[try_ % (n_nets_ ? n_nets_ : 1)]);
  if (state_ == NET_ONLINE) hal_.net->ip(s.ip, sizeof s.ip);
  snprintf(s.ap_ssid, sizeof s.ap_ssid, "%s", ap_ssid_); snprintf(s.ap_pass, sizeof s.ap_pass, "%s", ap_pass_);
  bus_.events.push(e); last_pub_ = state_;
}
void NetSvc::ota_status(uint32_t now, uint8_t st, uint8_t prog) {
  ota_.state = st; ota_.progress = prog;
  Event e(EV_OTA, now); e.u.ota = ota_; bus_.events.push(e);
}
void NetSvc::fetch_weather(uint32_t now) {
  if (!sh_.have_pos) return; // retried on the next period; the UI says a fix is needed
  char url[384]; wx::open_meteo_url(url, sizeof url, sh_.last_lat_e7 / 1e7, sh_.last_lon_e7 / 1e7);
  int n = hal_.net->http_get(url, buf_, sizeof buf_ - 1); wx_due_ = false; t_wx_ = now;
  if (n <= 0) return;
  buf_[n] = 0; Event e(EV_WEATHER, now); int32_t off = 0;
  if (!wx::parse_open_meteo(buf_, e.u.wx, off)) return;
  bus_.events.push(e);
  if (off / 60 != sh_.settings.tz_min) { Event t(EV_TIME, now); t.u.time.utc = 0; t.u.time.tz_min = (int16_t)(off / 60); t.u.time.source = 0; bus_.events.push(t); }
}
void NetSvc::check_update(uint32_t now) {
  ota_due_ = false; t_ota_ = now; ota_status(now, OTA_CHECKING);
  int n = hal_.net->http_get(ota::MANIFEST_URL, buf_, sizeof buf_ - 1);
  if (n <= 0) { ota_status(now, OTA_ERROR); return; }
  buf_[n] = 0;
  if (!ota::parse_manifest(buf_, man_)) { ota_status(now, OTA_ERROR); return; }
  snprintf(ota_.version, sizeof ota_.version, "%s", man_.version); snprintf(ota_.notes, sizeof ota_.notes, "%.59s", man_.notes); ota_.size = man_.size;
  ota_status(now, ota::should_offer(man_, SS_FW_VERSION) ? OTA_AVAILABLE : OTA_UP_TO_DATE);
}
void NetSvc::load_known() { // inside the device; networks from a /wifi.txt on the card are taken over once
  char txt[1024]; int n = hal_.flash->read("nets", txt, sizeof txt - 1);
  if (n < 0) { n = hal_.storage->mounted() ? hal_.storage->read("/wifi.txt", txt, sizeof txt - 1) : -1; if (n > 0) { txt[n] = 0; hal_.flash->write("nets", txt); } }
  txt[n > 0 ? n : 0] = 0; n_nets_ = load_networks(txt, ssid_, pass_, 4);
}
void NetSvc::add_network(const char* line) { // newest first, one entry per name, four at most
  const char* tab = strchr(line, '\t'); if (!tab || tab == line) return;
  char add[1][33], pw[1][64]; if (!load_networks(line, add, pw, 1)) return;
  int same = -1; for (int i = 0; i < n_nets_; i++) if (!strcmp(ssid_[i], add[0])) same = i;
  char one[100]; snprintf(one, sizeof one, "%s\t%s\n", add[0], pw[0]); write_known(same, one);
}
void NetSvc::write_known(int skip, const char* first) {
  char out[512]; int o = snprintf(out, sizeof out, "%s", first);
  for (int i = 0, k = first[0] ? 1 : 0; i < n_nets_ && k < 4; i++) if (i != skip) { o += snprintf(out + o, sizeof out - (size_t)o, "%s\t%s\n", ssid_[i], pass_[i]); k++; }
  hal_.flash->write("nets", out); load_known();
}
void NetSvc::forget_network(int k) {
  if (k < 0 || k >= n_nets_) return;
  bool joined = (state_ == NET_ONLINE || state_ == NET_CONNECTING) && k == try_ % n_nets_; char now[33]; snprintf(now, sizeof now, "%s", ssid_[try_ % n_nets_]); write_known(k, "");
  if (joined) { hal_.net->sta_end(); synced_ = false; try_ = 0; state_ = n_nets_ ? NET_SCANNING : NET_NO_NETWORK; } else for (int i = 0; i < n_nets_; i++) if (!strcmp(ssid_[i], now)) try_ = i;
}
void NetSvc::publish_known(uint32_t now) { Event e(EV_NETS, now); e.u.nets.n = (uint8_t)n_nets_; for (int i = 0; i < n_nets_ && i < 4; i++) snprintf(e.u.nets.name[i], 33, "%s", ssid_[i]); bus_.events.push(e); }
void NetSvc::begin_join(uint32_t now, bool on) {
  want_ = on;
  if (on) { load_known(); try_ = 0; state_ = n_nets_ ? NET_SCANNING : NET_NO_NETWORK; t_retry_ = now; }
  else { hal_.net->sta_end(); state_ = NET_OFF; synced_ = false; }
  publish(now);
}
void NetSvc::tick(uint32_t now) {
  Cmd c;
  if (!loaded_ && sh_.settings_rev) { loaded_ = true; load_known(); publish_known(now); char fw[16] = ""; int n = hal_.flash->read("fw", fw, sizeof fw - 1); fw[n > 0 ? n : 0] = 0;
    if (hal_.sys->went_back()) ota_status(now, OTA_WENT_BACK); else if (n > 0 && strcmp(fw, SS_FW_VERSION)) ota_status(now, OTA_UPDATED);
    if (strcmp(fw, SS_FW_VERSION)) hal_.flash->write("fw", SS_FW_VERSION);
  }
  if (loaded_ && rev_ != sh_.settings_rev) { rev_ = sh_.settings_rev; if (sh_.settings.wifi != want_) begin_join(now, sh_.settings.wifi); }
  while (inbox.pop(c)) {
    if (c.type == CMD_NET) {
      begin_join(now, c.a != 0);
    } else if (c.type == CMD_HOTSPOT) {
      if (c.a && !ap_) {
        uint16_t id = hal_.sys->node_id(); snprintf(ap_ssid_, sizeof ap_ssid_, "SignalScout-%04X", id);
        uint32_t k = (uint32_t)id * 2654435761u; snprintf(ap_pass_, sizeof ap_pass_, "ss%08lx", (unsigned long)(k ^ 0x5C5C5C5Cu));
        ap_ = hal_.net->ap_begin(ap_ssid_, ap_pass_); ap_failed_ = !ap_;
      } else if (!c.a && ap_) { hal_.net->ap_end(); ap_ = false; }
      publish(now);
    } else if (c.type == CMD_OTA) {
      if (c.a == 0) { if (state_ == NET_ONLINE) check_update(now); else ota_status(now, OTA_ERROR); }
      else if (c.a == 1 && ota_.state == OTA_AVAILABLE) {
        if (sh_.sos) continue;
        installing_ = hal_.net->ota_begin(man_.url, man_.size, man_.sha256); ota_status(now, installing_ ? OTA_DOWNLOADING : OTA_ERROR);
      } else if (c.a == 2 && (ota_.state == OTA_READY || hal_.net->ota_poll() > 100) && !sh_.sos) hal_.net->restart(); // also after a web-console upload
    } else if (c.type == CMD_WX_REFRESH) { wx_due_ = true; }
    else if (c.type == CMD_WIFI_ADD) {
      c.text[sizeof c.text - 1] = 0; add_network(c.text); publish_known(now); if (want_ && state_ != NET_ONLINE) begin_join(now, true); else publish(now);
    } else if (c.type == CMD_WIFI_FORGET) { forget_network(c.a); publish_known(now); publish(now); }
  }
  // station state machine: try each saved network in turn
  if (want_ && n_nets_) {
    uint8_t hw = hal_.net->sta_state();
    if (state_ == NET_SCANNING || ((state_ == NET_NO_NETWORK || state_ == NET_FAILED) && (int32_t)(now - t_retry_) >= 0)) {
      hal_.net->sta_begin(ssid_[try_ % n_nets_], pass_[try_ % n_nets_]); state_ = NET_CONNECTING; t_join_ = now;
    } else if (state_ == NET_CONNECTING) {
      if (hw == NET_ONLINE) { state_ = NET_ONLINE; wx_due_ = true; ota_due_ = sh_.settings.auto_update; }
      else if (hw == NET_FAILED || (uint32_t)(now - t_join_) > JOIN_TIMEOUT_MS) {
        hal_.net->sta_end(); try_++;
        if (try_ % n_nets_ == 0) { state_ = NET_NO_NETWORK; t_retry_ = now + RETRY_MS; } else state_ = NET_SCANNING;
      }
    } else if (state_ == NET_ONLINE && hw != NET_ONLINE) { state_ = NET_SCANNING; synced_ = false; }
  }
  if (state_ == NET_ONLINE) {
    uint32_t utc;
    if (!synced_ && hal_.net->ntp(utc)) { synced_ = true; sh_.utc0 = utc - now / 1000; Event t(EV_TIME, now); t.u.time.utc = utc; t.u.time.tz_min = sh_.settings.tz_min; t.u.time.source = 2; bus_.events.push(t); }
    if (wx_due_ || (uint32_t)(now - t_wx_) >= WX_PERIOD_MS) fetch_weather(now);
    if (sh_.settings.auto_update && (ota_due_ || (uint32_t)(now - t_ota_) >= OTA_PERIOD_MS) && !installing_) check_update(now);
  }
  if (installing_) {
    int p = hal_.net->ota_poll();
    if (p < 0) { installing_ = false; ota_status(now, OTA_ERROR); }
    else if (p > 100) { installing_ = false; ota_status(now, OTA_READY, 100); }
    else if (p != ota_.progress) ota_status(now, p >= 100 ? OTA_VERIFYING : OTA_DOWNLOADING, (uint8_t)p);
  }
  if (state_ != last_pub_ || due(now, t_pub_, 5000)) publish(now);
}

// ---------------------------------------------------------------- wifi / ble scan
static uint32_t addr_hash(const uint8_t* a) { uint32_t h = 2166136261u; for (int i = 0; i < 6; i++) h = (h ^ a[i]) * 16777619u; return h ? h : 1; }
void ScanSvc::load_met() {
  char b[MAX_MET * 9 + 1]; int n = hal_.flash->read("met", b, sizeof b - 1); n_met_ = 0; b[n > 0 ? n : 0] = 0;
  for (char* p = b; *p && n_met_ < MAX_MET;) { char* e; unsigned long v = strtoul(p, &e, 16); if (e == p) break; met_[n_met_++] = (uint32_t)v; p = e; }
  met_w_ = n_met_ % MAX_MET; first_look_ = n_met_ == 0;
}
void ScanSvc::save_met() {
  char b[MAX_MET * 9 + 1]; int o = 0; b[0] = 0;
  for (int i = 0; i < n_met_; i++) o += snprintf(b + o, sizeof b - (size_t)o, "%08lx ", (unsigned long)met_[i]);
  hal_.flash->write("met", b);
}
// "New here" means: an address that does not rotate, and that this device has never met.
bool ScanSvc::check_fresh(const BleDev& d, uint32_t now) {
  if (n_met_ < 0) load_met();
  if (!d.stable) return false;
  uint32_t h = addr_hash(d.addr);
  for (int i = 0; i < n_met_; i++) if (met_[i] == h) return false;
  auto keep = [&] { met_[met_w_] = h; met_w_ = (met_w_ + 1) % MAX_MET; if (n_met_ < MAX_MET) n_met_++; };
  if (first_look_) { keep(); return false; }
  for (int i = 0; i < n_fresh_; i++) if (fresh_[i].h == h) {
    if ((uint32_t)(now - fresh_[i].t0) < FRESH_MS) return true;
    fresh_[i] = fresh_[--n_fresh_]; keep(); save_met(); return false;
  }
  if (n_fresh_ == MAX_FRESH) { for (int i = 1; i < n_fresh_; i++) fresh_[i - 1] = fresh_[i]; n_fresh_--; }
  fresh_[n_fresh_].h = h; fresh_[n_fresh_++].t0 = now; return true;
}
void ScanSvc::find(uint32_t now) { // one target, as often as the radio allows
  if (!finding_) { finding_ = true; if (find_kind_ == 1) hal_.wifi->start(find_ch_); else hal_.ble->start(600); return; }
  Event e(EV_FIND, now); int n;
  if (find_kind_ == 1) { n = hal_.wifi->poll(aps_, MAX_AP); for (int i = 0; i < n; i++) if (!memcmp(aps_[i].bssid, find_addr_, 6)) { e.u.find.seen = true; e.u.find.rssi = aps_[i].rssi; } }
  else { n = hal_.ble->poll(bles_, MAX_BLE); for (int i = 0; i < n; i++) if (!memcmp(bles_[i].addr, find_addr_, 6)) { e.u.find.seen = true; e.u.find.rssi = bles_[i].rssi; } }
  if (n < 0) return;
  finding_ = false; bus_.events.push(e);
}
void ScanSvc::tick(uint32_t now) {
  uint8_t mode = sh_.mode;
  Cmd c;
  while (inbox.pop(c)) if (c.type == CMD_FIND) { find_kind_ = (uint8_t)c.a; memcpy(find_addr_, c.text, 6); find_ch_ = (uint8_t)c.text[6]; }
  if (mode == MODE_FIND && find_kind_ && (st_ == IDLE || finding_)) { find(now); return; }
  if (finding_) { finding_ = false; st_ = IDLE; next_ = now + 700; } // let the short scan run out
  bool want = (mode == MODE_FIELD || mode == MODE_SWEEP || mode == MODE_GLANCE);
  switch (st_) {
    case IDLE:
      if (want && (int32_t)(now - next_) >= 0) { hal_.wifi->start(); st_ = WIFI; }
      break;
    case WIFI: {
      int n = hal_.wifi->poll(aps_, MAX_AP);
      if (n < 0) break;
      bus_.events.push(Event(EV_WIFI_BEGIN, now));
      double sum = 0; float best = -200;
      for (int i = 0; i < n; i++) {
        Event e(EV_WIFI_AP, now); e.u.ap = aps_[i]; bus_.events.push(e);
        sum += corr::dbm_to_mw(aps_[i].rssi); if (aps_[i].rssi > best) best = aps_[i].rssi;
      }
      bus_.events.push(Event(EV_WIFI_END, now));
      wifi_sum_mw_ = (float)sum; sh_.n_wifi = (uint8_t)n; sh_.strongest_wifi = best;
      hal_.ble->start(2500); st_ = BLE;
      break;
    }
    case BLE: {
      int n = hal_.ble->poll(bles_, MAX_BLE);
      if (n < 0) break;
      bus_.events.push(Event(EV_BLE_BEGIN, now));
      double sum = wifi_sum_mw_; float best = -200;
      for (int i = 0; i < n; i++) {
        bles_[i].fresh = check_fresh(bles_[i], now);
        Event e(EV_BLE_DEV, now); e.u.ble = bles_[i]; bus_.events.push(e);
        sum += corr::dbm_to_mw(bles_[i].rssi); if (bles_[i].rssi > best) best = bles_[i].rssi;
      }
      if (first_look_) { first_look_ = false; if (n) save_met(); }
      bus_.events.push(Event(EV_BLE_END, now));
      sh_.n_ble = (uint8_t)n; sh_.strongest_ble = best; sh_.known_sum_dbm = (float)corr::mw_to_dbm(sum); sh_.known_ready = true;
      st_ = IDLE; next_ = now + (mode == MODE_FIELD ? 1500 : mode == MODE_GLANCE ? 30000 : 6000);
      break;
    }
  }
}

// ---------------------------------------------------------------- sweep (sled link)
void SweepSvc::send(uint8_t type, const uint8_t* p, uint8_t n) {
  uint8_t buf[proto::MAX_PAYLOAD + proto::OVERHEAD];
  size_t len = proto::encode(type, seq_++, p, n, buf, sizeof buf);
  if (len) hal_.sled->write(buf, (int)len);
}
void SweepSvc::tick(uint32_t now) {
  bool want = (sh_.mode == MODE_SWEEP);
  if (want != streaming_) {
    streaming_ = want; hal_.sled->wake(want);
    send(want ? proto::T_WAKE : proto::T_SLEEP, nullptr, 0);
    if (want) { uint8_t p[4]; proto::Hello h{proto::ROLE_BASE, proto::VERSION, 0x0100}; send(proto::T_HELLO, p, (uint8_t)proto::pack(h, p)); }
  }
  uint8_t buf[128]; int n;
  while ((n = hal_.sled->read(buf, sizeof buf)) > 0) {
    for (int i = 0; i < n; i++) {
      if (!parser_.feed(buf[i])) continue;
      const proto::Frame& f = parser_.frame; last_rx_ = now;
      if (!linked_) { linked_ = true; Event e(EV_SLED, now); e.u.sled.linked = true; e.u.sled.fw = sled_fw_; bus_.events.push(e); }
      if (f.type == proto::T_HELLO) {
        proto::Hello h; if (proto::unpack(f.payload, f.len, h)) { sled_fw_ = h.fw_ver; Event e(EV_SLED, now); e.u.sled.linked = true; e.u.sled.fw = sled_fw_; bus_.events.push(e); }
      } else if (f.type == proto::T_VERDICT) {
        if (proto::unpack(f.payload, f.len, verdict_)) { have_verdict_ = true; last_verdict_ = now; }
      } else if (f.type == proto::T_RF_SAMPLE) {
        proto::RfSample s; if (!proto::unpack(f.payload, f.len, s)) continue;
        Event e(EV_RF, now); RfReading& r = e.u.rf;
        r.dbm = s.avg_cdbm / 100.0f; r.min_dbm = s.min_cdbm / 100.0f; r.max_dbm = s.max_cdbm / 100.0f; r.floor_dbm = s.floor_cdbm / 100.0f;
        if (have_verdict_ && (uint32_t)(now - last_verdict_) < 3000) { // Linux side is alive: use its verdict
          r.state = verdict_.state; r.confidence = verdict_.confidence; r.excess_db = verdict_.excess_cdb / 100.0f;
          r.expected_dbm = verdict_.expected_cdbm / 100.0f; r.from_sled_verdict = true;
        } else { // fallback: same algorithm, run locally on the base's own scan
          corr::Result c = corr::classify(r.dbm, r.floor_dbm, sh_.known_sum_dbm);
          r.state = c.state; r.confidence = c.confidence; r.excess_db = c.excess_db; r.expected_dbm = c.expected_dbm;
        }
        if (!sh_.known_ready && !r.from_sled_verdict) r.state = corr::QUIET; // nothing to compare with before the first Wi-Fi and Bluetooth look
        sh_.rf_state = r.state;
        if (streaming_) bus_.events.push(e);
        if (sh_.settings.logging && due(now, t_log_, 1000)) {
          LogLine l; snprintf(l.path, sizeof l.path, "/sweep.csv");
          snprintf(l.line, sizeof l.line, "%lu,%.1f,%.1f,%.1f,%.1f,%u,%.1f,%u,%u", (unsigned long)now, r.dbm, r.min_dbm, r.max_dbm, r.floor_dbm,
                   r.state, r.excess_db, (unsigned)sh_.n_wifi, (unsigned)sh_.n_ble);
          log_.push(l);
        }
      }
    }
  }
  if (linked_ && (uint32_t)(now - last_rx_) > 2500) {
    linked_ = false; have_verdict_ = false; sh_.rf_state = 0;
    Event e(EV_SLED, now); e.u.sled.linked = false; bus_.events.push(e);
  }
  if (due(now, t_ping_, 1000) && !streaming_) send(proto::T_PING, nullptr, 0);
  if (streaming_ && due(now, t_summary_, 2000)) {
    proto::ScanSummary s; s.n_wifi = sh_.n_wifi; s.n_ble = sh_.n_ble;
    s.strongest_wifi_cdbm = (int16_t)(sh_.strongest_wifi * 100); s.strongest_ble_cdbm = (int16_t)(sh_.strongest_ble * 100);
    s.sum_cdbm = (int16_t)(sh_.known_sum_dbm * 100);
    uint8_t p[8]; send(proto::T_SCAN_SUMMARY, p, (uint8_t)proto::pack(s, p));
  }
}

// ---------------------------------------------------------------- gnss
void GnssSvc::configure() {
  uint8_t buf[128]; psm_ = sh_.settings.gnss_psm || sh_.settings.saver;
  size_t n = ubx::boot_config(psm_, buf, sizeof buf);
  hal_.gnss->write(buf, (int)n); cfg_sent_ = true;
}
void GnssSvc::tick(uint32_t now) {
  // (Re)send the configuration until NAV-PVT shows up, and whenever power-save changes.
  if ((!got_pvt_ && due(now, t_cfg_, 2000)) || (cfg_sent_ && psm_ != (sh_.settings.gnss_psm || sh_.settings.saver))) configure();
  uint8_t buf[128]; int n;
  while ((n = hal_.gnss->read(buf, sizeof buf)) > 0)
    for (int i = 0; i < n; i++) {
      if (!parser_.feed(buf[i])) continue;
      Event e(EV_GNSS, now);
      if (!ubx::decode_nav_pvt(parser_.msg, e.u.gnss)) continue;
      got_pvt_ = true; last_pvt_ = now;
      const GnssFix& f = e.u.gnss;
      sh_.fix = f.valid ? 1 : 0;
      if (f.valid) { sh_.lat_e7 = (int32_t)llround(f.lat * 1e7); sh_.lon_e7 = (int32_t)llround(f.lon * 1e7); sh_.last_lat_e7 = sh_.lat_e7; sh_.last_lon_e7 = sh_.lon_e7; sh_.alt_m = f.alt_m; sh_.have_alt = true; sh_.last_fix_ms = now ? now : 1; sh_.have_pos = true; }
      if (f.time_valid && f.year >= 2026) sh_.utc0 = clk::to_unix(f.year, f.month, f.day, f.hour, f.minute, f.second) - now / 1000;
      bus_.events.push(e);
      if (sh_.settings.logging && f.valid && due(now, t_log_, 5000)) {
        LogLine l; snprintf(l.path, sizeof l.path, "/track.csv");
        snprintf(l.line, sizeof l.line, "%04u-%02u-%02uT%02u:%02u:%02uZ,%.7f,%.7f,%.1f,%u,%.1f", f.year, f.month, f.day, f.hour, f.minute, f.second,
                 f.lat, f.lon, f.alt_m, f.sats, f.hacc_m);
        log_.push(l);
      }
    }
  if (got_pvt_ && (uint32_t)(now - last_pvt_) > 5000) { // receiver went silent
    got_pvt_ = false; sh_.fix = 0; Event e(EV_GNSS, now); bus_.events.push(e);
  }
}

// ---------------------------------------------------------------- mesh
MeshSvc::MeshSvc(Bus& b, Hal& h, Shared& s, SsQueue<LogLine>& log)
    : bus_(b), hal_(h), sh_(s), log_(log), node_(h.sys->node_id(), h.sys->random()) { memset(out_, 0, sizeof out_); memset(shown_, 0, sizeof shown_); }
void MeshSvc::start_radio() {
  const Settings& st = sh_.settings; started_ = true; ch_ = st.lora_channel; pw_ = st.lora_power;
  LoraConfig c; c.freq_mhz = lora::CHANNELS[ch_ % lora::N_CHANNELS]; c.bw_khz = lora::BW_KHZ;
  c.sf = (uint8_t)lora::SF; c.cr = (uint8_t)lora::CR; c.sync = lora::SYNC; c.preamble = (uint8_t)lora::PREAMBLE;
  c.power_dbm = (int8_t)(pw_ > 22 ? 22 : pw_);
  radio_ok_ = hal_.lora->begin(c);
}
void MeshSvc::status(uint32_t now) {
  Event e(EV_LORA, now); LoraStatus& l = e.u.lora;
  l.ok = radio_ok_; l.asleep = asleep_; l.channel = sh_.settings.lora_channel; l.node_id = node_.id(); l.tx_count = tx_; l.rx_count = rx_;
  float t = duty_.tokens() / 60.0f; l.budget_pct = (uint8_t)(t > 100 ? 100 : (t < 0 ? 0 : t));
  bus_.events.push(e);
}
// Where we are, or the last place we know and how old it is.
mesh::Position MeshSvc::here(uint32_t now) const {
  mesh::Position p; p.lat_e7 = sh_.last_lat_e7; p.lon_e7 = sh_.last_lon_e7; p.batt_pct = sh_.batt_pct;
  p.fix = sh_.fix ? mesh::FIX_LIVE : sh_.have_pos ? mesh::FIX_LAST : mesh::FIX_NONE; p.age_min = sh_.place_age_min(now); return p;
}
void MeshSvc::sos_packet(uint32_t now, bool clear) {
  uint8_t b[mesh::POSITION_BYTES]; mesh::pack(here(now), b);
  uint16_t id = node_.originate(clear ? mesh::SOS_CLEAR : mesh::SOS, b, sizeof b, now, mesh::BROADCAST, 5);
  if (!clear) { sos_ids_[sos_w_] = id; sos_w_ = (uint8_t)((sos_w_ + 1) % 8); }
  else { // "I am OK" goes out three times whatever comes back: everyone should hear it
    node_.repeat(id, 1, mesh::SOS_CLEAR, b, sizeof b, now + 5000, mesh::BROADCAST, 5); node_.repeat(id, 2, mesh::SOS_CLEAR, b, sizeof b, now + 12000, mesh::BROADCAST, 5);
  }
}
void MeshSvc::sent_event(uint32_t now, uint16_t id, uint8_t kind, uint8_t state, uint8_t tries, uint16_t by, bool person) {
  Event e(EV_SENT, now); e.u.sent.id = id; e.u.sent.kind = kind; e.u.sent.state = state; e.u.sent.tries = tries; e.u.sent.by = by; e.u.sent.person = person; bus_.events.push(e);
}
// Send something that wants an answer: try up to three times until one comes back.
void MeshSvc::track(uint32_t now, mesh::Type t, const uint8_t* p, uint8_t n, uint16_t dst, const char* text) {
  uint16_t id = node_.originate(t, p, n, now, dst);
  Event e(EV_MSG, now); MeshText& m = e.u.msg; m.src = node_.id(); m.dst = dst; m.id = id; m.kind = t; m.mine = true; m.t_ms = now; snprintf(m.text, sizeof m.text, "%s", text); bus_.events.push(e);
  if (!id || !radio_ok_) { sent_event(now, id, t, SENT_NO_ANSWER, 0); return; }
  int k = 0; for (int i = 0; i < 4; i++) { if (!out_[i].used) { k = i; break; } if (out_[i].done && !out_[k].done) k = i; }
  Out& o = out_[k]; if (o.used && !o.done) sent_event(now, o.id, o.kind, SENT_NO_ANSWER, o.tries);
  o.used = true; o.done = false; o.id = id; o.dst = dst; o.kind = t; o.len = n; o.tries = 1; if (n) memcpy(o.payload, p, n); o.next = now + TRY_MS;
  sent_event(now, id, t, SENT_SENDING, 1);
  LogLine l; snprintf(l.path, sizeof l.path, "/mesh.csv"); snprintf(l.line, sizeof l.line, "%lu,tx,%04X,0,0,0,%s", (unsigned long)now, dst, text); if (sh_.settings.logging) log_.push(l);
}
void MeshSvc::retry(uint32_t now) {
  for (Out& o : out_) {
    if (!o.used || (int32_t)(now - o.next) < 0) continue;
    if (o.done) { o.used = false; continue; }
    if (o.tries >= TRIES) { o.used = false; sent_event(now, o.id, o.kind, SENT_NO_ANSWER, o.tries); continue; }
    if (o.kind == mesh::POSITION) mesh::pack(here(now), o.payload); // the newest place, not the one from the first try
    node_.repeat(o.id, o.tries, (mesh::Type)o.kind, o.payload, o.len, now, o.dst); o.tries++; o.next = now + TRY_MS;
    sent_event(now, o.id, o.kind, SENT_SENDING, o.tries);
  }
}
void MeshSvc::answered(const mesh::Packet& p, uint32_t now) {
  mesh::Ack a; if (!mesh::unpack(p.payload, p.len, a)) return;
  if (a.type == mesh::SOS) {
    if (!sh_.sos) return;
    for (uint16_t id : sos_ids_) if (id && id == a.id) { sent_event(now, a.id, mesh::SOS, SENT_OK, 0, p.src, a.person != 0); return; }
    if (a.person) sent_event(now, a.id, mesh::SOS, SENT_OK, 0, p.src, true); // "I'm coming" may name an older one
    return;
  }
  for (Out& o : out_) if (o.used && o.id == a.id && o.kind == a.type) { if (!o.done) { o.done = true; o.next = now + 15000; } sent_event(now, o.id, o.kind, SENT_OK, o.tries, p.src, false); }
}
bool MeshSvc::already_shown(uint16_t src, uint16_t id) {
  id = mesh::base_id(id); for (auto& s : shown_) if (s.src == src && s.id == id) return true;
  shown_[shown_w_].src = src; shown_[shown_w_].id = id; shown_w_ = (shown_w_ + 1) % 32; return false;
}
// Somebody we have not heard for a while: say hello back soon, so both lists fill.
void MeshSvc::met(uint16_t src, uint32_t now) {
  for (int i = 0; i < n_peers_; i++) if (peers_[i].id == src) { bool old = (uint32_t)(now - peers_[i].t) > 2 * HELLO_MS; peers_[i].t = now; if (!old) return; t_hello_ = now + 1000 + hal_.sys->random() % 3000; return; }
  int k = n_peers_ < 16 ? n_peers_++ : 0; if (n_peers_ == 16) for (int i = 1; i < 16; i++) if ((int32_t)(peers_[i].t - peers_[k].t) < 0) k = i;
  peers_[k].id = src; peers_[k].t = now; t_hello_ = now + 1000 + hal_.sys->random() % 3000;
}
void MeshSvc::hello(uint32_t now) {
  uint8_t b[17]; b[0] = sh_.batt_pct; char nm[16]; snprintf(nm, sizeof nm, "%s", sh_.settings.name); size_t n = strlen(nm); memcpy(b + 1, nm, n);
  node_.originate(mesh::HELLO, b, (uint8_t)(n + 1), now); t_hello_ = now + HELLO_MS * (sh_.settings.saver ? 2 : 1);
}
void MeshSvc::deliver(const mesh::RxResult& r, float rssi, float snr, uint32_t now) {
  const mesh::Packet& p = r.pkt;
  if (p.type == mesh::ACK) { if (p.dst == node_.id()) answered(p, now); return; }
  bool wants = p.type == mesh::TEXT || p.type == mesh::POSITION || p.type == mesh::ASK_POS || p.type == mesh::SOS;
  if (wants) node_.acknowledge(p, false, now);
  if (already_shown(p.src, p.id)) return;
  Event e(EV_MSG, now); MeshText& m = e.u.msg;
  m.src = p.src; m.dst = p.dst; m.id = mesh::base_id(p.id); m.kind = p.type; m.rssi = rssi; m.snr = snr; m.hops = p.hops; m.t_ms = now; m.age_min = mesh::AGE_UNKNOWN;
  if (p.type == mesh::TEXT || p.type == mesh::HELLO) {
    const uint8_t* t = p.payload; size_t n = p.len; if (p.type == mesh::HELLO) { if (!n) return; m.batt = t[0]; t++; n--; }
    if (n > sizeof m.text - 1) n = sizeof m.text - 1;
    memcpy(m.text, t, n); m.text[n] = 0;
    if (p.type == mesh::HELLO) { m.text[15] = 0; clean_name(m.text); if (m.text[0]) { Cmd c(CMD_NAME, p.src); snprintf(c.text, sizeof c.text, "%s", m.text); bus_.cmds.push(c); } }
  } else if (p.type == mesh::SOS || p.type == mesh::SOS_CLEAR || p.type == mesh::POSITION) {
    mesh::Position pos; if (!mesh::unpack(p.payload, p.len, pos)) return;
    m.sos = (p.type == mesh::SOS); m.has_pos = pos.fix != mesh::FIX_NONE; m.live = pos.fix == mesh::FIX_LIVE; m.age_min = pos.age_min;
    m.lat = pos.lat_e7 * 1e-7; m.lon = pos.lon_e7 * 1e-7; m.batt = pos.batt_pct;
    snprintf(m.text, sizeof m.text, "%s", p.type == mesh::SOS ? "SOS" : (p.type == mesh::SOS_CLEAR ? "SOS cleared" : "Position"));
    if (p.type == mesh::SOS) { last_sos_ = p; if (sh_.settings.haptics) hal_.haptics->play(HAP_ALERT); }
  } else if (p.type != mesh::ASK_POS) return;
  met(p.src, now); bus_.events.push(e);
  if (p.type == mesh::HELLO) return;
  LogLine l; snprintf(l.path, sizeof l.path, "/mesh.csv");
  snprintf(l.line, sizeof l.line, "%lu,rx,%04X,%u,%.0f,%.1f,%s", (unsigned long)now, p.src, p.hops, rssi, snr, m.text);
  if (sh_.settings.logging) log_.push(l);
}
void MeshSvc::set_sos(uint32_t now, bool on) {
  if (on == sh_.sos) return;
  hal_.flash->write("sos", on ? "1" : "0"); sh_.sos = on; t_sos_ = now; mute_ = false; memset(sos_ids_, 0, sizeof sos_ids_);
  if (on && !sh_.settings.mesh) { Cmd c(CMD_SET_SETTINGS); c.settings = sh_.settings; c.settings.mesh = true; bus_.cmds.push(c); }
  sos_packet(now, !on);
  if (sh_.settings.haptics) hal_.haptics->play(HAP_ALERT);
  if (!on) { hal_.siren->set(false, 0); siren_on_ = false; }
  Event e(EV_SOS, now); e.u.sos.active = on; bus_.events.push(e);
}
void MeshSvc::tick(uint32_t now) {
  Cmd c;
  while (inbox.pop(c)) {
    uint16_t to = (uint16_t)(c.a ? c.a : mesh::BROADCAST);
    if (c.type == CMD_SEND_TEXT) track(now, mesh::TEXT, (const uint8_t*)c.text, (uint8_t)strnlen(c.text, sizeof Out::payload - 1), to, c.text);
    else if (c.type == CMD_SEND_POS) {
      uint8_t b[mesh::POSITION_BYTES]; mesh::pack(here(now), b);
      if (sh_.have_pos) track(now, mesh::POSITION, b, sizeof b, to, "Position"); else sent_event(now, 0, mesh::POSITION, SENT_NO_ANSWER, 0);
    } else if (c.type == CMD_ASK_POS) track(now, mesh::ASK_POS, nullptr, 0, to, "Where are you?");
    else if (c.type == CMD_COMING) { if (last_sos_.src == to) { mesh::Packet q = last_sos_; node_.acknowledge(q, true, now); } }
    else if (c.type == CMD_SIREN_MUTE) mute_ = c.a != 0;
    else if (c.type == CMD_SOS) set_sos(now, c.a == 2 ? !sh_.sos : c.a != 0);
  }
  bool on = sh_.settings.mesh || sh_.sos || node_.pending_sos();
  if (!on) { if (!asleep_ || !started_) { asleep_ = started_ = true; hal_.lora->sleep(); radio_ok_ = false; status(now); } }
  else if (!started_ || asleep_ || ch_ != sh_.settings.lora_channel || pw_ != sh_.settings.lora_power || (!radio_ok_ && (uint32_t)(now - t_radio_) >= RADIO_RETRY_MS)) {
    asleep_ = false; t_radio_ = now; start_radio(); status(now); if (!t_hello_) t_hello_ = now + 3000 + hal_.sys->random() % 5000;
  }
  if (sh_.sos) {
    if ((uint32_t)(now - t_sos_) >= SOS_PERIOD_MS) { t_sos_ = now; sos_packet(now, false); }
    if (due(now, t_siren_, 400)) { // two-tone siren, only if enabled
      siren_on_ = !siren_on_;
      if (sh_.settings.siren && !mute_) hal_.siren->set(true, siren_on_ ? 3100 : 2600); else hal_.siren->set(false, 0);
    }
  }
  if (radio_ok_) {
    uint8_t buf[mesh::MAX_PACKET]; float rssi = 0, snr = 0;
    int n = hal_.lora->receive(buf, sizeof buf, rssi, snr);
    if (n > 0) {
      mesh::RxResult r = node_.on_receive(buf, (size_t)n, now);
      if (r.valid && !r.duplicate) { rx_++; if (r.deliver) deliver(r, rssi, snr, now); }
    }
    retry(now);
    if ((int32_t)(now - t_hello_) >= 0) hello(now);
    uint8_t prio = 0; size_t tn = node_.next_tx(now, buf, sizeof buf, &prio);
    if (tn) {
      float cost = mesh::airtime_ms(tn, lora::SF, lora::BW_KHZ, lora::CR, lora::PREAMBLE);
      // SOS traffic may overdraw the airtime budget; everything else waits its turn.
      if (duty_.allow(now, cost, prio == mesh::P_SOS)) { if (hal_.lora->send(buf, tn)) tx_++; }
      else node_.hold(buf, tn, prio, now + 1000);
    }
  } else retry(now);
  if (due(now, t_status_, 3000)) status(now);
}

// ---------------------------------------------------------------- storage
int settings_to_text(const Settings& s, char* out, int cap) {
  return snprintf(out, (size_t)cap, "brightness=%u\nhaptics=%u\nsiren=%u\nmetric=%u\ngnss_psm=%u\nlogging=%u\nlora_channel=%u\nlora_power=%u\nmesh=%u\n"
                  "setup_done=%u\nuse=%u\nface=%u\nauto_face=%u\nwhen0=%u\nwhen1=%u\nwhen2=%u\nwhen3=%u\nflag0=%u\nflag1=%u\nflag2=%u\naod=%u\nscreen_off_s=%u\nsaver=%u\nwifi=%u\nauto_update=%u\ntz_min=%d\n"
                  "level_p=%d\nlevel_r=%d\nname=%s\nplace_a=%s\nplace_b=%s\n",
                  s.brightness, s.haptics, s.siren, s.metric, s.gnss_psm, s.logging, s.lora_channel, s.lora_power, s.mesh,
                  s.setup_done, s.use, s.face, s.auto_face, s.when[0], s.when[1], s.when[2], s.when[3], s.flags[0], s.flags[1], s.flags[2], s.aod, s.screen_off_s, s.saver, s.wifi, s.auto_update, s.tz_min,
                  s.level_p, s.level_r, s.name, s.label[0], s.label[1]);
}
void settings_from_text(const char* t, Settings& s) {
  while (t && *t) {
    char line[64]; size_t n = strcspn(t, "\r\n"); size_t k = n < sizeof line - 1 ? n : sizeof line - 1; memcpy(line, t, k); line[k] = 0; t += n; t += strspn(t, "\r\n");
    char* eq = strchr(line, '='); if (!eq || eq == line) continue;
    *eq = 0; const char* key = line; char* str = eq + 1; int val = atoi(str);
    auto word = [&](char (&dst)[16]) { snprintf(dst, sizeof dst, "%s", str); clean_name(dst); };
    auto in = [&](int lo, int hi) { return val < lo ? lo : val > hi ? hi : val; };
    if (!strcmp(key, "name")) { word(s.name); continue; }
    if (!strcmp(key, "place_a")) { word(s.label[0]); continue; }
    if (!strcmp(key, "place_b")) { word(s.label[1]); continue; }
    if (!*str || (*str != '-' && (*str < '0' || *str > '9'))) continue;
    if (!strcmp(key, "brightness")) s.brightness = (uint8_t)in(5, 100);
    else if (!strcmp(key, "haptics")) s.haptics = val != 0;
    else if (!strcmp(key, "siren")) s.siren = val != 0;
    else if (!strcmp(key, "metric")) s.metric = val != 0;
    else if (!strcmp(key, "gnss_psm")) s.gnss_psm = val != 0;
    else if (!strcmp(key, "logging")) s.logging = val != 0;
    else if (!strcmp(key, "lora_channel")) s.lora_channel = (uint8_t)in(0, lora::N_CHANNELS - 1);
    else if (!strcmp(key, "lora_power")) s.lora_power = (uint8_t)in(2, 22);
    else if (!strcmp(key, "mesh")) s.mesh = val != 0;
    else if (!strcmp(key, "setup_done")) s.setup_done = val != 0;
    else if (!strcmp(key, "use")) s.use = (uint8_t)in(0, USE_COUNT - 1);
    else if (!strcmp(key, "face")) s.face = (uint8_t)in(0, FACE_COUNT - 1);
    else if (!strcmp(key, "auto_face")) s.auto_face = val != 0;
    else if (!strncmp(key, "when", 4) && key[4] >= '0' && key[4] <= '3' && !key[5]) s.when[key[4] - '0'] = (uint8_t)in(0, FACE_COUNT - 1);
    else if (!strncmp(key, "flag", 4) && key[4] >= '0' && key[4] <= '2' && !key[5]) s.flags[key[4] - '0'] = (uint8_t)in(0, FL_COUNT - 1);
    else if (!strcmp(key, "aod")) s.aod = val != 0;
    else if (!strcmp(key, "screen_off_s")) s.screen_off_s = (uint8_t)in(10, 240);
    else if (!strcmp(key, "saver")) s.saver = val != 0;
    else if (!strcmp(key, "wifi")) s.wifi = val != 0;
    else if (!strcmp(key, "auto_update")) s.auto_update = val != 0;
    else if (!strcmp(key, "tz_min")) s.tz_min = (int16_t)in(-720, 840);
    else if (!strcmp(key, "level_p")) s.level_p = (int16_t)in(-4500, 4500);
    else if (!strcmp(key, "level_r")) s.level_r = (int16_t)in(-4500, 4500);
  }
}
void StoreSvc::publish_settings(uint32_t now) { Event e(EV_SETTINGS, now); e.u.settings = sh_.settings; bus_.events.push(e); }
void StoreSvc::publish_waypoints(uint32_t now) {
  bus_.events.push(Event(EV_WP_BEGIN, now));
  for (int i = 0; i < n_wp_; i++) { Event e(EV_WP_ITEM, now); e.u.wp = wps_[i]; bus_.events.push(e); }
  bus_.events.push(Event(EV_WP_END, now));
}
void StoreSvc::publish_names(uint32_t now) { for (int i = 0; i < n_names_; i++) { Event e(EV_NAME, now); e.u.name.id = names_[i].id; memcpy(e.u.name.name, names_[i].name, 16); bus_.events.push(e); } }
void StoreSvc::load_places(char* text) {
  n_wp_ = 0;
  for (char* line = strtok(text, "\n"); line && n_wp_ < MAX_WP; line = strtok(nullptr, "\n")) {
    Waypoint w; memset(&w, 0, sizeof w);
    if (sscanf(line, "%15[^,],%lf,%lf", w.name, &w.lat, &w.lon) != 3) continue;
    clean_name(w.name); if (!w.name[0] || !(fabs(w.lat) <= 90) || !(fabs(w.lon) <= 180)) continue;
    wps_[n_wp_++] = w;
  }
}
void StoreSvc::load_names(char* text) {
  n_names_ = 0;
  for (char* line = strtok(text, "\n"); line && n_names_ < MAX_NAMES; line = strtok(nullptr, "\n")) {
    unsigned id = 0; int mine = 0; char nm[16] = {0};
    if (sscanf(line, "%x,%d,%15[^\n]", &id, &mine, nm) != 3) continue;
    clean_name(nm); if (!nm[0] || !id || id > 0xFFFE) continue;
    names_[n_names_].id = (uint16_t)id; names_[n_names_].mine = mine != 0; memcpy(names_[n_names_].name, nm, 16); n_names_++;
  }
}
// Everything you would miss lives inside the device. A card from firmware 1.1 is read once.
void StoreSvc::load() {
  char buf[1200]; int n;
  if (!loaded_) {
    if ((n = hal_.flash->read("settings", buf, sizeof buf - 1)) >= 0) { buf[n] = 0; settings_from_text(buf, sh_.settings); }
    if ((n = hal_.flash->read("places", buf, sizeof buf - 1)) >= 0) { buf[n] = 0; load_places(buf); }
    if ((n = hal_.flash->read("names", buf, sizeof buf - 1)) >= 0) { buf[n] = 0; load_names(buf); }
    if ((n = hal_.flash->read("last", buf, sizeof buf - 1)) > 0) {
      buf[n] = 0; long la = 0, lo = 0, alt = -9999; unsigned long t = 0;
      if (sscanf(buf, "%ld,%ld,%lu,%ld", &la, &lo, &t, &alt) >= 3 && labs(la) <= 900000000L && labs(lo) <= 1800000000L) { sh_.last_lat_e7 = s_lat_ = (int32_t)la; sh_.last_lon_e7 = s_lon_ = (int32_t)lo; sh_.last_fix_utc = (uint32_t)t; sh_.have_pos = true; if (alt > -500 && alt < 9000) { sh_.alt_m = (float)alt; sh_.have_alt = true; } }
    }
  }
  if (!mounted_) return;
  if (hal_.flash->read("settings", buf, 1) < 0 && (n = hal_.storage->read("/settings.txt", buf, sizeof buf - 1)) > 0) { buf[n] = 0; settings_from_text(buf, sh_.settings); save_settings(); }
  if (hal_.flash->read("places", buf, 1) < 0 && (n = hal_.storage->read("/waypoints.csv", buf, sizeof buf - 1)) > 0) { buf[n] = 0; load_places(buf); save_waypoints(); }
}
void StoreSvc::save_settings() { char buf[800]; settings_to_text(sh_.settings, buf, sizeof buf); hal_.flash->write("settings", buf); }
void StoreSvc::save_waypoints() {
  char buf[1024]; int o = 0; buf[0] = 0;
  for (int i = 0; i < n_wp_; i++) o += snprintf(buf + o, sizeof buf - (size_t)o, "%s,%.7f,%.7f\n", wps_[i].name, wps_[i].lat, wps_[i].lon);
  hal_.flash->write("places", buf);
}
void StoreSvc::save_names() {
  char buf[512]; int o = 0; buf[0] = 0;
  for (int i = 0; i < n_names_; i++) o += snprintf(buf + o, sizeof buf - (size_t)o, "%04X,%d,%s\n", names_[i].id, names_[i].mine, names_[i].name);
  hal_.flash->write("names", buf);
}
// The last known place is written when it first appears and then at most every 10 minutes, if it changed by 50 m or so.
void StoreSvc::save_last(uint32_t now) {
  if (!sh_.fix || (t_last_ && (uint32_t)(now - t_last_) < 600000)) return;
  if (t_last_ && labs((long)sh_.last_lat_e7 - s_lat_) < 4500 && labs((long)sh_.last_lon_e7 - s_lon_) < 7500 && (uint32_t)(now - t_last_) < 3600000) return;
  char b[48]; s_lat_ = sh_.last_lat_e7; s_lon_ = sh_.last_lon_e7; t_last_ = now ? now : 1;
  snprintf(b, sizeof b, "%ld,%ld,%lu,%ld", (long)s_lat_, (long)s_lon_, (unsigned long)sh_.utc(now), lroundf(sh_.alt_m)); hal_.flash->write("last", b);
}
void StoreSvc::saved(uint32_t now, uint8_t result, int index) { Event e(EV_SAVED, now); e.u.saved.result = result; e.u.saved.index = (int8_t)index; bus_.events.push(e); }
// You have one truck and one meeting point: a new one replaces the old. Others get a number.
void StoreSvc::name_place(int i, const char* want) {
  char nm[16]; snprintf(nm, sizeof nm, "%.15s", want); clean_name(nm);
  auto taken = [&](const char* s) { for (int k = 0; k < n_wp_; k++) if (k != i && !strcmp(wps_[k].name, s)) return k; return -1; };
  if (!nm[0]) { for (int k = 1; k <= MAX_WP + 1; k++) { snprintf(nm, sizeof nm, "Place %d", k); if (taken(nm) < 0) break; } }
  int o = taken(nm);
  if (o >= 0 && (!strcmp(nm, "Truck") || !strcmp(nm, "Meet here"))) { wps_[o].lat = wps_[i].lat; wps_[o].lon = wps_[i].lon; for (int k = i; k < n_wp_ - 1; k++) wps_[k] = wps_[k + 1]; n_wp_--; return; }
  if (o >= 0) { char base[13]; snprintf(base, sizeof base, "%.12s", nm); for (int k = 2; k <= MAX_WP + 1; k++) { snprintf(nm, sizeof nm, "%s %d", base, k); if (taken(nm) < 0) break; } }
  snprintf(wps_[i].name, sizeof wps_[i].name, "%s", nm);
}
void StoreSvc::publish_log(uint32_t now) { Event e(EV_LOG, now); e.u.log.sweep = lines_[0]; e.u.log.route = lines_[1]; e.u.log.msgs = lines_[2]; e.u.log.stuck = stuck_; bus_.events.push(e); }
void StoreSvc::tick(uint32_t now) {
  if (!loaded_ || due(now, t_mount_, 3000)) {
    bool m = hal_.storage->mounted();
    if (!loaded_ || m != mounted_) {
      mounted_ = m; fails_ = 0; if (stuck_) { stuck_ = false; publish_log(now); } load(); bool first = !loaded_;
      if (!loaded_ && hal_.faults) { Event f(EV_FAULTS, now); f.u.faults = hal_.faults; bus_.events.push(f); }
      if (!loaded_ && sh_.have_pos) { Event q(EV_LAST, now); q.u.last.lat_e7 = sh_.last_lat_e7; q.u.last.lon_e7 = sh_.last_lon_e7; bus_.events.push(q); }
      loaded_ = true; sh_.settings_rev = sh_.settings_rev + 1;
      Event e(EV_STORAGE, now); e.u.storage.mounted = m; bus_.events.push(e);
      publish_settings(now); publish_waypoints(now); publish_names(now);
      if (first) { // an SOS that was on when it crashed goes on; after a normal start it is over
        char on[4] = ""; int n = hal_.flash->read("sos", on, 3); bool had = n > 0 && on[0] == '1', crash = hal_.sys->crashed(); if (had && crash) bus_.cmds.push(Cmd(CMD_SOS, 1)); else if (had) hal_.flash->write("sos", "0");
        if (crash) bus_.events.push(Event(EV_CRASHED, now));
      }
    }
  }
  save_last(now);
  Cmd c;
  while (inbox.pop(c)) {
    if (c.type == CMD_SET_SETTINGS) {
      sh_.settings = c.settings; sh_.settings_rev = sh_.settings_rev + 1; save_settings(); publish_settings(now);
    } else if (c.type == CMD_WP_SAVE) {
      if (!sh_.fix) saved(now, 1, -1);
      else if (n_wp_ >= MAX_WP) saved(now, 2, -1);
      else {
        int i = n_wp_++; memset(&wps_[i], 0, sizeof wps_[i]); wps_[i].lat = sh_.lat_e7 * 1e-7; wps_[i].lon = sh_.lon_e7 * 1e-7;
        name_place(i, c.text); save_waypoints(); publish_waypoints(now); saved(now, 0, i < n_wp_ ? i : n_wp_ - 1);
      }
    } else if (c.type == CMD_WP_RENAME) {
      if (c.a >= 0 && c.a < n_wp_) { name_place(c.a, c.text); save_waypoints(); publish_waypoints(now); }
    } else if (c.type == CMD_WP_DELETE) {
      if (c.a >= 0 && c.a < n_wp_) {
        for (int i = c.a; i < n_wp_ - 1; i++) wps_[i] = wps_[i + 1];
        n_wp_--; save_waypoints(); publish_waypoints(now);
      }
    } else if (c.type == CMD_NAME) {
      uint16_t id = (uint16_t)c.a; bool mine = (c.a >> 16) & 1; char nm[16]; snprintf(nm, sizeof nm, "%.15s", c.text); clean_name(nm); if (!id) continue;
      int k = -1; for (int i = 0; i < n_names_; i++) if (names_[i].id == id) k = i;
      if (k >= 0 && ((names_[k].mine && !mine) || (names_[k].mine == mine && !strcmp(names_[k].name, nm)))) continue;
      if (!nm[0]) continue;
      if (k < 0) { if (n_names_ == MAX_NAMES) { for (int i = 1; i < n_names_; i++) names_[i - 1] = names_[i]; n_names_--; } k = n_names_++; }
      names_[k].id = id; names_[k].mine = mine; memset(names_[k].name, 0, 16); snprintf(names_[k].name, 16, "%s", nm); save_names(); publish_names(now);
    }
  }
  LogLine l; int budget = 4; // a few lines per tick keeps the SPI bus free for LoRa
  while (budget-- > 0 && log_.pop(l)) if (mounted_ && hal_.storage->append(l.path, l.line)) { lines_[l.path[1] == 's' ? 0 : l.path[1] == 't' ? 1 : 2]++; fails_ = 0; if (stuck_) { stuck_ = false; publish_log(now); } }
    else if (mounted_ && fails_ < 200 && ++fails_ >= 3 && !stuck_ && hal_.storage->mounted()) { stuck_ = true; publish_log(now); }
  if (due(now, t_logev_, 2000)) {
    uint16_t sum = (uint16_t)(lines_[0] + lines_[1] + lines_[2]);
    if (sum != lines_pub_) { lines_pub_ = sum; publish_log(now); }
  }
}

// ---------------------------------------------------------------- wiring
Services::Services(Bus& b, Hal& h)
    : bus(b), hal(h), input(b, h, shared), house(b, h, shared), scan(b, h, shared), sweep(b, h, shared, log),
      gnss(b, h, shared, log), mesh(b, h, shared, log), store(b, h, shared, log), net(b, h, shared) {}
void Services::route(uint32_t now) {
  (void)now; Cmd c;
  while (bus.cmds.pop(c)) {
    switch (c.type) {
      case CMD_SET_MODE: shared.mode = (uint8_t)c.a; break;
      case CMD_SEND_TEXT: case CMD_SOS: case CMD_SEND_POS: case CMD_ASK_POS: case CMD_COMING: case CMD_SIREN_MUTE: mesh.inbox.push(c); break;
      case CMD_WP_SAVE: case CMD_WP_DELETE: case CMD_WP_RENAME: case CMD_NAME: case CMD_SET_SETTINGS: store.inbox.push(c); break;
      case CMD_FIND: scan.inbox.push(c); break;
      case CMD_LEVEL_ZERO: shared.level_zero = true; break;
      case CMD_HAPTIC: if (shared.settings.haptics) hal.haptics->play((uint8_t)c.a); break;
      case CMD_NET: case CMD_HOTSPOT: case CMD_OTA: case CMD_WX_REFRESH: case CMD_WIFI_ADD: case CMD_WIFI_FORGET: net.inbox.push(c); break;
      case CMD_BRIGHTNESS: shared.brightness_override = (int16_t)c.a; break;
      case CMD_ERASE: if (!shared.sos) { hal.flash->erase(); hal.net->restart(); } break;
      case CMD_SLEEP: {
        if (shared.sos) break; // never sleep through an active SOS
        uint8_t f[32]; size_t n = ubx::backup_request(f, sizeof f); hal.gnss->write(f, (int)n); // GNSS has no power switch
        hal.backlight->set(0); hal.siren->set(false, 0); hal.led->set(0, 0, 0); hal.sys->deep_sleep();
        break;
      }
    }
  }
}
void Services::tick_all(uint32_t now) {
  route(now); store.tick(now); input.tick(now); house.tick(now); scan.tick(now); sweep.tick(now); gnss.tick(now); mesh.tick(now); net.tick(now);
}
}
