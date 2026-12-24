// Every screen, from the model. Pure: same model in, same screen out.
#include "screens.h"
#include "board.h"
#include "geo.h"
#include "weather.h"
#include "correlate.h"
#include "face.h"
#include "clock.h"
#include <math.h>
#include <stdlib.h>
#include <initializer_list>
namespace ss { namespace os {
using namespace gfx;

const ToolInfo TOOLS[T_COUNT] = {{"Air", IC_AIR, P_AIR}, {"Bluetooth", IC_BT, P_BT}, {"Sweep", IC_SWEEP, P_SWEEP}, {"Go", IC_GO, P_PLACES}, {"Mesh", IC_MESH, P_MESH}, {"Sky", IC_SKY, P_SKY},
  {"Ask", IC_ASK, P_ASK}, {"Level", IC_LEVEL, P_LEVEL}, {"Torch", IC_TORCH, P_TORCH}, {"Share", IC_SHARE, P_SHARE}, {"Updates", IC_UPDATE, P_UPDATE}, {"Setup", IC_SETUP, P_SETUP}};
const char* const REPLIES[] = {"OK", "On my way", "Wait 10 min", "I need help", "Yes", "No", "Where are you?", "Going back", "All good here"}; const int N_REPLIES = 9;
const char* const NAMES[] = {"Truck", "Camp", "Home", "Water", "Meet here", "Lookout", "Tag"}; const int N_NAMES = 7;
const uint8_t USE_FLAGS[USE_COUNT][3] = {{FL_FRIENDS, FL_SKY, FL_PLACES}, {FL_WIFI, FL_BT, FL_LOG}, {FL_PLACES, FL_SKY, FL_FRIENDS}, {FL_SIGNALS, FL_BT, FL_WIFI}};

int tool_of(uint8_t p) {
  switch (p) {
    case P_AIR: case P_NET: case P_CHAN: return T_AIR; case P_BT: case P_BLE: return T_BT; case P_FIND: case P_SWEEP: return T_SWEEP;
    case P_WHERE: case P_NAME: case P_PLACES: case P_PLACE: case P_NOSAVE: case P_GO: case P_THERE: return T_GO;
    case P_MESH: case P_PEOPLE: case P_PERSON: case P_REPLY: case P_SENT: case P_ASKED: case P_ALERT: return T_MESH;
    case P_SKY: return T_SKY; case P_ASK: return T_ASK; case P_LEVEL: return T_LEVEL; case P_TORCH: return T_TORCH; case P_SHARE: return T_SHARE; case P_UPDATE: return T_UPDATE;
    case P_SETUP: case P_SCREEN: case P_WIFI: case P_RADIO: case P_UNITS: case P_CARD: case P_ABOUT: case P_FACE: case P_WHEN: case P_FLAGS: case P_NETS: return T_SETUP;
    default: return -1;
  }
}
static void say(View& o, uint8_t ic, const char* title, uint8_t shape, const char* big, const char* body, const char* a, uint8_t act, int32_t arg, const char* b = nullptr, uint8_t act2 = A_BACK, int32_t arg2 = 0) {
  o.layout = L_SAY; o.icon = ic; put(o.title, "%s", title); o.tone = PLAIN; put(o.big, "%s", big); put(o.body, "%s", body); o.level = shape; if (a) o.add(a, act, arg); if (b) o.add(b, act2, arg2);
}
static uint8_t arr(uint8_t p) { return p; }
#define OPEN(p, ...) A_OPEN, open_arg(arr(p), ##__VA_ARGS__)

static bool where_text(const Vm& v, const Friend& f, char* b, size_t n, bool ago = true) { // "1.2 km north, 13 min ago"
  if (!f.has_pos) { char t[20]; snprintf(b, n, "No position, %s", fmt_ago(v.now, f.t_heard, t, sizeof t)); return false; }
  char t[24] = "", d[16];
  if (ago) { if (f.pos_age_known) fmt_ago(v.now, f.t_pos, t, sizeof t); else snprintf(t, sizeof t, "some time ago"); }
  if (!v.have_pos) { snprintf(b, n, "Place known, %s", t); return true; }
  snprintf(b, n, "%s %s%s%s", fmt_dist(v, v.dist_to(f.lat, f.lon), d, sizeof d), wind_word(v.bearing_to(f.lat, f.lon)), ago ? ", " : "", t); return true;
}
static const char* net_name(const WifiAp& a) { return a.ssid[0] ? a.ssid : "Hidden"; }
static const char* ble_name(const BleDev& d) { return d.name[0] ? d.name : "Unnamed"; }

// ---------------------------------------------------------------- Home
static void flag(const Ctx& c, View& o, uint8_t f) {
  const Vm& v = c.v; char a[40], b[24];
  switch (f) {
    case FL_FRIENDS: {
      const Msg* m = v.newest_unread(); if (m) { int u = v.unread(); Item& i = o.add(v.who(m->src), OPEN(P_MESH)); if (u > 1) put(i.small, "%d new: %s", u, m->text); else put(i.small, "%s", m->text); i.icon = IC_MESH; i.tone = AMBER; i.shape = SWALLOW; put(i.val, "%d from %s", u, v.who(m->src)); return; }
      if (!v.s.mesh) { Item& i = o.add("Mesh is off", OPEN(P_MESH)); put(i.small, "%s", "Friends cannot reach you"); i.icon = IC_MESH; put(i.val, "%s", "Mesh off"); return; }
      int x[Vm::MAX_FRIENDS]; v.order_friends(x);
      if (!v.n_fr || !v.fr[x[0]].t_heard) { Item& i = o.add("Nobody yet", OPEN(P_MESH)); put(i.small, "%s", "Friends show up here"); i.icon = IC_MESH; put(i.val, "%s", "No friends near"); return; }
      int k = 0; for (int i = 0; i < v.n_fr; i++) if (v.fr[x[i]].name[0] && v.now - v.fr[x[i]].t_heard < 7200000 && v.fr[x[i]].t_heard) { k = i; break; } // someone you know before a stranger
      const Friend& q = v.fr[x[k]]; char w[64]; where_text(v, q, w, sizeof w); Item& i = o.add(v.who(q.id), OPEN(P_PERSON, q.id)); if (!q.has_pos) { char t[20]; put(i.small, "Heard %s", fmt_ago(v.now, q.t_heard, t, sizeof t)); } else put(i.small, "%s", w); i.icon = IC_MESH; put(i.val, "%s", v.who(q.id)); return; }
    case FL_SKY: {
      Item& i = o.add("", OPEN(P_SKY)); i.icon = IC_SKY; i.tone = BLUE;
      if (v.have_wx) { put(i.big, "%s", fmt_deg(v, v.wx.temp_c, b, sizeof b)); put(i.small, "%s", sky_next(v, a, sizeof a)); }
      else if (v.have_baro) { put(i.big, "%s", fmt_deg(v, v.baro.temp_c, b, sizeof b)); if (v.baro.cond == wx::UNKNOWN) { if (!v.wifi.known) { put(i.big, "%s", "Add Wi-Fi"); put(i.small, "%s", "For time and weather"); i.act = A_OPEN; i.arg = open_arg(P_SHARE); i.icon = IC_SETUP; i.tone = PLAIN; } else put(i.small, "%s", "Still learning the weather"); } else put(i.small, "%s, %s", wx::cond_name((wx::Cond)v.baro.cond), v.baro.trend < 0 ? "getting worse" : v.baro.trend > 0 ? "getting better" : "no change"); }
      else { put(i.big, "%s", "Sky"); put(i.small, "%s", "Waiting for the sensor"); }
      put(i.val, "%s", i.big); return; }
    case FL_PLACES: {
      int k = v.nearest(); if (k < 0) { Item& i = o.add("Save a place", A_SAVE); put(i.small, "%s", "So you can get back to it"); i.icon = IC_GO; put(i.val, "%s", "No places"); return; }
      const Waypoint& w = v.wp[k]; Item& i = o.add(w.name, OPEN(P_PLACE, k)); i.icon = IC_GO;
      if (v.have_pos) { float d = v.dist_to(w.lat, w.lon); put(i.big, "%s", fmt_dist(v, d, b, sizeof b)); if (d < 15) { put(i.big, "%s", w.name); put(i.small, "%s", "You are here"); } else { float g = v.bearing_to(w.lat, w.lon); put(i.small, "To %s, %s", w.name, wind_word(g)); i.has_deg = true; i.deg = g; } } else put(i.small, "%s", "Waiting for GPS");
      put(i.val, "%s", i.big); return; }
    case FL_WIFI: {
      Item& i = o.add("Wi-Fi", OPEN(P_CHAN)); i.icon = IC_AIR; if (!v.wifi_looks) put(i.small, "%s", "Looking"); else if (!v.n_net) put(i.small, "%s", "No networks here");
      else { put(i.big, "Channel %d", v.best_channel()); put(i.small, "is free. %d networks here", v.n_net); } put(i.val, "%s", i.big); return; }
    case FL_BT: {
      Item& i = o.add("Bluetooth", OPEN(P_BT)); i.icon = IC_BT; const Seen<BleDev>* q = v.newest_fresh(); if (!v.ble_looks) put(i.small, "%s", "Looking");
      else if (q) { put(i.big, "%d new", v.fresh_ble()); put(i.small, "%s, %d", ble_name(q->d), q->d.rssi); i.shape = SWALLOW; } else { put(i.big, "%d near", v.n_ble); put(i.small, "%s", "Nothing new here"); }
      put(i.val, "%s", i.big); return; }
    case FL_SIGNALS: {
      Item& i = o.add("Sweep", OPEN(P_SWEEP)); i.icon = IC_SWEEP; if (!v.sled) put(i.small, "%s", "Needs the sled"); else if (!v.t_rf) put(i.small, "%s", "Look for hidden signals");
      else { char t[20]; put(i.big, "%d", (int)lroundf(v.rf.dbm)); put(i.small, "%s, %s", v.rf.state == corr::UNEXPLAINED ? "Not explained" : "Nothing odd", fmt_ago(v.now, v.t_rf, t, sizeof t)); if (v.rf.state == corr::UNEXPLAINED) i.tone = RED; } put(i.val, "%s", i.big); return; }
    case FL_TORCH: { Item& i = o.add("Torch", OPEN(P_TORCH)); i.icon = IC_TORCH; put(i.small, "%s", "One press light"); put(i.val, "%s", "Torch"); return; }
    case FL_ASK: { Item& i = o.add("Ask", OPEN(P_ASK)); i.icon = IC_ASK; put(i.small, "%s", "Your questions"); put(i.val, "%s", "Ask"); return; }
    default: {
      Item& i = o.add(v.s.logging ? "Logging" : "Log is off", OPEN(P_CARD)); i.icon = IC_SHARE; if (!v.card) put(i.small, "%s", "No card"); else if (v.s.logging && v.card_stuck) put(i.small, "%s", "The card takes no more"); else if (v.s.logging) { int n = v.logged[0] + v.logged[1] + v.logged[2]; put(i.small, "%d line%s since start", n, n == 1 ? "" : "s"); } else put(i.small, "%s", "Turn it on in Setup"); put(i.val, "%s", i.big); return; }
  }
}
// What needs you comes first, what is running comes last, your own flags fill the rest.
void home_flags(const Ctx& c, View& o) {
  const Vm& v = c.v; uint8_t skip = 255; int own = 3; char b[24];
  const Friend* hurt = v.friend_sos(true);
  if (hurt) { Item& i = o.add("", OPEN(P_PERSON, hurt->id)); put(i.big, "%s", v.who(hurt->id)); char w[16]; if (hurt->has_pos && v.have_pos) put(i.small, "Needs help, %s", fmt_dist(v, v.dist_to(hurt->lat, hurt->lon), w, sizeof w)); else put(i.small, "%s", "Needs help"); i.icon = IC_SOS; i.tone = RED; i.shape = SWALLOW; put(i.val, "%s: help", i.big); own--; if (!v.unread()) skip = FL_FRIENDS; }
  else if (v.have_power && v.power.gauge_ok && v.power.pct <= 20 && !v.power.usb) { Item& i = o.add("", OPEN(v.power.pct <= 5 ? P_DYING : P_LOW)); put(i.big, "%d%% left", (int)lroundf(v.power.pct)); put(i.small, "%s", v.s.saver ? "Saving power" : "Save power or plug in"); i.icon = IC_POWER; i.tone = AMBER; i.shape = SWALLOW; put(i.val, "%s", i.big); own--; }
  else if (v.unread()) { flag(c, o, FL_FRIENDS); skip = FL_FRIENDS; own--; }
  bool dl = v.ota.state == OTA_DOWNLOADING || v.ota.state == OTA_VERIFYING, run = v.go.on || dl || v.ota.state == OTA_READY; if (run) own--;
  if (v.go.on && !v.go.person) for (int k = 0; k < 3; k++) if (v.s.flags[k] == FL_PLACES && skip == 255) skip = FL_PLACES;
  for (int k = 0, used = 0; k < 3 && used < own; k++) if (v.s.flags[k] != skip) { flag(c, o, v.s.flags[k]); used++; }
  if (v.go.on) { Item& i = o.add(v.have_pos ? fmt_dist(v, v.go_dist(), b, sizeof b) : v.go.name, OPEN(P_GO)); put(i.small, "%s %s", v.gps() ? "Walking to" : "GPS lost. To", v.go.name); i.icon = IC_GO; i.tone = BLUE; put(i.val, "%s", i.big); }
  else if (run) { Item& i = o.add("", OPEN(P_UPDATE)); if (dl) { put(i.big, "%d%%", v.ota.progress); put(i.small, "Downloading %s", v.ota.version); } else { put(i.big, "%s", "Update ready"); put(i.small, "%s", "Restart when you like"); } i.icon = IC_UPDATE; i.tone = BLUE; put(i.val, "%s", i.big); }
  while (o.n < 3) { uint8_t f = 0; for (uint8_t t : {FL_PLACES, FL_SKY, FL_FRIENDS, FL_WIFI}) { bool have = t == skip; for (int k = 0; k < 3; k++) have |= v.s.flags[k] == t; if (!have) { f = t; break; } } flag(c, o, f); if (f == 0) break; }
  if (o.n >= 3) o.it[2].shape = PENNANT;
}
static void home(const Ctx& c, View& o) {
  const Vm& v = c.v; o.layout = L_HOME; o.back = 0; fmt_clock(v, v.now, o.num, sizeof o.num); fmt_date(v, o.small, sizeof o.small);
  if (v.have_power && v.power.gauge_ok) put(o.right, "%s%d%%", v.power.usb ? "+" : "", (int)lroundf(v.power.pct)); else put(o.right, "%s", "--");
  int k = 0; if (v.s.logging && v.card) put(o.extra[k++], "%s", "Log"); if (v.wifi.ap) put(o.extra[k++], "%s", "Share"); if (!v.s.mesh && k < 2) put(o.extra[k++], "%s", "Mesh off");
  home_flags(c, o);
}

// ---------------------------------------------------------------- Air
static void air(const Ctx& c, View& o) {
  const Vm& v = c.v; o.right_page = P_CHAN; o.left = P_BT;
  if (!v.wifi_looks) { say(o, IC_AIR, "Air", SQUARE, "Looking", "Takes a few seconds.", "Bluetooth instead", A_SWAP, P_BT, "Back"); o.blink = true; return; }
  if (!v.n_net) { say(o, IC_AIR, "Air", SQUARE, "No Wi-Fi here", "Nothing answers within range. It keeps looking.", "Bluetooth instead", A_SWAP, P_BT, "Back"); return; }
  o.layout = L_AIR; char r[24]; snprintf(r, sizeof r, "%d network%s", v.n_net, v.n_net == 1 ? "" : "s"); o.head(IC_AIR, "Air", r);
  for (int i = 0; i < v.n_net; i++) { const WifiAp& a = v.net_[i].d; Item& t = o.add(net_name(a), OPEN(P_NET, i)); uint32_t k; memcpy(&k, a.bssid + 2, 4); t.key = k | 1; put(t.val, "%d", a.rssi); put(t.small, "Channel %d", a.channel); t.level = (a.rssi + 95) / 60.0f; if (!v.net_[i].now) t.tone = DIMMED; }
  o.foot("Channels", A_SWAP, P_CHAN); o.foot("Bluetooth", A_SWAP, P_BT);
}
static const char* auth_name(uint8_t a) { static const char* n[] = {"Open, no password", "Old and unsafe", "Old password type", "Password", "Password, strong", "Work login"}; return n[a > 5 ? 3 : a]; }
static void rows4(View& o, const char* a, const char* b, const char* c, const char* d) { put(o.extra[0], "%s", a); put(o.extra[1], "%s", b); put(o.extra[2], "%s", c); put(o.extra[3], "%s", d); }
static void net_page(const Ctx& c, View& o) {
  const Vm& v = c.v; const Seen<WifiAp>* q = v.net_by(v.target.addr);
  if (!q) { say(o, IC_AIR, v.target.name[0] ? v.target.name : "Network", SQUARE, "Gone", "It has not answered for a while. Move closer or go back to the list.", "Find it", A_FIND_NET, 0, "Back"); return; }
  const WifiAp& a = q->d; o.layout = L_ONE; o.head(IC_AIR, net_name(a)); put(o.num, "%d", a.rssi); put(o.big, "%s", strength(a.rssi)); int lo = 0, hi = -100; for (int i = 0; i < q->nh; i++) { if (q->hist[i] < lo) lo = q->hist[i]; if (q->hist[i] > hi) hi = q->hist[i]; }
  put(o.small, "%s", q->nh < 3 ? "Just found" : hi - lo > 14 ? "Jumps around" : "Steady"); o.ns = q->nh; memcpy(o.series, q->hist, q->nh);
  char ch[24]; snprintf(ch, sizeof ch, "%d, 2.4 GHz", a.channel); rows4(o, "Channel", ch, "Security", auth_name(a.auth)); o.foot("Find it", A_FIND_NET); o.foot("Channels", OPEN(P_CHAN));
}
static void chan(const Ctx& c, View& o) {
  const Vm& v = c.v; o.left = P_AIR; o.right_page = P_BT; o.layout = L_CHAN; o.head(IC_AIR, "Channels"); v.channel_load(o.bars); int b = v.best_channel(); o.pick = (uint8_t)b;
  if (!v.wifi_looks) { put(o.big, "%s", "Looking"); put(o.small, "%s", "Takes a few seconds"); o.pick = 0; return; }
  if (!v.n_net) { put(o.big, "%s", "All clear"); put(o.small, "%s", "No networks here, use any"); o.pick = 0; return; }
  put(o.big, "Use channel %d", b); int x = 0, w[2]; for (int k : {1, 6, 11}) if (k != b) w[x++] = k; int p = o.bars[b - 1], m0 = o.bars[w[0] - 1], m1 = o.bars[w[1] - 1];
  bool b0 = m0 > p + 10, b1 = m1 > p + 10; if (b0 && b1) put(o.small, "%d and %d are busier here", w[0], w[1]); else if (b0 || b1) put(o.small, "%d is busier here", b0 ? w[0] : w[1]); else put(o.small, "%s", "All three are about the same");
}
static void bt(const Ctx& c, View& o) {
  const Vm& v = c.v; o.left = P_CHAN; o.right_page = P_AIR;
  if (!v.ble_looks) { say(o, IC_BT, "Bluetooth", SQUARE, "Looking", "Takes a few seconds.", "Wi-Fi instead", A_SWAP, P_AIR, "Back"); o.blink = true; return; }
  if (!v.n_ble) { say(o, IC_BT, "Bluetooth", SQUARE, "Nothing near", "No Bluetooth device answers. It keeps looking.", "Wi-Fi instead", A_SWAP, P_AIR, "Back"); return; }
  char r[16]; snprintf(r, sizeof r, "%d nearby", v.n_ble); o.layout = L_BARS; o.head(IC_BT, "Bluetooth", r);
  for (int k = 0; k < 2; k++) for (int i = 0; i < v.n_ble; i++) { const BleDev& d = v.ble_[i].d; if (d.fresh != (k == 0)) continue; // new ones first
    Item& t = o.add(ble_name(d), OPEN(P_BLE, i)); uint32_t h; memcpy(&h, d.addr + 1, 4); t.key = h | 1; put(t.small, "%d dBm%s", d.rssi, d.fresh ? ", new here" : ""); t.level = (d.rssi + 100) / 55.0f; if (d.fresh) t.shape = SWALLOW; if (!v.ble_[i].now) t.tone = DIMMED; }
}
static void ble_page(const Ctx& c, View& o) {
  const Vm& v = c.v; const Seen<BleDev>* q = v.ble_by(v.target.addr);
  if (!q) { say(o, IC_BT, v.target.name[0] ? v.target.name : "Device", SQUARE, "Gone", "It has not answered for a while. Phones also change their address every few minutes.", "Find it", A_FIND_BLE, 0, "Back"); return; }
  const BleDev& d = q->d; o.layout = L_ONE; o.head(IC_BT, ble_name(d)); put(o.num, "%d", d.rssi); put(o.big, "%s", d.fresh ? "New here" : strength(d.rssi + 5)); char t[24]; put(o.small, "Since %s", fmt_clock(v, q->t_first, t, sizeof t)); o.ns = q->nh; memcpy(o.series, q->hist, q->nh);
  char a[24]; snprintf(a, sizeof a, "%02X:%02X:%02X:%02X:%02X:%02X", d.addr[0], d.addr[1], d.addr[2], d.addr[3], d.addr[4], d.addr[5]); rows4(o, "Address", a, "Met before", !d.stable ? "Cannot tell" : d.fresh ? "Never" : "Yes"); o.foot("Find it", A_FIND_BLE); o.foot("Back", A_BACK);
}
static void find(const Ctx& c, View& o) {
  const Vm& v = c.v; o.layout = L_FIND; o.head(IC_NONE, v.target.name[0] ? v.target.name : "Unnamed"); uint32_t gone = v.now - v.target.t_seen; o.ns = (uint8_t)v.target.n; memcpy(o.series, v.target.hist, (size_t)v.target.n);
  o.ok = v.target.any && gone < 8000;
  if (o.ok) { int w = v.warmth(); put(o.num, "%d", v.target.rssi); put(o.big, "%s", v.target.rssi > -42 ? "Right here" : w > 0 ? "Warmer" : w < 0 ? "Colder" : "Steady"); put(o.small, "%s", "Walk slowly. Higher is closer."); }
  else if (!v.target.any && gone < 8000) { put(o.num, "%s", "--"); put(o.big, "%s", "Listening"); put(o.small, "%s", "Stand still for a moment."); }
  else { put(o.num, "%s", "--"); put(o.big, "%s", "Lost it"); put(o.small, "%s", v.target.any ? "Go back to where it was stronger." : "It does not answer. Move around."); }
  o.foot("Mark here", A_SAVE); o.foot("Stop", A_BACK);
}
static void sweep(const Ctx& c, View& o) {
  const Vm& v = c.v; if (!v.sled) { say(o, IC_SWEEP, "Sweep", SWALLOW, "Sweep needs the sled", "Snap the UNO Q sled on the back. Wi-Fi and Bluetooth work without it.", "Look at Wi-Fi", A_SWAP, P_AIR, "Back"); return; }
  o.layout = L_SWEEP; o.head(IC_SWEEP, "Sweep"); bool live = v.have_rf && v.now - v.t_rf < 3000 && v.t_rf >= c.opened;
  if (!live) { put(o.num, "%s", "--"); put(o.big, "%s", "Waking up"); put(o.body, "%s", "The sled starts in a few seconds"); o.tone = DIMMED; o.foot("Back to tools", A_BACK); return; }
  if (!v.wifi_looks || !v.ble_looks) { put(o.num, "%d", (int)lroundf(v.rf.dbm)); put(o.big, "%s", "Comparing"); put(o.body, "%s", "Listening to Wi-Fi and Bluetooth first"); o.tone = DIMMED; o.foot("Back to tools", A_BACK); return; }
  const RfReading& r = v.rf; o.ok = true; put(o.num, "%d", (int)lroundf(r.dbm)); put(o.small, "%d", (int)lroundf(r.expected_dbm)); o.level = (40 + (r.dbm - r.expected_dbm) * 6) / 150.0f; // 40 px = the line marked Expected
  if (r.state == corr::UNEXPLAINED) { o.tone = RED; put(o.big, "%s", "Not Wi-Fi"); put(o.body, "%d dB more than expected here", (int)lroundf(r.excess_db)); o.foot("Look at Bluetooth", OPEN(P_BT)); }
  else if (r.state == corr::EXPLAINED) { o.tone = BLUE; put(o.big, "%s", "Explained"); put(o.body, "%s", "It fits the Wi-Fi and Bluetooth here"); o.foot("Back to tools", A_BACK); }
  else { o.tone = DIMMED; put(o.big, "%s", "Quiet"); put(o.body, "%s", "Nothing here but background"); o.foot("Back to tools", A_BACK); }
}

// ---------------------------------------------------------------- Go
static void sats(const Vm& v, char* b, size_t n) { if (v.t_gnss && v.now - v.t_gnss < 6000) snprintf(b, n, "%d satellites", v.fix.sats); else b[0] = 0; }
static void no_gps(const Ctx& c, View& o, const char* title) {
  const Vm& v = c.v; sats(v, o.right, sizeof o.right); char b[160]; bool silent = !v.t_gnss || v.now - v.t_gnss > 6000;
  if (silent) snprintf(b, sizeof b, "The GPS receiver is starting. The first time can take a minute."); else snprintf(b, sizeof b, "%d satellites, needs 4. Go outside or to a window. The first time can take a minute.", v.fix.sats);
  say(o, IC_GO, title, SQUARE, "Looking for GPS", b, "My places", OPEN(P_PLACES), "Back"); if (c.came_from == P_PLACES) { o.n = 0; o.add("Back", A_BACK); } o.blink = true;
}
static void where(const Ctx& c, View& o) {
  const Vm& v = c.v; o.left = P_PLACES; if (!v.gps()) { no_gps(c, o, "Where I am"); return; }
  char r[24]; sats(v, r, sizeof r); o.layout = L_WHERE; o.head(IC_GO, "Where I am", r); put(o.big, "%.4f %c", fabs(v.fix.lat), v.fix.lat < 0 ? 'S' : 'N'); put(o.body, "%.4f %c", fabs(v.fix.lon), v.fix.lon < 0 ? 'W' : 'E');
  float k = v.s.metric ? 1 : 3.28084f; put(o.extra[0], "%.0f %s", (double)(v.fix.alt_m * k), v.s.metric ? "m" : "ft"); put(o.extra[1], "%.0f %s", (double)fmaxf(1, v.fix.hacc_m * k), v.s.metric ? "m" : "ft"); put(o.extra[2], "%.0f %s", (double)(v.fix.speed_mps < 0.4f ? 0 : v.fix.speed_mps * (v.s.metric ? 3.6f : 2.237f)), v.s.metric ? "km/h" : "mph");
  Item& i = o.add("Send to friends", A_SEND_POS, mesh::BROADCAST); put(i.small, "%s", v.s.mesh ? "Everyone in range sees it" : "Mesh is off"); if (!v.s.mesh) { i.act = A_OPEN; i.arg = open_arg(P_MESH); } o.foot("Save here", A_SAVE); o.foot("My places", OPEN(P_PLACES));
}
static void places(const Ctx& c, View& o) {
  const Vm& v = c.v; o.right_page = P_WHERE; char r[24]; sats(v, r, sizeof r);
  if (!v.n_wp) { say(o, IC_GO, "Go", SWALLOW, "No places yet", "Save where you parked or camped, and this takes you back.", "Save here", A_SAVE, 0, "Where I am", OPEN(P_WHERE)); return; }
  o.layout = L_STACK; o.head(IC_GO, "Go", r); int x[Vm::MAX_PLACES]; for (int i = 0; i < v.n_wp; i++) x[i] = i;
  if (v.have_pos) for (int i = 1; i < v.n_wp; i++) for (int j = i; j > 0 && v.dist_to(v.wp[x[j]].lat, v.wp[x[j]].lon) < v.dist_to(v.wp[x[j - 1]].lat, v.wp[x[j - 1]].lon); j--) { int t = x[j]; x[j] = x[j - 1]; x[j - 1] = t; }
  for (int k = 0; k < v.n_wp; k++) { const Waypoint& w = v.wp[x[k]]; Item& i = o.add(w.name, OPEN(P_PLACE, x[k])); i.key = (uint32_t)(x[k] + 1);
    if (v.have_pos) { char d[16]; float g = v.bearing_to(w.lat, w.lon); put(i.big, "%s", fmt_dist(v, v.dist_to(w.lat, w.lon), d, sizeof d)); put(i.small, "%s, %s", w.name, geo::cardinal(g)); i.has_deg = true; i.deg = g; } else { put(i.small, "%s", "Waiting for GPS"); i.icon = IC_GO; } }
  o.foot("Where I am", OPEN(P_WHERE)); o.foot("Save here", A_SAVE);
}
static void place(const Ctx& c, int32_t k, View& o) {
  const Vm& v = c.v; if (k < 0 || k >= v.n_wp) { places(c, o); return; }
  const Waypoint& w = v.wp[k]; o.layout = L_CARD; o.head(IC_GO, w.name); char d[16];
  if (v.have_pos) { float g = v.bearing_to(w.lat, w.lon); put(o.big, "%s", fmt_dist(v, v.dist_to(w.lat, w.lon), d, sizeof d)); char u[16]; snprintf(u, sizeof u, "%s", wind_word(g)); put(o.small, "%s, %.0f\u00b0", first_upper(u), (double)g); o.aimed = true; o.deg = g; } else { put(o.big, "%.4f", w.lat); put(o.small, "%.4f, waiting for GPS", w.lon); }
  o.add("Take me there", A_GO_PLACE, k); o.add("Change the name", OPEN(P_NAME, k)); o.add("Show places on Home", A_FLAG, FL_PLACES); o.add("Delete", OPEN(P_SURE, sure_arg(SURE_DELETE, k)));
}
static void name_page(const Ctx& c, int32_t k, View& o) {
  const Vm& v = c.v; o.layout = L_NAMES; bool fresh = k < 0; if (fresh) k = v.saved_index; char m[16], t[48];
  if (k < 0 || k >= v.n_wp) { o.head(IC_GO, "Saving"); return; }
  o.head(IC_GO, fresh ? "Saved. Call it" : "Call it"); if (fresh && v.gps()) snprintf(t, sizeof t, "Within %s. Now called %s", fmt_dist(v, fmaxf(1, v.fix.hacc_m), m, sizeof m), v.wp[k].name); else snprintf(t, sizeof t, "Now called %s", v.wp[k].name); put(o.small, "%s", t);
  for (int i = 0; i < 2; i++) if (v.s.label[i][0]) { Item& q = o.add(v.s.label[i], A_RENAME, k | ((100 + i) << 8)); (void)q; }
  for (int i = 0; i < N_NAMES; i++) o.add(NAMES[i], A_RENAME, k | (i << 8));
  o.add(v.wp[k].name, A_BACK); put(o.hint, "%s", "Your own names: add them in Share"); if (o.n > 8) { o.it[7] = o.it[o.n - 1]; o.n = 8; }
}
static void go_page(const Ctx& c, View& o) {
  const Vm& v = c.v; if (!v.go.on) { places(c, o); return; }
  o.layout = L_GO; const char* unit = ""; put(o.title, "%s", v.go.name);
  if (v.have_pos) { split_dist(v, v.go_dist(), o.num, sizeof o.num, unit); float g = v.bearing_to(v.go.lat, v.go.lon); put(o.right, "%s %.0f\u00b0", geo::cardinal(g), (double)g); o.aimed = v.gps() && v.moving(); o.deg = o.aimed ? (float)geo::relative_bearing(g, v.heading) : g; } else put(o.num, "%s", "--");
  put(o.extra[0], "%s", unit); o.ok = v.gps(); char t[24];
  if (!o.ok) { put(o.big, "%s", "GPS lost"); if (v.t_fix) put(o.small, "Since %s", fmt_clock(v, v.t_fix, t, sizeof t)); else put(o.small, "%s", "Waiting for it"); put(o.hint, "%s", "Go under open sky"); }
  else if (!o.aimed) { put(o.big, "%s", "Start walking"); put(o.small, "%s", "Then it aims"); put(o.hint, "%s", "North up"); }
  else { put(o.big, "%s", unit); int m = (int)lroundf(v.go_dist() / 1.3f / 60); if (m < 1) put(o.small, "%s", "Nearly there"); else if (m < 90) put(o.small, "%d min on foot", m); else put(o.small, "%d h on foot", (m + 30) / 60); }
  o.add("Stop", A_GO_STOP);
}
static void there(const Ctx& c, View& o) {
  const Vm& v = c.v; o.layout = L_THERE; o.back = 0; char d[16]; put(o.big, "You're at %s", c.there); int m = (int)((c.there_took + 30000) / 60000); put(o.body, "Within %s. Took %d minute%s.", fmt_dist(v, c.there_m, d, sizeof d), m < 1 ? 1 : m, m <= 1 ? "" : "s"); o.add("Done", A_HOME);
  int k = -1; for (int i = 0; i < v.n_wp; i++) if (!strcmp(v.wp[i].name, c.there)) k = i; if (k >= 0) o.add("Delete this place", OPEN(P_SURE, sure_arg(SURE_DELETE, k)));
}

// ---------------------------------------------------------------- Mesh
static void mesh_off(View& o) { say(o, IC_MESH, "Mesh", SWALLOW, "Mesh is off", "Friends cannot reach you and you cannot reach them. SOS turns it back on.", "Turn it on", A_MESH_ON, 0, "Back"); }
static void chat(const Ctx& c, View& o) {
  const Vm& v = c.v; if (!v.s.mesh) { mesh_off(o); return; } o.right_page = P_PEOPLE; int seen = 0; for (int i = 0; i < v.n_fr; i++) seen += v.fr[i].t_heard != 0;
  char b[120];
  if (!v.lora.ok && v.lora.node_id) { say(o, IC_MESH, "Mesh", SWALLOW, "Radio is not answering", "Messages and SOS cannot go out. It tries again every 5 seconds.", "Back", A_BACK, 0); return; }
  if (!v.n_msg) { if (!seen) { snprintf(b, sizeof b, "Friends with a Signal Scout on channel %d show up here by themselves.", v.s.lora_channel + 1); say(o, IC_MESH, "Mesh", SQUARE, "Nobody yet", b, "Say hi", A_SAY, (int32_t)mesh::BROADCAST | (99 << 16), "Radio settings", OPEN(P_RADIO)); return; }
    snprintf(b, sizeof b, "%d friend%s in range of the mesh.", seen, seen == 1 ? "" : "s"); say(o, IC_MESH, "Mesh", SQUARE, "No messages yet", b, "Write one", OPEN(P_REPLY, mesh::BROADCAST), "Who is near", OPEN(P_PEOPLE)); return; }
  o.layout = L_CHAT; const Msg* last = nullptr; for (int i = 0; i < v.n_msg; i++) if (!v.msg[i].mine) last = &v.msg[i]; const Friend* f = last ? v.find_friend(last->src) : nullptr; char w[64] = ""; if (f && f->has_pos) where_text(v, *f, w, sizeof w, false);
  o.head(IC_MESH, last ? v.who(last->src) : "Mesh", w); // newest at the bottom
  for (int i = 0; i < v.n_msg; i++) { const Msg& m = v.msg[i]; Item& t = o.add("", A_NONE); char a[16]; fmt_clock(v, m.t, a, sizeof a); t.on = m.mine; t.key = ((uint32_t)m.src << 16) | m.id;
    put(t.small, "%s", m.kind == mesh::POSITION ? "Sent where I am" : m.text); if (!m.mine) put(t.val, "%s, %s", v.who(m.src), a); else put(t.val, "%s, %s", a, m.state == SENT_OK ? "got it" : m.state == SENT_NO_ANSWER ? "no answer" : "sending"); if (m.mine && m.state == SENT_NO_ANSWER) t.tone = DIMMED; }
  o.foot("Reply", OPEN(P_REPLY, last ? last->src : mesh::BROADCAST)); o.foot("Who is near", A_SWAP, P_PEOPLE);
}
static void people(const Ctx& c, View& o) {
  const Vm& v = c.v; if (!v.s.mesh) { mesh_off(o); return; } o.left = P_MESH; int x[Vm::MAX_FRIENDS]; v.order_friends(x); char r[12]; o.layout = L_STACK;
  for (int k = 0; k < v.n_fr; k++) { const Friend& f = v.fr[x[k]]; if (!f.t_heard) continue; char w[64]; where_text(v, f, w, sizeof w); Item& i = o.add(v.who(f.id), OPEN(P_PERSON, f.id)); put(i.small, "%s", w); i.icon = IC_MESH; i.key = f.id; if (f.sos) { i.shape = SWALLOW; i.tone = RED; } }
  if (!o.n) { say(o, IC_MESH, "Who is near", SQUARE, "Nobody yet", "Everyone on your channel shows up here once heard.", "Say hi", A_SAY, (int32_t)mesh::BROADCAST | (99 << 16), "Back"); return; }
  snprintf(r, sizeof r, "%d", o.n); o.head(IC_MESH, "Who is near", r); o.foot("Messages", A_SWAP, P_MESH); o.foot("Ask where", A_ASK_POS, mesh::BROADCAST);
}
static void person(const Ctx& c, int32_t id, View& o) {
  const Vm& v = c.v; const Friend* f = v.find_friend((uint16_t)id); if (!f) { people(c, o); return; }
  o.layout = L_CARD; o.head(IC_MESH, v.who(f->id)); char d[24], w[24];
  if (f->has_pos && v.have_pos) { float g = v.bearing_to(f->lat, f->lon); put(o.big, "%s", fmt_dist(v, v.dist_to(f->lat, f->lon), d, sizeof d)); snprintf(w, sizeof w, "%s", wind_word(g)); put(o.small, "%s, %s", first_upper(w), f->pos_age_known ? fmt_ago(v.now, f->t_pos, d, sizeof d) : "some time ago"); o.aimed = true; o.deg = g; }
  else { put(o.big, "%s", f->has_pos ? "Place known" : "No position"); put(o.small, "Heard %s", f->t_heard ? fmt_ago(v.now, f->t_heard, d, sizeof d) : "long ago"); }
  if (f->sos) { o.tone = RED; put(o.right, "%s", "Needs help"); }
  o.add("Reply", OPEN(P_REPLY, f->id)); if (f->has_pos) { char t[34]; snprintf(t, sizeof t, "Take me to %s", v.who(f->id)); o.add(t, A_GO_FRIEND, f->id); } char q[34]; snprintf(q, sizeof q, "Ask where %s is", v.who(f->id)); o.add(q, A_ASK_POS, f->id); o.add("Send where I am", A_SEND_POS, f->id);
  put(o.hint, "Battery %d%%, %s", f->batt, f->hops ? "through others" : "direct");
  if (!f->batt) put(o.hint, "%s", f->hops ? "Reached through others" : "Direct"); 
}
static void reply(const Ctx& c, int32_t id, View& o) {
  const Vm& v = c.v; o.layout = L_REPLY; put(o.title, "Tell %s", v.who((uint16_t)id));
  for (int i = 0; i < N_REPLIES; i++) { Item& t = o.add(REPLIES[i], A_SAY, (id & 0xFFFF) | (i << 16)); t.shape = i == 0 ? SQUARE : i == 3 ? SWALLOW : PENNANT; if (i == 3) t.tone = RED; }
  o.add("Send where I am", A_SEND_POS, id & 0xFFFF).shape = PENNANT;
}
static void sent(const Ctx& c, View& o) {
  const Vm& v = c.v; auto& s = v.sent; const char* to = v.who(s.to); char b[120], q[56], t[12]; bool ask = s.kind == mesh::ASK_POS, all = s.to == mesh::BROADCAST; const char* what = s.kind == mesh::POSITION ? "Where you are" : s.text;
  if (s.state == SENT_OK) { snprintf(q, sizeof q, ask ? "%s was asked" : "%s got it", v.who(s.by)); if (ask) snprintf(b, sizeof b, "You will see it here when %s answers.", v.who(s.by)); else snprintf(b, sizeof b, s.kind == mesh::TEXT ? "\u201c%s\u201d, %s" : "%s, %s", what, fmt_clock(v, s.t, t, sizeof t)); say(o, IC_MESH, "Mesh", SQUARE, q, b, "Done", A_BACK, 0, ask ? nullptr : "Send another", OPEN(P_REPLY, s.to)); }
  else if (s.state == SENT_NO_ANSWER) { snprintf(q, sizeof q, all ? "Nobody answered" : "No answer from %s", to); if (!s.tries) snprintf(b, sizeof b, "The radio could not send it."); else snprintf(b, sizeof b, "Sent %d times. %s may be out of range or switched off. Higher ground helps.", s.tries, all ? "Others" : to); say(o, IC_MESH, "Mesh", SWALLOW, q, b, "Try again", A_RETRY, 0, "Leave it"); }
  else { snprintf(q, sizeof q, ask ? "Asking %s" : "Sending to %s", to); snprintf(b, sizeof b, s.tries > 1 ? "Try %d of 3. Waiting for an answer." : "Waiting for an answer.", s.tries); say(o, IC_MESH, "Mesh", SQUARE, q, b, "Leave it running", A_BACK, 0); o.blink = true; }
}
static void asked(const Ctx& c, int32_t id, View& o) { const Vm& v = c.v; char q[56]; snprintf(q, sizeof q, "%s asks where you are", v.who((uint16_t)id)); say(o, IC_MESH, "Mesh", SWALLOW, q, "Only sent if you say so.", "Send where I am", A_SEND_POS, id, "Not now"); }
static void alert(const Ctx& c, View& o) {
  const Vm& v = c.v; const Msg* m = v.n_msg ? &v.msg[v.n_msg - 1] : nullptr; for (int i = v.n_msg - 1; i >= 0; i--) if (!v.msg[i].mine) { m = &v.msg[i]; break; } if (!m) { chat(c, o); return; }
  o.layout = L_ALERT; o.back = 0; o.head(IC_MESH, v.who(m->src)); put(o.body, "%s", m->text); char t[20], w[64]; const Friend* f = v.find_friend(m->src); fmt_ago(v.now, m->t, t, sizeof t); if (f && f->has_pos) { where_text(v, *f, w, sizeof w, false); put(o.small, "%s, %s", t, w); } else put(o.small, "%s", t);
  o.add("Reply", OPEN(P_REPLY, m->src)); o.add("Read it later", A_HOME);
}

// ---------------------------------------------------------------- Ask, Sky, tools
static void ask(const Ctx& c, View& o) {
  const Vm& v = c.v; o.layout = L_STACK; o.head(IC_ASK, "Ask me"); char q[34]; int k = -1; for (int i = 0; i < v.n_wp; i++) if (!strcmp(v.wp[i].name, "Truck")) k = i; if (k < 0) k = v.nearest();
  if (k >= 0) { snprintf(q, sizeof q, "Where is %s?", v.wp[k].name); o.add(q, A_GO_PLACE, k); } else o.add("Where am I?", OPEN(P_WHERE));
  o.add(v.have_wx && v.wx.cond == wx::SNOW ? "When does snow stop?" : v.have_wx && v.wx.cond == wx::RAIN ? "When does rain stop?" : "Will it stay dry?", OPEN(P_SKY));
  o.add(v.sled ? "Any odd signals here?" : "Anything new near me?", OPEN(v.sled ? P_SWEEP : P_BT)); o.add("Who is near me?", OPEN(P_PEOPLE)); o.add("Which Wi-Fi channel?", OPEN(P_CHAN)); static const uint8_t ic[] = {IC_GO, IC_SKY, IC_SWEEP, IC_MESH, IC_AIR}; for (int i = 0; i < o.n; i++) { o.it[i].shape = PENNANT; o.it[i].icon = i == 2 && !v.sled ? (uint8_t)IC_BT : ic[i]; }
}
static void sky(const Ctx& c, View& o) {
  const Vm& v = c.v; char b[40], t[16]; bool fresh = v.have_wx && v.now - v.t_wx < 6 * 3600000u;
  if (fresh) {
    o.layout = L_SKY; o.head(IC_SKY, ""); fmt_deg(v, v.wx.temp_c, o.num, sizeof o.num); put(o.big, "%s", wx::cond_name((wx::Cond)v.wx.cond)); put(o.small, "%s", sky_next(v, b, sizeof b));
    int past = (int)((v.now - v.t_wx) / 3600000), h0 = v.have_time() ? (int)(v.local(v.t_wx) / 3600 % 24) : 12; for (int i = past; i < 6 && o.nh < 5; i++) { o.temps[o.nh] = v.wx.hourly[i]; o.conds[o.nh] = v.wx.hourly_cond[i]; o.hours[o.nh++] = (uint8_t)((h0 + i) % 24); }
    put(o.body, "%s", v.wifi.state == NET_ONLINE ? "" : "Offline. "); size_t n = strlen(o.body); snprintf(o.body + n, sizeof o.body - n, "Wind %.0f %s, %d%% damp", (double)(v.s.metric ? v.wx.wind_kmh : v.wx.wind_kmh * 0.6214f), v.s.metric ? "km/h" : "mph", v.wx.rh);
    static const char* d[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}; int wd = v.have_time() ? clk::from_unix(v.local(v.now)).weekday : 0; for (int i = 1; i < 3 && i < v.wx.n_days; i++) { char hi[12], lo[12]; put(o.extra[i - 1], "%s %s / %s", d[(wd + i) % 7], fmt_deg(v, v.wx.days[i].hi, hi, sizeof hi), fmt_deg(v, v.wx.days[i].lo, lo, sizeof lo)); } return;
  }
  const char* add = v.wifi.known ? "Turn on Wi-Fi" : "Add Wi-Fi"; uint8_t act = A_OPEN; int32_t arg = open_arg(v.wifi.known ? P_WIFI : P_SHARE);
  if (!v.have_baro) { say(o, IC_SKY, "Sky", SQUARE, "No reading", "The pressure sensor is not answering. With Wi-Fi and one GPS fix there is still a forecast.", add, act, arg, "Back"); return; }
  if (v.baro.cond == wx::UNKNOWN) { snprintf(b, sizeof b, "It is %s here.", fmt_deg(v, v.baro.temp_c, t, sizeof t)); char q[150]; snprintf(q, sizeof q, "%s The forecast needs an hour of pressure readings, or Wi-Fi and one GPS fix.", b); say(o, IC_SKY, "Sky", SQUARE, "Still learning", q, add, act, arg, "Back"); return; }
  o.layout = L_SKYOFF; o.head(IC_SKY, "Sky"); fmt_deg(v, v.baro.temp_c, o.num, sizeof o.num); put(o.big, "%s", v.baro.text); put(o.small, "%s", "from the pressure, next 12 h"); put(o.extra[0], "%.0f hPa", (double)v.baro.hpa); o.level = v.baro.trend; put(o.extra[1], v.baro.trend == 0 ? "Steady" : v.baro.trend < 0 ? "Falling %.1f in 3 h" : "Rising %.1f in 3 h", (double)fabsf(v.baro.dp3h));
  put(o.body, "%s", v.wifi.state == NET_ONLINE ? (v.have_pos ? "The forecast is on its way." : "The hourly forecast needs one GPS fix.") : "No internet, so no hourly forecast."); o.foot(add, act, arg); o.foot("Back", A_BACK);
}
static void level(const Ctx& c, View& o) {
  const Vm& v = c.v; if (v.faults & F_IMU) { say(o, IC_LEVEL, "Level", SWALLOW, "Level cannot work", "The motion sensor is not answering. Switching off and on may fix it.", "Back", A_BACK, 0); return; }
  o.layout = L_LEVEL; o.level = v.roll; o.level2 = v.pitch; o.ok = v.have_tilt && fabsf(v.roll) < 0.35f && fabsf(v.pitch) < 0.35f; put(o.num, "%.1fo", (double)fabsf(v.roll)); put(o.extra[1], "%.1fo", (double)fabsf(v.pitch));
  put(o.big, "%s", o.ok ? "Level" : v.roll < 0 ? "left" : "right"); put(o.small, "%s", o.ok ? "" : v.pitch < 0 ? "back" : "forward"); o.add("Zero", A_ZERO);
}
static void torch(const Ctx& c, View& o) { o.layout = L_TORCH; o.back = 0; put(o.big, "%d%%", c.torch); o.ok = c.torch_red; put(o.small, "%s", "Up or down to dim"); o.level = c.torch / 100.0f; o.add(c.torch_red ? "White light" : "Red light", A_TORCH_RED); o.add("Off", A_BACK); }
static void share(const Ctx& c, View& o) {
  const Vm& v = c.v; const NetStatus& n = v.wifi;
  if (!n.ap && n.ap_failed) { say(o, IC_SHARE, "Share", SWALLOW, "It did not start", "The device could not open its own Wi-Fi. Wait a moment and try again.", "Try again", A_HOTSPOT, 1, "Back"); return; }
  if (!n.ap) { say(o, IC_SHARE, "Share", SQUARE, "Open it on your phone", "Makes a small Wi-Fi of its own. Get your logs, add networks, name places and friends.", "Start", A_HOTSPOT, 1, "Back"); return; }
  if (n.ap_clients && !c.share_code) { o.layout = L_JOINED; o.head(IC_SHARE, "Share"); put(o.big, "%d phone%s joined. Open", n.ap_clients, n.ap_clients == 1 ? "" : "s"); put(o.extra[0], "%s", n.ap_ssid); put(o.extra[1], "%s", n.ap_pass); o.foot("Stop", A_HOTSPOT, 0); o.foot("Show code", A_HOTSPOT, 2); return; }
  o.layout = L_QR; o.back = 0; put(o.body, "WIFI:T:WPA;S:%s;P:%s;;", n.ap_ssid, n.ap_pass); put(o.extra[0], "%s", n.ap_ssid); put(o.extra[1], "%s", n.ap_pass); o.foot("Stop sharing", A_HOTSPOT, 0);
}
static void update(const Ctx& c, View& o) {
  const Vm& v = c.v; const OtaStatus& u = v.ota; char b[160]; bool on = v.wifi.state == NET_ONLINE; char big[56];
  switch (u.state) {
    case OTA_AVAILABLE: if (v.have_power && v.power.gauge_ok && v.power.pct < 15 && !v.power.usb) { snprintf(b, sizeof b, "SignalOS %s is there, but an update needs 15%% battery or a cable.", u.version); say(o, IC_UPDATE, "Updates", SQUARE, "Charge it first", b, "OK", A_BACK, 0); return; }
      snprintf(big, sizeof big, "SignalOS %s", u.version); snprintf(b, sizeof b, "%.58s. %.1f MB. You can keep using it.", u.notes, u.size / 1048576.0); say(o, IC_UPDATE, "Updates", SWALLOW, big, b, "Download", A_OTA, 1, "Later"); return;
    case OTA_DOWNLOADING: case OTA_VERIFYING: o.layout = L_DOWNLOAD; o.back = 0; o.level = u.progress / 100.0f; put(o.big, "SignalOS %s", u.version); if (u.state == OTA_VERIFYING) put(o.small, "%s", "Checking the file"); else put(o.small, "%d%% of %.1f MB", u.progress, u.size / 1048576.0); put(o.body, "%s", "SOS still works while it installs"); o.foot("Use it meanwhile", A_HOME); return;
    case OTA_READY: if (v.sos) { say(o, IC_UPDATE, "Updates", SQUARE, "Ready, but not now", "It waits until your SOS is over.", "Back", A_BACK, 0); return; } say(o, IC_UPDATE, "Updates", SWALLOW, "Ready. Restart?", "Takes about 10 seconds. SOS and messages are off until it is back.", "Restart now", A_OTA, 2, "Later", A_HOME); return;
    case OTA_CHECKING: say(o, IC_UPDATE, "Updates", SQUARE, "Looking", "Asking for the newest version.", "Back", A_BACK, 0); o.blink = true; return;
    case OTA_WENT_BACK: snprintf(big, sizeof big, "Went back to %s", SS_FW_VERSION); say(o, IC_UPDATE, "Updates", SWALLOW, big, "The new version did not start properly, so it put this one back. Nothing was lost.", "OK", A_HOME, 0, "Look again", A_OTA, 0); return;
    case OTA_UPDATED: snprintf(big, sizeof big, "SignalOS %s is on", SS_FW_VERSION); say(o, IC_UPDATE, "Updates", SQUARE, big, "The update worked. Places, friends and settings are as you left them.", "OK", A_HOME, 0); return;
    case OTA_ERROR: if (on || c.tried_update) { say(o, IC_UPDATE, "Updates", SWALLOW, on ? "It did not work" : "Could not look", on ? "The download server did not answer properly. Nothing was changed." : "No Wi-Fi right now. You can also send the file from your phone, in Share.", "Try again", A_OTA, 0, "Open Share", OPEN(P_SHARE)); return; } break;
    case OTA_UP_TO_DATE: snprintf(b, sizeof b, "SignalOS %s. It looks once a day when there is Wi-Fi.", SS_FW_VERSION); say(o, IC_UPDATE, "Updates", SQUARE, "You have the newest", b, "Look now", A_OTA, 0, "Back"); return;
    default: break;
  }
  snprintf(big, sizeof big, "SignalOS %s", SS_FW_VERSION); say(o, IC_UPDATE, "Updates", SQUARE, big, on ? "Not checked yet." : "No Wi-Fi right now, so it cannot look for a newer one.", "Look now", A_OTA, 0, "Back");
}

// ---------------------------------------------------------------- Setup
static Item& row(View& o, const char* l, const char* val, uint8_t act = A_NONE, int32_t arg = 0) { Item& i = o.add(l, act, arg); put(i.val, "%s", val); return i; }
static const char* onoff(bool b) { return b ? "On" : "Off"; }
static const uint8_t DIMS[] = {15, 30, 60, 120, 240};
static void dim_text(uint8_t s, char* b, size_t n) { if (s < 60) snprintf(b, n, "%d s", s); else snprintf(b, n, "%d min", s / 60); }
static void zone_text(int m, char* b, size_t n) { int a = abs(m); if (a % 60) snprintf(b, n, "UTC%c%d:%02d", m < 0 ? '-' : '+', a / 60, a % 60); else snprintf(b, n, "UTC%c%d", m < 0 ? '-' : '+', a / 60); }
static void setup(const Ctx& c, uint8_t page, View& o) {
  const Vm& v = c.v; const Settings& s = v.s; char b[24]; o.layout = L_ROWS;
  switch (page) {
    case P_SETUP: o.head(IC_SETUP, "Setup"); row(o, "Face", s.auto_face ? "By itself" : face::NAME[s.face], OPEN(P_FACE)); row(o, "Your three flags", "", OPEN(P_FLAGS)); snprintf(b, sizeof b, "%d%%", s.brightness); row(o, "Screen and sound", b, OPEN(P_SCREEN)); row(o, "Wi-Fi", !s.wifi ? "Off" : v.wifi.state == NET_ONLINE ? v.wifi.ssid : "Not joined", OPEN(P_WIFI));
      snprintf(b, sizeof b, "Channel %d", s.lora_channel + 1); row(o, "Radio and GPS", b, OPEN(P_RADIO)); row(o, "Units and time", s.metric ? "Metric" : "Imperial", OPEN(P_UNITS)); row(o, "Card", !v.card ? "No card" : s.logging ? "Logging" : "In", OPEN(P_CARD)); row(o, "About", SS_FW_VERSION, OPEN(P_ABOUT)); return;
    case P_WHEN: o.head(IC_SETUP, "Switch by itself"); row(o, "Switch by itself", onoff(s.auto_face), A_STEP, S_AUTOFACE); { static const char* w[] = {"Most of the day", "On known Wi-Fi", "Walking, no Wi-Fi", "After dark"}; for (int i = 0; i < 4; i++) row(o, w[i], face::NAME[s.when[i]], A_STEP, S_WHEN + i); } put(o.body, "%s", s.auto_face ? "It changes while the screen is dimmed, never while you use it." : "Turn it on and it picks the face for you."); return;
    case P_SCREEN: o.head(IC_SETUP, "Screen and sound"); snprintf(b, sizeof b, "%d%%", s.brightness); row(o, "Brightness", b, A_STEP, S_BRIGHT); dim_text(s.screen_off_s, b, sizeof b); row(o, "Dims after", b, A_STEP, S_DIM_AFTER); row(o, "Time when dimmed", onoff(s.aod), A_STEP, S_AOD); row(o, "Buzz", onoff(s.haptics), A_STEP, S_BUZZ); row(o, "SOS siren", onoff(s.siren), A_STEP, S_SIREN); put(o.body, "%s", s.siren ? "Left and right change the lit line." : "SOS still sends with the siren off."); return;
    case P_WIFI: { o.head(IC_AIR, "Wi-Fi"); const NetStatus& w = v.wifi;
      if (s.wifi && (w.state == NET_NO_NETWORK || w.state == NET_FAILED)) { say(o, IC_AIR, "Wi-Fi", SQUARE, w.known ? "No known network here" : "No networks saved", w.known ? "Looking again in 2 minutes. Time comes from GPS until then." : "Add one from your phone, in Share.", "Add a network", OPEN(P_SHARE), "Turn Wi-Fi off", A_STEP, S_WIFI); return; }
      row(o, "Wi-Fi", onoff(s.wifi), A_STEP, S_WIFI); if (s.wifi) row(o, "Joined", w.state == NET_ONLINE ? w.ssid : "Looking"); if (w.state == NET_ONLINE) { snprintf(b, sizeof b, "%d, %s", w.rssi, strength(w.rssi)); for (char* p = b; *p; p++) if (*p >= 'A' && *p <= 'Z') *p = (char)(*p + 32); row(o, "Strength", b); }
      snprintf(b, sizeof b, "%d", w.known); row(o, "Known networks", b, OPEN(P_NETS)); row(o, "Look for updates", s.auto_update ? "Daily" : "Never", A_STEP, S_AUTOUP); put(o.body, "%s", "Used for time, weather and updates. Add networks from your phone, in Share."); return; }
    case P_RADIO: o.head(IC_MESH, "Radio and GPS"); row(o, "Mesh", onoff(s.mesh), A_STEP, S_MESH); row(o, "Channel", freq_of(s.lora_channel, b, sizeof b), A_STEP, S_CHANNEL); row(o, "Reach", s.lora_power >= 22 ? "Farthest" : s.lora_power >= 17 ? "Far" : "Near", A_STEP, S_REACH); row(o, "GPS", s.gnss_psm ? "Saver" : "Always", A_STEP, S_GPS);
      { char r[40]; snprintf(r, sizeof r, "%u sent, %u heard, %u%% left", v.lora.tx_count, v.lora.rx_count, v.lora.budget_pct); Item& i = row(o, "Radio use", ""); put(i.small, "%s", r); } put(o.body, "%s", "Friends must be on the same channel. \u201cLeft\u201d is the sending time the radio may still use."); return;
    case P_UNITS: o.head(IC_SETUP, "Units and time"); row(o, "Units", s.metric ? "Metric" : "Imperial", A_STEP, S_UNITS); zone_text(s.tz_min, b, sizeof b); row(o, "Time zone", b, A_STEP, S_ZONE); row(o, "Time from", !v.have_time() ? "Not yet" : v.time_from == 1 ? "GPS" : "Wi-Fi"); put(o.body, "%s", "With Wi-Fi, the time zone sets itself."); return;
    case P_CARD: if (!v.card) { say(o, IC_SHARE, "Card", SQUARE, "No card", "Put a microSD card in to log sweeps, your route and messages. Places and settings are kept in the device.", "Back", A_BACK, 0); return; }
      o.head(IC_SHARE, "Card"); row(o, "Logging", onoff(s.logging), A_STEP, S_LOG); snprintf(b, sizeof b, "%d lines", v.logged[0]); row(o, "Sweeps", b); snprintf(b, sizeof b, "%d points", v.logged[1]); row(o, "Route", b); snprintf(b, sizeof b, "%d", v.logged[2]); row(o, "Messages", b); row(o, "Get the files", "", OPEN(P_SHARE)); put(o.body, "%s", v.card_stuck ? "The card takes no more. Empty it or put in another one." : "Counted since it was switched on. Places and settings are kept in the device."); return;
    case P_ABOUT: { o.head(IC_SETUP, "About"); row(o, "SignalOS", SS_FW_VERSION, OPEN(P_UPDATE)); snprintf(b, sizeof b, "%04X", v.lora.node_id); row(o, "This device", b); row(o, "Friends see", s.name[0] ? s.name : b, OPEN(P_SHARE)); int bad = 0; for (int i = 0; i < 16; i++) bad += (v.faults & ~(uint32_t)F_SD) >> i & 1; if (bad) snprintf(b, sizeof b, "%d not answering", bad); else snprintf(b, sizeof b, "All answering"); row(o, "Parts", b, bad ? A_OPEN : A_NONE, open_arg(P_FAULT)); row(o, "Turn off", "", OPEN(P_OFF)); row(o, "Erase everything", "", OPEN(P_SURE, sure_arg(SURE_ERASE))); put(o.body, "%s", "Hold B for 3 s while switching on to go back one version."); return; }
    default: return;
  }
}
static void face_page(const Ctx& c, int32_t arg, View& o) { // arg: the face you are looking at + 1
  int f = arg ? (arg - 1) % FACE_COUNT : c.face; const Settings& s = c.v.s; o.layout = L_FACES; o.back = 0; o.pick = (uint8_t)f; char b[34]; bool in_use = !s.auto_face && s.face == f;
  snprintf(b, sizeof b, in_use ? "Keep %s" : "Use %s", face::NAME[f]); o.add(b, A_FACE, f); o.add("By itself", OPEN(P_WHEN)); if (s.auto_face) put(o.body, "%s", "This ends switching by itself");
}
static void flags_page(const Ctx& c, View& o) {
  static const struct { const char *n, *d; uint8_t ic; } F[FL_COUNT] = {{"Friends", "Last message", IC_MESH}, {"Sky", "Now and next", IC_SKY}, {"Places", "Nearest saved place", IC_GO}, {"Wi-Fi", "Best channel", IC_AIR}, {"Bluetooth", "New things nearby", IC_BT}, {"Signals", "Anything unexplained", IC_SWEEP}, {"Torch", "One press light", IC_TORCH}, {"Ask", "Your questions", IC_ASK}, {"Log", "What is being saved", IC_SHARE}};
  o.layout = L_FLAGS; o.head(IC_SETUP, "Your three flags"); for (int i = 0; i < 3; i++) { auto& f = F[c.v.s.flags[i] % FL_COUNT]; Item& t = o.add(f.n, A_FLAG, 0x100 | i); put(t.small, "%s", f.d); t.icon = f.ic; } put(o.hint, "%s", "Left and right to change");
}
static void quick(const Ctx& c, View& o) {
  const Vm& v = c.v; const Settings& s = v.s; o.layout = L_QUICK; o.back = 0; auto t = [&](const char* n, uint8_t id, bool on, uint8_t tone) { Item& i = o.add(n, A_TOGGLE, id); i.on = on; i.tone = tone; };
  t("Wi-Fi", S_WIFI, s.wifi, AMBER); t("Hotspot", S_HOTSPOT, v.wifi.ap, BLUE); t("Torch", S_TORCH, false, AMBER); t("Log", S_LOG, s.logging, PLAIN); t("Buzz", S_BUZZ, s.haptics, PLAIN); t("Siren", S_SIREN, s.siren, PLAIN); t("GPS saver", S_GPS, s.gnss_psm, BLUE); t("Mesh", S_MESH, s.mesh, PLAIN);
  Item& b = o.add("", A_STEP, S_BRIGHT); put(b.big, "%d%% bright", s.brightness); b.level = s.brightness / 100.0f; char q[24]; put(o.small, "%s", v.power.usb ? (v.power.charging ? "Charging" : "Plugged in") : fmt_left(v.power.minutes, q, sizeof q));
  o.add("Save place", A_SAVE).icon = IC_GO; char m[16]; snprintf(m, sizeof m, "%d missed", c.n_missed); o.add(m, OPEN(P_MISSED)).icon = IC_MESH; o.add("Setup", OPEN(P_SETUP)).icon = IC_SETUP; o.add("Turn off", OPEN(P_OFF)).icon = IC_POWER;
}
static void hold(const Ctx& c, int32_t tool, View& o) {
  const Vm& v = c.v; if (tool < 0 || tool >= T_COUNT) tool = T_GO; const ToolInfo& t = TOOLS[tool]; o.layout = L_CARD; o.icon = t.icon; put(o.title, "%s", t.name); put(o.small, "%s", "Shortcuts"); o.pick = 1; o.add("Open", OPEN(t.page));
  switch (tool) {
    case T_AIR: o.add("Channels", OPEN(P_CHAN)); o.add("Wi-Fi settings", OPEN(P_WIFI)); break; case T_BT: o.add("Show it on Home", A_FLAG, FL_BT); break; case T_SWEEP: o.add("Show it on Home", A_FLAG, FL_SIGNALS); o.add("Log it to the card", OPEN(P_CARD)); break;
    case T_GO: o.add("Save this place", A_SAVE); if (v.n_wp) o.add("Go to the last one", A_LAST_PLACE); o.add("Send where I am", A_SEND_POS, mesh::BROADCAST); break; case T_MESH: o.add("Write to everyone", OPEN(P_REPLY, mesh::BROADCAST)); o.add("Who is near", OPEN(P_PEOPLE)); o.add("Radio settings", OPEN(P_RADIO)); break;
    case T_SKY: o.add("Show it on Home", A_FLAG, FL_SKY); o.add("Units", OPEN(P_UNITS)); break; case T_ASK: o.add("Show it on Home", A_FLAG, FL_ASK); break; case T_LEVEL: o.add("Set zero here", A_ZERO); break; case T_TORCH: o.add("Red light", A_TORCH_RED, 1); o.add("Show it on Home", A_FLAG, FL_TORCH); break;
    case T_SHARE: o.add(v.wifi.ap ? "Stop sharing" : "Start sharing", A_HOTSPOT, v.wifi.ap ? 0 : 1); o.add("Card", OPEN(P_CARD)); break; case T_UPDATE: o.add("Look now", A_OTA, 0); break; default: o.add("Your three flags", OPEN(P_FLAGS)); o.add("Screen and sound", OPEN(P_SCREEN)); o.add("Turn off", OPEN(P_OFF)); break;
  }
}

static const char* part_name(uint32_t f, const char*& what) {
  struct { uint32_t f; const char *n, *w; } static const P[] = {{F_RADIO, "Radio", "Messages and SOS cannot go out."}, {F_EXPANDER, "Button chip", "The buttons may not work. Touch does."}, {F_DISPLAY, "Screen", "Nothing can be shown."}, {F_GAUGE, "Battery gauge", "The battery level is unknown, the rest works."}, {F_IMU, "Motion sensor", "Level will not work, the rest does."}, {F_BME, "Weather sensor", "No forecast without Wi-Fi, the rest works."}, {F_HAPTIC, "Buzzer", "It cannot buzz, the rest works."}, {F_TOUCH, "Touch", "Use the buttons. Everything works with them."}};
  for (auto& p : P) if (f & p.f) { what = p.w; return p.n; }
  what = ""; return nullptr;
}
void build(uint8_t page, int32_t arg, const Ctx& c, View& o) {
  const Vm& v = c.v; o.reset(L_BLANK); char b[80]; const char* w;
  switch (page) {
    case P_HOME: home(c, o); break;
    case P_TOOLS: o.layout = L_TILES; o.back = 0; for (int i = 0; i < T_COUNT; i++) o.add(TOOLS[i].name, OPEN(TOOLS[i].page)).icon = TOOLS[i].icon; break;
    case P_HOLD: hold(c, arg, o); break;
    case P_FLAGS: flags_page(c, o); break;
    case P_MISSED: if (!c.n_missed) { say(o, IC_MESH, "Missed", SQUARE, "Nothing missed", "What you did not look at in time waits here.", "Back", A_BACK, 0); break; } o.layout = L_STACK; snprintf(b, sizeof b, "%d", c.n_missed); o.head(IC_MESH, "You missed", b); for (int i = c.n_missed - 1; i >= 0; i--) { const Missed& m = c.missed[i]; Item& t = o.add(m.big, A_OPEN, open_arg(m.page, m.arg)); char k[12]; put(t.small, "%.48s, %s", m.small, fmt_clock(v, m.t, k, sizeof k)); t.icon = m.icon; if (m.page == P_MESH) t.shape = SWALLOW; } o.foot("Clear all", A_CLEAR_MISSED); break;
    case P_QUICK: quick(c, o); break;
    case P_AIR: air(c, o); break; case P_NET: net_page(c, o); break; case P_CHAN: chan(c, o); break; case P_BT: bt(c, o); break; case P_BLE: ble_page(c, o); break; case P_FIND: find(c, o); break; case P_SWEEP: sweep(c, o); break;
    case P_WHERE: where(c, o); break; case P_NAME: name_page(c, arg, o); break; case P_PLACES: places(c, o); break; case P_PLACE: place(c, arg, o); break; case P_GO: go_page(c, o); break; case P_THERE: there(c, o); break;
    case P_NOSAVE: if (arg == 2) { put(o.right, "%d of %d", Vm::MAX_PLACES, Vm::MAX_PLACES); say(o, IC_GO, "Go", SWALLOW, "That is 16 places", "It cannot hold more. Delete one you no longer need, then save again.", "Pick one to delete", OPEN(P_PLACES), "Not now"); } else { no_gps(c, o, "Save place"); put(o.big, "%s", v.gps() ? "GPS is back" : "No GPS yet"); if (v.gps()) { put(o.body, "%s", "You can save this place now."); o.n = 0; o.blink = false; o.add("Save here", A_SAVE); o.add("Back", A_BACK); } } break;
    case P_MESH: chat(c, o); break; case P_PEOPLE: people(c, o); break; case P_PERSON: person(c, arg, o); break; case P_REPLY: if (!v.s.mesh) mesh_off(o); else reply(c, arg, o); break; case P_SENT: sent(c, o); break; case P_ASKED: asked(c, arg, o); break; case P_ALERT: alert(c, o); break;
    case P_ASK: ask(c, o); break; case P_SKY: sky(c, o); break; case P_LEVEL: level(c, o); break; case P_TORCH: torch(c, o); break; case P_SHARE: share(c, o); break; case P_UPDATE: update(c, o); break;
    case P_FACE: face_page(c, arg, o); break;
    case P_LOW: { char t[24]; int p = (int)lroundf(v.power.pct); snprintf(b, sizeof b, "%d%% left", p); char q[150]; fmt_left(v.power.minutes, t, sizeof t); snprintf(q, sizeof q, "%s%sSaving power dims the screen and checks GPS less often.", t[0] ? t : "", t[0] ? ". " : ""); if (v.s.saver) say(o, IC_POWER, "Battery", SWALLOW, b, "Already saving power. Plug it in when you can.", "OK", A_HOME, 0); else say(o, IC_POWER, "Battery", SWALLOW, b, q, "Save power", A_SAVER, 0, "Carry on", A_HOME); break; }
    case P_DYING: snprintf(b, sizeof b, "%d%% left. Plug in", (int)lroundf(v.power.pct)); say(o, IC_POWER, "Battery", SWALLOW, b, v.have_pos ? "Send your position now if you may need to be found." : "It switches itself off when empty.", v.have_pos ? "Send where I am" : "OK", v.have_pos ? A_SEND_POS : A_HOME, mesh::BROADCAST, v.have_pos ? "OK" : nullptr, A_HOME); o.tone = RED; break;
    case P_OFF: if (v.sos) say(o, IC_POWER, "Turn off", SWALLOW, "Not during SOS", "Stop the SOS first: hold the SOS button for 2 seconds.", "Back", A_BACK, 0); else say(o, IC_POWER, "Turn off", SWALLOW, "Turn off?", "GPS stops and friends cannot reach you. Any button turns it back on.", "Turn off", A_SLEEP, 0, "Stay on"); break;
    case P_NOCARD: if (v.card && v.card_stuck) say(o, IC_SHARE, "Card", SWALLOW, "The card takes no more", "It is full or broken, so logging has stopped. Your places and settings are safe in the device.", "OK", A_HOME, 0, "Turn logging off", A_LOG_OFF); else if (v.card) say(o, IC_SHARE, "Card", SQUARE, "The card is back", "Logging goes on.", "OK", A_HOME, 0); else say(o, IC_SHARE, "Card", SWALLOW, "No card", "Logging has stopped. Your places and settings are safe in the device.", "OK", A_HOME, 0, "Turn logging off", A_LOG_OFF); break;
    case P_FAULT: { const char* n = part_name(v.faults, w); if (!n) { say(o, IC_SETUP, "Parts", SQUARE, "All parts answer", "Nothing to do.", "OK", A_BACK, 0); break; } char q[56], t[150]; snprintf(q, sizeof q, "%s is not answering", n); snprintf(t, sizeof t, "%s Switching off and on may fix it.", w); say(o, IC_SETUP, "Parts", SWALLOW, q, t, "OK", A_HOME, 0, "Turn off", OPEN(P_OFF)); break; }
    case P_USE: { static const char* n[] = {"Every day", "Fixing Wi-Fi", "Outdoors", "Finding signals"}; static const char* d[] = {"Friends, weather, places", "Channels, Bluetooth, log", "Places, weather, friends", "Sweep, new devices, Wi-Fi"}; o.layout = L_PICK; o.back = 0; put(o.big, "%s", "What is it for?"); put(o.body, "%s", "Picks your first three flags. Change them any time.");
      static const uint8_t ic[] = {IC_MESH, IC_AIR, IC_GO, IC_SWEEP}; for (int i = 0; i < USE_COUNT; i++) { Item& t = o.add(n[i], A_USE, i); put(t.small, "%s", d[i]); t.icon = ic[i]; }
      break; }
    case P_SURE: { int k = arg >> 4; char q[56];
      if ((arg & 15) == SURE_ERASE) { say(o, IC_SETUP, "Erase", SWALLOW, "Erase everything?", "Places, friends, networks and settings are gone for good. The card is not touched.", "Keep everything", A_BACK, 0, "Erase", A_ERASE); o.tone = RED; break; }
      if ((arg & 15) == SURE_FORGET) { if (k >= v.n_nets) { build(P_NETS, 0, c, o); break; } snprintf(q, sizeof q, "%s", v.nets[k]); char t[150]; snprintf(t, sizeof t, "%s. To add it again you need the password.", q); say(o, IC_AIR, "Wi-Fi", SWALLOW, "Forget this network?", t, "Forget it", A_FORGET, k, "Keep it"); break; }
      if (k >= v.n_wp) { places(c, o); break; } snprintf(q, sizeof q, "Delete %s?", v.wp[k].name); say(o, IC_GO, "Go", SWALLOW, q, "The place is gone for good. The others stay.", "Delete it", A_DELETE, k, "Keep it"); break; }
    case P_NETS: if (!v.n_nets) { say(o, IC_AIR, "Wi-Fi", SQUARE, "No networks saved", "Add one from your phone, in Share.", "Add a network", OPEN(P_SHARE), "Back"); break; }
      o.layout = L_STACK; snprintf(b, sizeof b, "%d of 4", v.n_nets); o.head(IC_AIR, "Known networks", b); for (int i = 0; i < v.n_nets; i++) { Item& t = o.add(v.nets[i], OPEN(P_SURE, sure_arg(SURE_FORGET, i))); t.icon = IC_AIR; put(t.small, "%s", v.wifi.state == NET_ONLINE && !strcmp(v.wifi.ssid, v.nets[i]) ? "Joined now" : "Open to forget it"); } o.foot("Add a network", OPEN(P_SHARE)); break;
    case P_CRASHED: say(o, IC_SETUP, "SignalOS", SWALLOW, "It restarted by itself", "Something went wrong and it started again. Your places, friends and settings are safe.", "OK", A_HOME, 0, "Look for updates", OPEN(P_UPDATE)); break;
    case P_BYE: { static const char* n[] = {"Turning off", "Restarting", "Battery is empty", "Erasing"}; static const char* d[] = {"Any button turns it back on", "Back in about 10 seconds", "Plug it in, then press any button", "It starts again like new"}; o.layout = L_BYE; o.back = 0; put(o.big, "%s", n[arg & 3]); put(o.small, "%s", d[arg & 3]); break; }
    default: setup(c, page, o); break;
  }
}

bool step_setting(Settings& s, uint8_t id, int d) {
  auto flip = [](bool& b) { b = !b; return true; };
  switch (id) {
    case S_BRIGHT: { int b = (s.brightness / 10 + (d > 0 ? 1 : (s.brightness % 10 ? 0 : -1))) * 10; s.brightness = (uint8_t)(b > 100 ? 10 : b < 10 ? 10 : b); return true; }
    case S_DIM_AFTER: { int k = 0; while (k < 4 && DIMS[k] < s.screen_off_s) k++; k = (k + (d > 0 ? 1 : 4)) % 5; s.screen_off_s = DIMS[k]; return true; }
    case S_AOD: return flip(s.aod); case S_BUZZ: return flip(s.haptics); case S_SIREN: return flip(s.siren); case S_WIFI: return flip(s.wifi); case S_AUTOUP: return flip(s.auto_update); case S_GPS: return flip(s.gnss_psm); case S_UNITS: return flip(s.metric); case S_LOG: return flip(s.logging); case S_MESH: return flip(s.mesh);
    case S_CHANNEL: s.lora_channel = (uint8_t)((s.lora_channel + (d > 0 ? 1 : lora::N_CHANNELS - 1)) % lora::N_CHANNELS); return true;
    case S_REACH: { static const uint8_t P[] = {14, 20, 22}; int k = s.lora_power >= 22 ? 2 : s.lora_power >= 17 ? 1 : 0; s.lora_power = P[(k + (d > 0 ? 1 : 2)) % 3]; return true; }
    case S_ZONE: { int z = s.tz_min + (d > 0 ? 30 : -30); s.tz_min = (int16_t)(z > 840 ? -720 : z < -720 ? 840 : z); return true; }
    case S_AUTOFACE: return flip(s.auto_face);
    case S_WHEN: case S_WHEN + 1: case S_WHEN + 2: case S_WHEN + 3: { uint8_t& f = s.when[id - S_WHEN]; f = (uint8_t)((f + (d > 0 ? 1 : FACE_COUNT - 1)) % FACE_COUNT); return true; }
    default: return false;
  }
}
}}
