#include "vm.h"
#include "geo.h"
#include "clock.h"
#include "weather.h"
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <initializer_list>
namespace ss { namespace os {

// ---------------------------------------------------------------- scans: one row per thing, kept across looks
template <class T> static void put(Seen<T>* list, int& n, int max, const T& d, const uint8_t* key, size_t off, uint32_t now) {
  int k = -1; for (int i = 0; i < n; i++) if (!memcmp((const uint8_t*)&list[i].d + off, key, 6)) { k = i; break; }
  if (k < 0) { if (n == max) return; k = n++; memset((void*)&list[k], 0, sizeof list[k]); list[k].t_first = now; }
  Seen<T>& r = list[k]; r.d = d; r.now = true; r.t = now;
  if (r.nh == 15) { memmove(r.hist, r.hist + 1, 14); r.nh = 14; }
  r.hist[r.nh++] = d.rssi;
}
template <class T> static void settle(Seen<T>* list, int& n, uint32_t now) { // drop what has gone, strongest first
  int o = 0; for (int i = 0; i < n; i++) if (list[i].now || now - list[i].t < 20000) { if (o != i) list[o] = list[i]; o++; }
  n = o;
  for (int i = 1; i < n; i++) for (int j = i; j > 0 && list[j].d.rssi > list[j - 1].d.rssi + 3; j--) { Seen<T> t = list[j]; list[j] = list[j - 1]; list[j - 1] = t; } // +3: small wobbles do not reorder
}

Friend* Vm::find_friend(uint16_t id) { for (int i = 0; i < n_fr; i++) if (fr[i].id == id) return &fr[i]; return nullptr; }
static Friend* need_friend(Vm& v, uint16_t id) {
  if (Friend* f = v.find_friend(id)) return f;
  int k = v.n_fr; if (k == Vm::MAX_FRIENDS) { k = 0; for (int i = 1; i < v.n_fr; i++) if (!v.fr[i].sos && (v.fr[k].sos || v.fr[i].t_heard < v.fr[k].t_heard)) k = i; } else v.n_fr++;
  memset(&v.fr[k], 0, sizeof v.fr[k]); v.fr[k].id = id; return &v.fr[k];
}
static void add_msg(Vm& v, const MeshText& t) {
  if (v.n_msg == Vm::MAX_MSG) { for (int i = 1; i < v.n_msg; i++) v.msg[i - 1] = v.msg[i]; v.n_msg--; }
  Msg& m = v.msg[v.n_msg++]; memset(&m, 0, sizeof m); m.src = t.src; m.dst = t.dst; m.id = t.id; m.mine = t.mine; m.unread = !t.mine; m.kind = t.kind; m.t = t.t_ms; snprintf(m.text, sizeof m.text, "%s", t.text);
}

void Vm::apply(const Event& e) {
  const Event::U& u = e.u;
  switch (e.type) {
    case EV_SETTINGS: s = u.settings; have_settings = true; break;
    case EV_POWER: power = u.power; have_power = true; break;
    case EV_ENV: env = u.env; have_env = u.env.ok; break;
    case EV_GNSS:
      fix = u.gnss; t_gnss = e.t_ms ? e.t_ms : 1;
      if (fix.valid) {
        t_fix = e.t_ms; have_pos = true; lat = fix.lat; lon = fix.lon;
        if (fix.speed_mps >= 0.6f) { heading = fix.heading_deg; t_heading = e.t_ms; have_heading = true; }
      }
      if (fix.time_valid && fix.year >= 2026) { utc0 = clk::to_unix(fix.year, fix.month, fix.day, fix.hour, fix.minute, fix.second) - e.t_ms / 1000; time_from = 1; }
      break;
    case EV_TIME: if (u.time.utc) { utc0 = u.time.utc - e.t_ms / 1000; time_from = 2; } s.tz_min = u.time.tz_min; break;
    case EV_RF: rf = u.rf; have_rf = true; t_rf = e.t_ms; break;
    case EV_SLED: sled = u.sled.linked; if (!sled) have_rf = false; break;
    case EV_LORA: lora = u.lora; break;
    case EV_SOS: sos = u.sos.active; t_sos = e.t_ms; n_heard = 0; muted = false; memset(heard, 0, sizeof heard); memset(coming, 0, sizeof coming); break;
    case EV_WIFI_BEGIN: for (int i = 0; i < n_net; i++) net_[i].now = false; break;
    case EV_WIFI_AP: put(net_, n_net, MAX_NET, u.ap, u.ap.bssid, offsetof(WifiAp, bssid), e.t_ms); break;
    case EV_WIFI_END: settle(net_, n_net, e.t_ms); wifi_looks++; break;
    case EV_BLE_BEGIN: for (int i = 0; i < n_ble; i++) ble_[i].now = false; break;
    case EV_BLE_DEV: put(ble_, n_ble, MAX_BLE, u.ble, u.ble.addr, offsetof(BleDev, addr), e.t_ms); break;
    case EV_BLE_END: settle(ble_, n_ble, e.t_ms); ble_looks++; break;
    case EV_WP_BEGIN: n_wp = 0; break;
    case EV_WP_ITEM: if (n_wp < MAX_PLACES) wp[n_wp++] = u.wp; break;
    case EV_WP_END: wp_loaded = true; break;
    case EV_SAVED: saved_index = u.saved.index; saved_result = u.saved.result; t_saved = e.t_ms ? e.t_ms : 1; break;
    case EV_STORAGE: card = u.storage.mounted; storage_known = true; break;
    case EV_NET: wifi = u.net; break;
    case EV_WEATHER:
      if (u.wx.online) { wx = u.wx; have_wx = true; t_wx = e.t_ms; } else { baro = u.wx; have_baro = true; }
      break;
    case EV_OTA: ota = u.ota; t_ota = e.t_ms; break;
    case EV_TILT: pitch = u.tilt.pitch; roll = u.tilt.roll; have_tilt = true; t_tilt = e.t_ms; break;
    case EV_LOG: logged[0] = u.log.sweep; logged[1] = u.log.route; logged[2] = u.log.msgs; card_stuck = u.log.stuck; break;
    case EV_NETS: n_nets = u.nets.n > 4 ? 4 : u.nets.n; memcpy(nets, u.nets.name, sizeof nets); break;
    case EV_FAULTS: faults = u.faults; break;
    case EV_LAST: if (!have_pos) { have_pos = true; lat = u.last.lat_e7 * 1e-7; lon = u.last.lon_e7 * 1e-7; } break;
    case EV_NAME: { Friend* f = need_friend(*this, u.name.id); snprintf(f->name, sizeof f->name, "%s", u.name.name); break; }
    case EV_FIND:
      if (u.find.seen) { target.rssi = u.find.rssi; target.t_seen = e.t_ms; target.any = true; }
      if (target.n == FIND_N) { memmove(target.hist, target.hist + 1, FIND_N - 1); target.n--; }
      target.hist[target.n++] = u.find.seen ? u.find.rssi : -95; break;
    case EV_SENT:
      if (u.sent.kind == mesh::SOS) {
        if (u.sent.state != SENT_OK) break;
        int k = -1; for (int i = 0; i < n_heard; i++) if (heard[i] == u.sent.by) k = i;
        if (k < 0 && n_heard < 6) { k = n_heard++; heard[k] = u.sent.by; }
        if (k >= 0 && u.sent.person) coming[k] = true;
        break;
      }
      for (int i = n_msg - 1; i >= 0; i--) if (msg[i].mine && msg[i].id == u.sent.id && msg[i].kind == u.sent.kind) { if (msg[i].state != SENT_OK) { msg[i].state = u.sent.state; msg[i].by = u.sent.by; } msg[i].tries = u.sent.tries; break; }
      if (sent.id == u.sent.id && sent.kind == u.sent.kind && sent.state != SENT_OK) { sent.state = u.sent.state; sent.by = u.sent.by; sent.tries = u.sent.tries; }
      if (u.sent.state == SENT_OK) { Friend* f = need_friend(*this, u.sent.by); f->t_heard = e.t_ms; }
      break;
    case EV_MSG: {
      const MeshText& m = u.msg;
      if (m.mine) { add_msg(*this, m); sent.id = m.id; sent.to = m.dst; sent.kind = m.kind; sent.state = SENT_SENDING; sent.tries = 1; sent.by = 0; sent.t = e.t_ms; snprintf(sent.text, sizeof sent.text, "%s", m.text); break; }
      Friend* f = need_friend(*this, m.src); f->t_heard = e.t_ms; f->hops = m.hops;
      if (m.kind == mesh::HELLO || m.kind == mesh::POSITION || m.kind == mesh::SOS || m.kind == mesh::SOS_CLEAR) f->batt = m.batt;
      if (m.has_pos) { f->has_pos = true; f->live = m.live; f->lat = m.lat; f->lon = m.lon; f->pos_age_known = m.age_min != mesh::AGE_UNKNOWN; f->t_pos = e.t_ms - (f->pos_age_known ? (uint32_t)m.age_min * 60000u : 0);
        if (go.on && go.person && go.id == m.src) { go.lat = m.lat; go.lon = m.lon; } }
      if (m.kind == mesh::SOS) { if (!f->sos) f->sos_put_aside = false; f->sos = true; }
      if (m.kind == mesh::SOS_CLEAR) f->sos = false;
      if (m.kind == mesh::TEXT) add_msg(*this, m);
      break; }
    default: break;
  }
}

// ---------------------------------------------------------------- places
float Vm::dist_to(double la, double lo) const { return (float)geo::distance_m(lat, lon, la, lo); }
float Vm::bearing_to(double la, double lo) const { return (float)geo::bearing_deg(lat, lon, la, lo); }
int Vm::nearest() const { if (!have_pos) return n_wp ? 0 : -1; int b = -1; float d = 0; for (int i = 0; i < n_wp; i++) { float q = dist_to(wp[i].lat, wp[i].lon); if (b < 0 || q < d) { b = i; d = q; } } return b; }
void Vm::go_place(int i) { if (i < 0 || i >= n_wp) return; go.on = true; go.person = false; go.id = 0; memcpy(go.name, wp[i].name, sizeof go.name); go.lat = wp[i].lat; go.lon = wp[i].lon; go.t0 = now; }
void Vm::go_friend(uint16_t id) { const Friend* f = find_friend(id); if (!f || !f->has_pos) return; go.on = true; go.person = true; go.id = id; snprintf(go.name, sizeof go.name, "%s", who(id)); go.lat = f->lat; go.lon = f->lon; go.t0 = now; }

// ---------------------------------------------------------------- friends
const char* Vm::who(uint16_t id) const {
  static char b[4][8]; static int k = 0; if (id == mesh::BROADCAST || !id) return "everyone";
  const Friend* f = find_friend(id); if (f && f->name[0]) return f->name;
  char* s = b[k = (k + 1) & 3]; snprintf(s, 8, "%04X", id); return s;
}
int Vm::unread() const { int n = 0; for (int i = 0; i < n_msg; i++) n += msg[i].unread; return n; }
const Msg* Vm::newest_unread() const { for (int i = n_msg - 1; i >= 0; i--) if (msg[i].unread) return &msg[i]; return nullptr; }
void Vm::mark_read() { for (int i = 0; i < n_msg; i++) msg[i].unread = false; }
const Friend* Vm::friend_sos(bool put_aside) const { for (int i = 0; i < n_fr; i++) if (fr[i].sos && fr[i].sos_put_aside == put_aside) return &fr[i]; return nullptr; }
void Vm::order_friends(int* x) const { for (int i = 0; i < n_fr; i++) x[i] = i; for (int i = 1; i < n_fr; i++) for (int j = i; j > 0 && fr[x[j]].t_heard > fr[x[j - 1]].t_heard; j--) { int t = x[j]; x[j] = x[j - 1]; x[j - 1] = t; } }

// ---------------------------------------------------------------- radio
void Vm::channel_load(uint8_t out[13]) const { // 0..100: how much of each channel the networks here cover
  float l[13] = {0}, top = 1;
  for (int i = 0; i < n_net; i++) { int c = net_[i].d.channel; if (c < 1 || c > 13) continue; float p = (float)(net_[i].d.rssi + 100); if (p < 2) p = 2;
    for (int k = 1; k <= 13; k++) { int d = abs(k - c); if (d < 5) l[k - 1] += p * (1 - (float)d / 5); } }
  for (float q : l) if (q > top) top = q;
  for (int i = 0; i < 13; i++) out[i] = (uint8_t)lroundf(l[i] * 100 / (top < 40 ? 40 : top));
}
int Vm::best_channel() const { uint8_t l[13]; channel_load(l); int b = 1; for (int c : {6, 11}) if (l[c - 1] < l[b - 1]) b = c; return b; } // only 1, 6 and 11 do not overlap each other
int Vm::fresh_ble() const { int n = 0; for (int i = 0; i < n_ble; i++) n += ble_[i].d.fresh; return n; }
const Seen<BleDev>* Vm::newest_fresh() const { const Seen<BleDev>* b = nullptr; for (int i = 0; i < n_ble; i++) if (ble_[i].d.fresh && (!b || ble_[i].t_first > b->t_first)) b = &ble_[i]; return b; }
const Seen<WifiAp>* Vm::net_by(const uint8_t* a) const { for (int i = 0; i < n_net; i++) if (!memcmp(net_[i].d.bssid, a, 6)) return &net_[i]; return nullptr; }
const Seen<BleDev>* Vm::ble_by(const uint8_t* a) const { for (int i = 0; i < n_ble; i++) if (!memcmp(ble_[i].d.addr, a, 6)) return &ble_[i]; return nullptr; }
void Vm::aim_find(uint8_t kind, const uint8_t* a, uint8_t ch, const char* name) { memset(&target, 0, sizeof target); target.kind = kind; memcpy(target.addr, a, 6); target.addr[6] = ch; snprintf(target.name, sizeof target.name, "%s", name); target.t_seen = now; }
int Vm::warmth() const {
  if (target.n < 6) return 0;
  float a = 0, b = 0; for (int i = 0; i < 3; i++) { a += target.hist[target.n - 1 - i]; b += target.hist[target.n - 4 - i]; }
  a = (a - b) / 3; return a > 2 ? 1 : a < -2 ? -1 : 0;
}

// ---------------------------------------------------------------- words
bool Vm::dark() const {
  if (!have_time()) return false;
  if (!have_pos) { int h = hour(); return h >= 20 || h < 7; }
  double utc = (double)utc0 + now / 1000, day = utc / 86400, r = 0.0174532925, dec = -23.44 * cos(6.2831853 * (fmod(day, 365.2425) + 10) / 365.2425) * r, turn = (fmod(utc, 86400) / 240 + lon - 180) * r;
  return sin(lat * r) * sin(dec) + cos(lat * r) * cos(dec) * cos(turn) < -0.05; // about 3 degrees below the horizon
}
int Vm::hour() const { return have_time() ? clk::from_unix(local(now)).hour : 12; }
const char* fmt_clock(const Vm& v, uint32_t t, char* b, size_t n) { if (!v.have_time()) { snprintf(b, n, "--:--"); return b; } clk::Civil c = clk::from_unix(v.local(t)); snprintf(b, n, "%02u:%02u", c.hour, c.minute); return b; }
const char* fmt_date(const Vm& v, char* b, size_t n) { if (!v.have_time()) { snprintf(b, n, "Waiting for time"); return b; } clk::Civil c = clk::from_unix(v.local(v.now)); snprintf(b, n, "%s %u %s", clk::weekday_short(c.weekday), c.day, clk::month_short(c.month)); return b; }
void split_dist(const Vm& v, float m, char* o, size_t n, const char*& unit) {
  if (m > 9.9e6f) m = 9.9e6f;
  float big = v.s.metric ? m / 1000 : m / 1609.344f, small = v.s.metric ? m : m * 3.28084f;
  if (small < 999.5f) { snprintf(o, n, "%d", (int)lroundf(small)); unit = v.s.metric ? "metres" : "feet"; }
  else { snprintf(o, n, big < 9.95f ? "%.1f" : "%.0f", (double)big); unit = v.s.metric ? "km" : "miles"; }
}
const char* fmt_dist(const Vm& v, float m, char* b, size_t n) { char k[12]; const char* u; split_dist(v, m, k, sizeof k, u); snprintf(b, n, "%s %s", k, u[0] == 'm' && u[1] == 'e' ? "m" : u[0] == 'f' ? "ft" : u[0] == 'm' ? "mi" : "km"); return b; }
const char* fmt_ago(uint32_t now, uint32_t t, char* b, size_t n) { uint32_t m = (now - t) / 60000; if (m < 1) snprintf(b, n, "now"); else if (m < 60) snprintf(b, n, "%lu min ago", (unsigned long)m); else if (m < 2880) snprintf(b, n, "%lu h ago", (unsigned long)(m / 60)); else snprintf(b, n, "%lu days ago", (unsigned long)(m / 1440)); return b; }
const char* fmt_deg(const Vm& v, float c, char* b, size_t n) { int t = (int)lroundf(v.s.metric ? c : c * 1.8f + 32); snprintf(b, n, "%d\u00b0", t); return b; }
const char* fmt_left(int m, char* b, size_t n) { if (m < 0) snprintf(b, n, "%s", ""); else if (m < 60) snprintf(b, n, "%d min left", m); else if (m < 600 && m % 60 >= 15 && m < 180) snprintf(b, n, "%d h %d left", m / 60, m % 60); else snprintf(b, n, "%d h left", (m + 30) / 60); return b; }
const char* wind_word(float d) { static const char* w[] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"}; return w[(int)floorf((d + 22.5f) / 45.0f) & 7]; }
const char* strength(int r) { return r >= -55 ? "Strong" : r >= -67 ? "Good" : r >= -76 ? "Fair" : "Weak"; }
const char* freq_of(int c, char* b, size_t n) { snprintf(b, n, "%d, %.0f MHz", c + 1, (double)lora::CHANNELS[c % lora::N_CHANNELS]); return b; }
const char* first_upper(char* b) { if (*b >= 'a' && *b <= 'z') *b = (char)(*b - 32); return b; }
static int wet(uint8_t c) { return c == wx::RAIN ? 1 : c == wx::SNOW ? 2 : c == wx::STORM ? 3 : 0; }
const char* sky_next(const Vm& v, char* b, size_t n) {
  static const char* w[] = {"", "Rain", "Snow", "Storm"}; int k = wet(v.wx.cond), h0 = v.have_time() ? clk::from_unix(v.local(v.t_wx)).hour : 0, past = (int)((v.now - v.t_wx) / 3600000);
  for (int i = past < 0 ? 0 : past; i < 6; i++) { int q = wet(v.wx.hourly_cond[i]), at = (h0 + i) % 24;
    if (k && !q) { snprintf(b, n, "%s until %d:00", w[k], at); return b; }
    if (!k && q) { snprintf(b, n, "%s from %d:00", w[q], at); return b; } }
  if (k) snprintf(b, n, "%s, no end in sight", w[k]); else snprintf(b, n, "%s, dry for hours", wx::cond_name((wx::Cond)v.wx.cond));
  return b;
}
}}
