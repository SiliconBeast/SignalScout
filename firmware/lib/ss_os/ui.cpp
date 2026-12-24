#include "face.h"
#include "board.h"
#include "correlate.h"
#include <math.h>
#include <stdlib.h>
namespace ss { namespace os {
using namespace gfx;

// ---------------------------------------------------------------- small helpers
void Ui::cmd(CmdType t, int32_t a, const char* text) { Cmd c(t, a); if (text) snprintf(c.text, sizeof c.text, "%s", text); bus_.cmds.push(c); }
void Ui::save(const Settings& s) { vm.s = s; Cmd c(CMD_SET_SETTINGS); c.settings = s; bus_.cmds.push(c); }
float Ui::ease(int k, float want, float rate, bool angle) { // moves towards the value; the first one jumps
  auto& e = ease_[k]; if (!e.set || still || now_ - e.t > 1000) { e.set = true; e.v = want; e.t = now_; return want; }
  float d = want - e.v; if (angle) { while (d > 180) d -= 360; while (d < -180) d += 360; }
  float f = 1 - expf(-(float)(now_ - e.t) * rate / 1000); e.t = now_; e.v += d * f; if (fabsf(want - e.v) < 0.002f) e.v = want; if (angle && fabsf(d) < 0.3f) e.v = want; return e.v;
}

// ---------------------------------------------------------------- moving around
void Ui::go(uint8_t page, int32_t arg) { Place& p = st_[top_]; p.page = page; p.arg = arg; p.sel = -1; p.key = 0; p.opened = now_; p.layout = 255; for (auto& e : ease_) e.set = false; if (page == P_MESH || page == P_REPLY) { vm.mark_read(); unmiss(P_MESH); } if (page == P_FIND) return; if (page == P_TORCH) { torch_ = 100; torch_red_ = face_ == FACE_EMBER; } }
void Ui::open(uint8_t page, int32_t arg) {
  if (top_ >= 0 && st_[top_].page == page && st_[top_].arg == arg) return;
  if (top_ == 9) { for (int i = 2; i < 10; i++) st_[i - 1] = st_[i]; top_--; }
  top_++; go(page, arg);
}
void Ui::swap(uint8_t page, int32_t arg) { if (top_ < 1) open(page, arg); else go(page, arg); }
void Ui::home() { top_ = -1; open(P_HOME); lit_ = false; ban_.on = false; }
void Ui::back() { if (top_ > 0) { if (st_[top_].page == P_FIND) cmd(CMD_FIND, 0); top_--; st_[top_].opened = st_[top_].page == P_HOME ? now_ - 5000 : now_; for (auto& e : ease_) e.set = false; } else home(); }
bool Ui::stays_on() const {
  switch (page()) { case P_AIR: case P_NET: case P_CHAN: case P_BT: case P_BLE: case P_FIND: case P_SWEEP: case P_LEVEL: case P_TORCH: case P_BYE: return true;
    case P_UPDATE: return vm.ota.state == OTA_DOWNLOADING || vm.ota.state == OTA_VERIFYING; case P_SHARE: return vm.wifi.ap; default: return false; }
}
void Ui::wake(uint32_t now) { t_used_ = now; if (!asleep_) return; asleep_ = false; t_nap_ = 0; if (now - t_slept_ > 120000) home(); else if (page() == P_HOME) st_[top_].opened = now; }
void Ui::sleep(uint32_t now) { if (asleep_) return; asleep_ = true; t_slept_ = now; ban_.on = false; if (page() == P_ALERT) { back(); } }

// ---------------------------------------------------------------- telling you things
void Ui::miss(uint8_t icon, const char* big, const char* small, uint8_t pg, int32_t arg, uint32_t now) {
  for (int i = 0; i < n_missed_; i++) if (missed_[i].page == pg && missed_[i].arg == arg && !strcmp(missed_[i].big, big)) { for (int k = i; k < n_missed_ - 1; k++) missed_[k] = missed_[k + 1]; n_missed_--; break; }
  if (n_missed_ == 8) { for (int k = 1; k < 8; k++) missed_[k - 1] = missed_[k]; n_missed_--; }
  Missed& m = missed_[n_missed_++]; m.icon = icon; m.page = pg; m.arg = arg; m.t = now; put(m.big, "%s", big); put(m.small, "%s", small);
}
void Ui::unmiss(uint8_t pg) { int o = 0; for (int i = 0; i < n_missed_; i++) if (missed_[i].page != pg) missed_[o++] = missed_[i]; n_missed_ = o; }
// One banner per tool every 45 s. Nothing covers your own SOS; with the torch on it only buzzes.
void Ui::notify(uint8_t icon, uint8_t prio, const char* big, const char* small, uint8_t pg, int32_t arg, uint32_t now, bool full) {
  bool quiet = vm.sos || locked_ || (page() == P_TORCH && !asleep_) || page() == P_BYE || !ready_ || !vm.s.setup_done;
  if (!vm.sos && prio >= PR_SIGNAL) buzz(prio >= PR_MESSAGE ? HAP_DOUBLE : HAP_CLICK);
  if (quiet) { miss(icon, big, small, pg, arg, now); return; }
  if (full && (asleep_ || page() == P_HOME || prio == PR_BATTERY)) { bool nap = asleep_; uint32_t s = t_slept_; asleep_ = false; if (nap && now - s > 120000) home(); open(pg, arg); ban_.on = false; t_used_ = now; t_nap_ = nap ? now + 10000 : 0; if (pg == P_ALERT) miss(icon, big, small, P_MESH, 0, now); return; }
  if (asleep_) { miss(icon, big, small, pg, arg, now); return; }
  if (prio <= PR_UPDATE && page() != P_HOME) { miss(icon, big, small, pg, arg, now); return; } // small news waits for Home
  bool wait = t_tool_[icon] && now - t_tool_[icon] < QUIET_MS && prio < PR_BATTERY;
  if (wait || (ban_.on && ban_.prio > prio)) { miss(icon, big, small, pg, arg, now); return; }
  if (ban_.on) miss(ban_.icon, ban_.big, ban_.small, ban_.page, ban_.arg, now);
  t_tool_[icon] = now; ban_.on = true; ban_.icon = icon; ban_.prio = prio; ban_.page = pg; ban_.arg = arg; ban_.t = now; ban_.t_a = now + (now - t_used_ < 1500 ? 1200 : 300); ban_.tone = prio == PR_MESSAGE || prio == PR_BATTERY ? AMBER : PLAIN; put(ban_.big, "%s", big); put(ban_.small, "%s", small);
}

// ---------------------------------------------------------------- events
void Ui::event(const Event& e, uint32_t now) {
  bool sled = vm.sled, card = vm.card, known = vm.storage_known, sos = vm.sos; int16_t tz = vm.s.tz_min; uint8_t was_face = vm.s.face; bool stuck = vm.card_stuck; char w[64], b[34];
  if (e.type == EV_KEY) { keys(e, now); return; }
  vm.apply(e);
  switch (e.type) {
    case EV_SETTINGS: if (page() == P_FACE && ready_ && vm.s.face != was_face) st_[top_].arg = 0; // someone chose another one: show that
      if (!ready_) { ready_ = true; home(); if (!vm.s.setup_done) open(P_USE); else if (vm.faults & ~(uint32_t)F_SD) open(P_FAULT); } break;
    case EV_TIME: if (e.u.time.tz_min != tz) { Settings s = vm.s; save(s); } break;
    case EV_SOS: if (sos != vm.sos) { ban_.on = false; asleep_ = false; t_used_ = now; if (vm.sos) { sos_over_ = false; } else { sos_over_ = true; t_over_ = now; osel_ = 0; home(); } } break;
    case EV_SLED: if (vm.sled != sled && now - t_boot_ > 6000 && page() != P_SWEEP) { if (vm.sled) notify(IC_SWEEP, PR_INFO, "Sled attached", "Sweep is ready", P_SWEEP, 0, now); } break;
    case EV_STORAGE: if (known && card && !vm.card && vm.s.logging) notify(IC_SHARE, PR_SIGNAL, "Card is out", "Logging has stopped", P_NOCARD, 0, now); break;
    case EV_LOG: if (vm.card_stuck && !stuck && vm.s.logging) notify(IC_SHARE, PR_SIGNAL, "Card takes no more", "Logging has stopped", P_NOCARD, 0, now); break;
    case EV_CRASHED: miss(IC_SETUP, "It restarted by itself", "Nothing was lost", P_CRASHED, 0, now); if (ready_ && vm.s.setup_done && !vm.sos) open(P_CRASHED); break;
    case EV_FAULTS: if (vm.faults & ~(uint32_t)F_SD) { miss(IC_SETUP, "A part is silent", "See what will not work", P_FAULT, 0, now); if (vm.s.setup_done && ready_) open(P_FAULT); } break; // before the settings arrive: see above
    case EV_SAVED: if (vm.saved_result == 0) { buzz(HAP_DOUBLE); unmiss(P_NOSAVE); if (page() == P_NOSAVE || page() == P_HOLD) swap(P_NAME, -1); else open(P_NAME, -1); } else if (page() == P_NOSAVE) swap(P_NOSAVE, vm.saved_result); else open(P_NOSAVE, vm.saved_result); break;
    case EV_BLE_END: { const Seen<BleDev>* q = vm.newest_fresh(); if (q && q->t_first == e.t_ms && page() != P_BT && page() != P_BLE && page() != P_FIND) { put(b, "%s", "New nearby"); put(w, "%s, %d dBm", q->d.name[0] ? q->d.name : "Unnamed device", q->d.rssi); notify(IC_BT, PR_SIGNAL, b, w, P_BT, 0, now); } break; }
    case EV_OTA:
      if (vm.ota.state == OTA_AVAILABLE && strcmp(told_version_, vm.ota.version)) { put(told_version_, "%s", vm.ota.version); if (page() != P_UPDATE) { put(b, "SignalOS %s", vm.ota.version); notify(IC_UPDATE, PR_UPDATE, b, "Ready to download", P_UPDATE, 0, now); } }
      else if (vm.ota.state == OTA_READY && page() != P_UPDATE) notify(IC_UPDATE, PR_UPDATE, "Update is ready", "Restart when you like", P_UPDATE, 0, now);
      else if (vm.ota.state == OTA_WENT_BACK) { if (ready_ && vm.s.setup_done) open(P_UPDATE); else miss(IC_UPDATE, "Went back", "The new version did not start", P_UPDATE, 0, now); }
      else if (vm.ota.state == OTA_UPDATED) { if (ready_ && vm.s.setup_done) open(P_UPDATE); else miss(IC_UPDATE, "SignalOS " SS_FW_VERSION, "The update worked", P_UPDATE, 0, now); }
      break;
    case EV_SENT:
      if (e.u.sent.kind == mesh::SOS) { if (e.u.sent.state == SENT_OK) buzz(HAP_DOUBLE); break; }
      if (e.u.sent.state == SENT_OK && page() == P_SENT) buzz(HAP_CLICK);
      if (e.u.sent.state == SENT_NO_ANSWER && e.u.sent.id == vm.sent.id && page() != P_SENT && page() != P_MESH) { if (vm.sent.to == mesh::BROADCAST) put(b, "%s", "Nobody answered"); else put(b, "No answer: %s", vm.who(vm.sent.to)); notify(IC_MESH, PR_SIGNAL, b, vm.sent.text, P_SENT, 0, now); }
      break;
    case EV_MSG: {
      const MeshText& m = e.u.msg; if (m.mine) break; const char* who = vm.who(m.src); const Friend* f = vm.find_friend(m.src);
      if (m.kind == mesh::TEXT) {
        if (page() == P_MESH && !asleep_ && !locked_ && !vm.sos) { vm.mark_read(); buzz(HAP_CLICK); t_used_ = now; if (st_[top_].layout == L_CHAT) st_[top_].sel = -1; }
        else if (page() == P_ALERT && !asleep_) { buzz(HAP_DOUBLE); t_used_ = now; miss(IC_MESH, who, m.text, P_MESH, 0, now); }
        else if (asleep_ || page() == P_HOME) notify(IC_MESH, PR_MESSAGE, who, m.text, locked_ || vm.sos ? P_MESH : P_ALERT, 0, now, true);
        else notify(IC_MESH, PR_MESSAGE, who, m.text, P_MESH, 0, now);
      } else if (m.kind == mesh::ASK_POS) { put(b, "%s asks", who); notify(IC_MESH, PR_MESSAGE, b, "Where are you?", P_ASKED, m.src, now, true); }
      else if (m.kind == mesh::POSITION && f) { char d[16]; if (page() == P_SENT && vm.sent.kind == mesh::ASK_POS) { swap(P_PERSON, m.src); break; } if (vm.have_pos) put(w, "%s %s", fmt_dist(vm, vm.dist_to(f->lat, f->lon), d, sizeof d), wind_word(vm.bearing_to(f->lat, f->lon))); else put(w, "%s", "Sent where they are"); if (page() != P_PERSON) notify(IC_MESH, PR_MESSAGE, who, w, P_PERSON, m.src, now); }
      else if (m.kind == mesh::SOS && f && !f->sos_put_aside) { if (asleep_) { asleep_ = false; } t_used_ = now; ban_.on = false; }
      else if (m.kind == mesh::SOS_CLEAR) { put(b, "%s is OK", who); notify(IC_MESH, PR_MESSAGE, b, "The SOS is over", P_PERSON, m.src, now); }
      break; }
    case EV_GNSS:
      if (vm.go.on && vm.gps()) { float d = vm.go_dist(), near = fmaxf(12, fminf(vm.fix.hacc_m, 25));
        if (d <= near) { put(there_, "%s", vm.go.name); there_m_ = fmaxf(d, vm.fix.hacc_m); there_took_ = now - vm.go.t0; vm.go.on = false; bool here = page() == P_GO || page() == P_HOME; if (page() == P_GO) back(); put(b, "You're at %s", there_); if (vm.sos) break; if (here || asleep_) { buzz(HAP_DOUBLE); wake(now); open(P_THERE); } else notify(IC_GO, PR_ARRIVAL, b, "Arrived", P_THERE, 0, now, true); } }
      break;
    default: break;
  }
}
// Which face to wear. It only changes by itself while the screen is dimmed or Home is just opening.
uint8_t Ui::face_for_now(uint32_t now) {
  if (!(vm.gps() && vm.moving())) t_stood_ = now; else if (now - t_stood_ > 20000) t_walked_ = now;
  const Settings& s = vm.s; if (!s.auto_face) return s.face;
  bool out = t_walked_ && now - t_walked_ < 600000 && vm.wifi.state != NET_ONLINE; return s.when[vm.dark() ? 3 : out ? 2 : vm.wifi.state == NET_ONLINE ? 1 : 0];
}
void Ui::rules(uint32_t now) {
  uint8_t f = face_for_now(now); if (!vm.s.auto_face || asleep_ || (ready_ && !face_set_)) { face_ = f; face_set_ = ready_; }
  const Power& p = vm.power; char b[34];
  if (vm.have_power && p.gauge_ok && ready_ && vm.s.setup_done) {
    if (p.usb || p.pct > 25) warned20_ = warned5_ = false;
    else if (p.pct <= 5 && !warned5_) { warned5_ = warned20_ = true; put(b, "%d%% left", (int)lroundf(p.pct)); notify(IC_POWER, PR_BATTERY, b, "Plug it in", P_DYING, 0, now, true); }
    else if (p.pct <= 20 && !warned20_ && !asleep_) { warned20_ = true; put(b, "%d%% left", (int)lroundf(p.pct)); if (page() == P_HOME && !ban_.on) open(P_LOW); else notify(IC_POWER, PR_ARRIVAL, b, "Save power or plug in", P_LOW, 0, now); }
  }
  bool empty = vm.have_power && p.gauge_ok && !p.usb && p.pct < 1 && p.volts < 3.3f && !vm.sos; if (!empty) t_empty_ = 0; else if (!t_empty_) t_empty_ = now ? now : 1;
  if (empty && now - t_empty_ > 20000 && page() != P_BYE && ready_) bye(BYE_EMPTY); // better than stopping in the middle of something
  if (page() == P_BYE && !vm.sos) { uint32_t t = now - st_[top_].opened; int why = st_[top_].arg;
    if (vm.friend_sos(false) && !bye_done_ && why != BYE_EMPTY) home(); // somebody needs you: stay on
    else if (!bye_done_ && t >= (why == BYE_EMPTY ? 3000u : 1100u)) { bye_done_ = true; if (why == BYE_RESTART) cmd(CMD_OTA, 2); else cmd(why == BYE_ERASE ? CMD_ERASE : CMD_SLEEP); } else if (t > 8000) home(); }
  bool bad = vm.lora.node_id && !vm.lora.ok && !vm.lora.asleep; if (!bad) { t_radio_bad_ = 0; warned_radio_ = false; vm.faults &= ~(uint32_t)F_RADIO; } else if (!t_radio_bad_) t_radio_bad_ = now;
  if (bad && !warned_radio_ && now - t_radio_bad_ > 12000 && ready_) { warned_radio_ = true; vm.faults |= F_RADIO; notify(IC_MESH, PR_SIGNAL, "Radio is silent", "SOS cannot go out", P_FAULT, 0, now); }
  if (ban_.on && now - ban_.t >= BANNER_MS) { ban_.on = false; miss(ban_.icon, ban_.big, ban_.small, ban_.page, ban_.arg, now); }
  if (t_nap_ && now >= t_nap_) { t_nap_ = 0; if (!asleep_ && !vm.sos) { sleep(now); return; } }
  idle_dim_ = false;
  uint32_t idle = now - t_used_, limit = (vm.s.saver ? 15u : vm.s.screen_off_s) * 1000u;
  bool overlay = vm.sos || sos_over_ || vm.friend_sos(false) || !ready_ || (keys_ & KEY_SOS) || !vm.s.setup_done;
  if (!asleep_ && !overlay && !ban_.on && idle >= limit && !stays_on()) { if (page() == P_GO) idle_dim_ = true; else sleep(now); }
  if (vm.friend_sos(false) && idle > 120000 && !vm.sos) { for (int i = 0; i < vm.n_fr; i++) if (vm.fr[i].sos) vm.fr[i].sos_put_aside = true; sleep(now); }
}
// What the rest of the device should do for the screen that is open.
void Ui::device(uint32_t now) {
  (void)now; int m = MODE_HOME; uint8_t p = page();
  if (vm.sos) m = MODE_BEACON; else if (asleep_) m = MODE_AOD;
  else switch (p) { case P_AIR: case P_NET: case P_CHAN: case P_BT: case P_BLE: m = MODE_FIELD; break; case P_SWEEP: m = MODE_SWEEP; break; case P_FIND: m = MODE_FIND; break; case P_LEVEL: m = MODE_LEVEL; break;
    case P_HOME: for (uint8_t f : vm.s.flags) if (f == FL_WIFI || f == FL_BT) m = MODE_GLANCE; break; default: break; }
  if (m != mode_) { mode_ = m; cmd(CMD_SET_MODE, m); }
  int b = -1; bool overlay = vm.sos || sos_over_ || vm.friend_sos(false);
  if (overlay) b = 100; else if (asleep_) b = !vm.s.aod ? 0 : view.layout == L_DIM && view.tone == 1 ? 20 : 8; else if (p == P_TORCH) b = torch_; else if (idle_dim_) b = 20;
  if (b != bright_) { bright_ = b; cmd(CMD_BRIGHTNESS, b); }
}

// ---------------------------------------------------------------- doing things
void Ui::sending(uint8_t kind, uint16_t to, const char* text) { vm.sent.id = 0; vm.sent.kind = kind; vm.sent.to = to; vm.sent.state = SENT_SENDING; vm.sent.tries = 1; vm.sent.by = 0; vm.sent.t = now_; put(vm.sent.text, "%s", text); if (page() == P_REPLY || page() == P_ASKED || page() == P_HOLD || page() == P_SENT) swap(P_SENT); else open(P_SENT); }
void Ui::act(uint8_t a, int32_t g, uint32_t now, int x) {
  Settings s = vm.s; uint16_t to = (uint16_t)g;
  switch (a) {
    case A_NONE: break;
    case A_OPEN: { uint8_t p = (uint8_t)(g & 0xFF); int32_t q = g >> 8; if (p == P_NET && q < vm.n_net) { const WifiAp& w = vm.net_[q].d; vm.aim_find(1, w.bssid, w.channel, w.ssid[0] ? w.ssid : "Hidden"); } if (p == P_BLE && q < vm.n_ble) { const BleDev& d = vm.ble_[q].d; vm.aim_find(2, d.addr, 0, d.name[0] ? d.name : "Unnamed"); } if (page() == P_MISSED) { for (int i = 0; i < n_missed_; i++) if (open_arg(missed_[i].page, missed_[i].arg) == g) { for (int k = i; k < n_missed_ - 1; k++) missed_[k] = missed_[k + 1]; n_missed_--; break; } } if (page() == P_HOLD || page() == P_ALERT) swap(p, q); else open(p, q); break; }
    case A_SWAP: swap((uint8_t)g); break;
    case A_BACK: back(); break;
    case A_HOME: home(); break;
    case A_STEP:
      if (g == S_BRIGHT && x >= 0) { s.brightness = (uint8_t)(((x * 10 + 184) / 368 < 1 ? 1 : (x * 10 + 184) / 368) * 10); save(s); break; }
      if (step_setting(s, (uint8_t)g, 1)) save(s);
      break;
    case A_TOGGLE: if (g == S_HOTSPOT) { share_code_ = false; cmd(CMD_HOTSPOT, vm.wifi.ap ? 0 : 1); if (!vm.wifi.ap) open(P_SHARE); } else if (g == S_TORCH) { torch_red_ = false; open(P_TORCH); } else if (step_setting(s, (uint8_t)g, 1)) save(s); break;
    case A_SAVE: cmd(CMD_WP_SAVE); break;
    case A_RENAME: { int k = g >> 8; cmd(CMD_WP_RENAME, g & 0xFF, k >= 100 ? vm.s.label[(k - 100) & 1] : NAMES[k % N_NAMES]); back(); if (page() == P_PLACE) back(); break; }
    case A_DELETE: cmd(CMD_WP_DELETE, g); buzz(HAP_DOUBLE); if (page() == P_SURE) back(); if (page() == P_THERE) home(); else if (page() == P_PLACE) back(); break;
    case A_FORGET: cmd(CMD_WIFI_FORGET, g); buzz(HAP_DOUBLE); back(); break;
    case A_ERASE: if (!vm.sos) bye(BYE_ERASE); break;
    case A_GO_PLACE: vm.go_place(g); swap(P_GO); break;
    case A_LAST_PLACE: vm.go_place(vm.n_wp - 1); swap(P_GO); break;
    case A_GO_FRIEND: { Friend* f = vm.find_friend(to); if (f) f->sos_put_aside = true; vm.go_friend(to); if (page() == P_PERSON) swap(P_GO); else open(P_GO); break; }
    case A_GO_STOP: vm.go.on = false; if (page() == P_GO) back(); break;
    case A_SEND_POS: if (!vm.have_pos) { if (page() == P_ASKED) swap(P_NOSAVE, 1); else open(P_NOSAVE, 1); break; } if (!vm.s.mesh) { open(P_MESH); break; } cmd(CMD_SEND_POS, to); sending(mesh::POSITION, to, "Position"); break;
    case A_ASK_POS: cmd(CMD_ASK_POS, to); sending(mesh::ASK_POS, to, "Where are you?"); break;
    case A_SAY: { int k = (g >> 16) & 0xFF; const char* t = k == 99 ? "Hi, I'm near" : REPLIES[k % N_REPLIES]; cmd(CMD_SEND_TEXT, to, t); sending(mesh::TEXT, to, t); break; }
    case A_RETRY: { char t[64]; put(t, "%s", vm.sent.text); uint16_t r = vm.sent.to; if (vm.sent.kind == mesh::TEXT) cmd(CMD_SEND_TEXT, r, t); else cmd(vm.sent.kind == mesh::POSITION ? CMD_SEND_POS : CMD_ASK_POS, r); sending(vm.sent.kind, r, t); break; }
    case A_FIND_NET: case A_FIND_BLE: { uint8_t ad[6], ch = vm.target.addr[6]; char nm[33]; memcpy(ad, vm.target.addr, 6); put(nm, "%s", vm.target.name); vm.aim_find(a == A_FIND_NET ? 1 : 2, ad, ch, nm); Cmd c(CMD_FIND, a == A_FIND_NET ? 1 : 2); memcpy(c.text, vm.target.addr, 7); bus_.cmds.push(c); open(P_FIND); break; }
    case A_CLEAR_MISSED: n_missed_ = 0; vm.mark_read(); home(); break;
    case A_FLAG:
      if (g & 0x100) { int i = g & 3; do { s.flags[i] = (uint8_t)((s.flags[i] + 1) % FL_COUNT); } while (s.flags[i] == s.flags[(i + 1) % 3] || s.flags[i] == s.flags[(i + 2) % 3]); save(s); }
      else { bool have = false; for (uint8_t f : s.flags) have |= f == g; if (!have) { s.flags[2] = s.flags[1]; s.flags[1] = s.flags[0]; s.flags[0] = (uint8_t)g; save(s); } home(); }
      break;
    case A_USE: s.use = (uint8_t)g; memcpy(s.flags, USE_FLAGS[g % USE_COUNT], 3); s.setup_done = true; if (g == USE_WIFI) s.logging = vm.card; save(s); home(); open(P_FACE); if (vm.faults & ~(uint32_t)F_SD) open(P_FAULT); break;
    case A_FACE: s.face = (uint8_t)(g % FACE_COUNT); s.auto_face = false; save(s); home(); break;
    case A_ZERO: cmd(CMD_LEVEL_ZERO); if (page() == P_HOLD) swap(P_LEVEL); break;
    case A_TORCH_RED: torch_red_ = g ? true : !torch_red_; if (page() == P_HOLD) { swap(P_TORCH); torch_red_ = true; } break;
    case A_HOTSPOT: if (g == 2) { share_code_ = true; break; } share_code_ = false; cmd(CMD_HOTSPOT, g); if (page() == P_HOLD) swap(P_SHARE); break;
    case A_OTA: if (g == 2) { if (!vm.sos) bye(BYE_RESTART); break; } if (g == 0) { tried_update_ = true; if (page() == P_HOLD) swap(P_UPDATE); } cmd(CMD_OTA, g); break;
    case A_SAVER: s.saver = true; save(s); home(); break;
    case A_SLEEP: if (!vm.sos) bye(BYE_OFF); break;
    case A_COMING: cmd(CMD_COMING, to); { Friend* f = vm.find_friend(to); if (f) f->sos_put_aside = true; } open(P_PERSON, to); break;
    case A_PUT_ASIDE: { Friend* f = vm.find_friend(to); if (f) f->sos_put_aside = true; break; }
    case A_SOS_AGAIN: if (g) { sos_over_ = false; cmd(CMD_SOS, 1); } else { sos_over_ = false; home(); } break;
    case A_LOG_OFF: s.logging = false; save(s); home(); break;
    case A_MESH_ON: s.mesh = true; save(s); break;
    default: break;
  }
  t_used_ = now;
}
void Ui::act_item(int i, uint32_t now, int x) { if (i < 0 || i >= view.n) return; Item t = view.it[i]; act(t.act, t.arg, now, x); }

// ---------------------------------------------------------------- buttons
static bool overlay_layout(uint8_t l) { return l == L_SOSOVER || l == L_SOSFRIEND; }
void Ui::keys(const Event& e, uint32_t now) {
  uint16_t was = keys_; keys_ = e.u.key.keys; bool lock = keys_ & KEY_LOCK;
  if (lock != locked_) { locked_ = lock; if (lock) { ban_.on = false; if (!vm.sos) { asleep_ = true; t_slept_ = now; } t_locked_note_ = now; } else { wake(now); } }
  if (e.u.key.pressed & KEY_SOS) { t_sos_press_ = now; t_used_ = now; }
  if (locked_) { if (e.u.key.pressed & ~(KEY_LOCK | KEY_SOS)) t_locked_note_ = now; held_ = 0; return; }
  (void)was; uint16_t down = e.u.key.pressed & (uint16_t)~(KEY_LOCK | KEY_SOS), up = e.u.key.released;
  if (down) {
    bool slept = asleep_; wake(now); buzz(HAP_CLICK); if (slept) { held_ = 0; return; } // the first press only wakes it
    t_nap_ = 0; held_ = down; t_press_ = now; t_rep_ = now + 400;
    if (down & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) press(down, now);
  }
  if (held_ && (up & held_ & (KEY_A | KEY_B | KEY_SIDE))) { uint16_t k = held_; held_ = 0; press(k, now); }
  else if (up & held_) held_ = 0;
}
void Ui::repeat(uint32_t now) {
  if (!held_) return;
  if (held_ & (KEY_A | KEY_B)) { if (now - t_press_ >= HOLD_MS) { uint16_t k = held_; held_ = 0; hold(k, now); } }
  else if ((held_ & (KEY_UP | KEY_DOWN)) && now >= t_rep_) { t_rep_ = now + 130; press(held_, now); }
}
void Ui::hold(uint16_t k, uint32_t now) {
  t_used_ = now; if (vm.sos || page() == P_BYE || overlay_layout(view.layout) || !vm.s.setup_done) return;
  buzz(HAP_DOUBLE); if (k & KEY_B) { if (page() == P_FIND) cmd(CMD_FIND, 0); home(); return; }
  int t = -1; const Item* i = view.sel < view.n ? &view.it[view.sel] : nullptr;
  if (page() == P_TOOLS) t = view.sel; else if (page() == P_HOME && i && i->act == A_OPEN) t = tool_of((uint8_t)(i->arg & 0xFF)); else t = tool_of(page());
  if (t >= 0) open(P_HOLD, t);
}
void Ui::press(uint16_t k, uint32_t now) {
  t_used_ = now;
  if (vm.sos) { if (k & KEY_A) { vm.muted = !vm.muted; cmd(CMD_SIREN_MUTE, vm.muted); } return; }
  if (overlay_layout(view.layout)) {
    if (k & (KEY_UP | KEY_DOWN)) osel_ = (uint8_t)(view.n > 1 ? !osel_ : 0); else if (k & KEY_A) act_item(osel_, now);
    else if (k & (KEY_B | KEY_SIDE)) { if (view.layout == L_SOSOVER) act(A_SOS_AGAIN, 0, now); else act(A_PUT_ASIDE, (int32_t)view.age, now); }
    return;
  }
  if (!ready_ || page() == P_BYE) return;
  if (ban_.on && now >= ban_.t_a) { if (k & KEY_A) { ban_.on = false; act(A_OPEN, open_arg(ban_.page, ban_.arg), now); return; } if (k & KEY_B) { ban_.on = false; miss(ban_.icon, ban_.big, ban_.small, ban_.page, ban_.arg, now); return; } }
  if (k & KEY_A) { act_item(view.sel, now); return; }
  if (!vm.s.setup_done) { if (k & (KEY_UP | KEY_DOWN)) sideways(k & KEY_UP ? -2 : 2, now); return; }
  if (k & KEY_B) { back(); return; }
  if (k & KEY_SIDE) { if (page() == P_HOME) open(P_QUICK); else home(); return; }
  if (k & (KEY_UP | KEY_DOWN)) sideways(k & KEY_UP ? -2 : 2, now);
  else sideways(k & KEY_LEFT ? -1 : 1, now);
}
// d: -2 up, 2 down, -1 left, 1 right. Moves the lit item, a value, or to the next screen of the tool.
void Ui::sideways(int d, uint32_t now) {
  Place& p = st_[top_]; int s = view.sel, n = view.n; bool ver = abs(d) == 2; int dir = d < 0 ? -1 : 1; (void)now;
  auto set = [&](int k) { p.sel = (int16_t)k; p.key = k >= 0 && k < view.n ? view.it[k].key : 0; };
  if (page() == P_HOME) { if (!ver) return; if (!lit_ && face_ == FACE_HOIST) { lit_ = true; set(d < 0 ? n - 1 : 0); return; } lit_ = true; set((s + dir + n) % (n ? n : 1)); return; }
  if (view.layout == L_TORCH) { if (ver) { int t = torch_ - dir * 10; torch_ = (uint8_t)(t < 10 ? 10 : t > 100 ? 100 : t); } else set(s ? 0 : 1); return; }
  if (view.layout == L_FACES) { if (ver) set(s + dir < 0 ? 0 : s + dir >= n ? n - 1 : s + dir); else { p.arg = (view.pick + (dir > 0 ? 1 : FACE_COUNT - 1)) % FACE_COUNT + 1; set(0); } return; }
  if (face_ == FACE_SENTENCE && (view.layout == L_TILES || view.layout == L_NAMES || (view.layout == L_QUICK && (ver || s != 8)))) { int k = s + dir; if (k >= 0 && k < n) set(k); return; } // words follow each other
  if (view.layout == L_TILES || view.layout == L_NAMES) { int c = view.layout == L_TILES && face_ != FACE_TRACES ? 3 : 2, k = ver ? s + dir * c : s + dir; if (k >= 0 && k < n) set(k); return; }
  if (view.layout == L_QUICK) { // 8 switches in rows of 4 (Hoist) or 2, the brightness bar, 2 + 2 buttons
    int c = face_ == FACE_HOIST ? 4 : 2; if (ver) { int k = s < 8 ? (dir > 0 ? (s + c < 8 ? s + c : 8) : s >= c ? s - c : s) : s == 8 ? (dir > 0 ? 9 : 8 - c) : s < 11 ? (dir > 0 ? s + 2 : 8) : (dir > 0 ? s : s - 2); set(k); }
    else if (s == 8) { Settings q = vm.s; int b = q.brightness / 10 + dir; q.brightness = (uint8_t)((b < 1 ? 1 : b > 10 ? 10 : b) * 10); save(q); } else { int k = s + dir; if (k >= 0 && k < n && !(s == 7 && dir > 0) && !(s == 9 && dir < 0)) set(k); }
    return;
  }
  if (!ver && s < n) {
    const Item& i = view.it[s];
    if (view.layout == L_ROWS && i.act == A_STEP) { Settings q = vm.s; if (step_setting(q, (uint8_t)i.arg, dir)) save(q); return; }
    if (view.layout == L_FLAGS) { Settings q = vm.s; int f = i.arg & 3; do { q.flags[f] = (uint8_t)((q.flags[f] + (dir > 0 ? 1 : FL_COUNT - 1)) % FL_COUNT); } while (q.flags[f] == q.flags[(f + 1) % 3] || q.flags[f] == q.flags[(f + 2) % 3]); save(q); return; }
    int b = view.body_items(); if (i.foot && n - b == 2) { int k = s + dir; if (k >= b && k < n) { set(k); return; } }
    int32_t to = dir < 0 ? view.left : view.right_page; if (to >= 0) swap((uint8_t)to); return;
  }
  if (!ver) { int32_t to = dir < 0 ? view.left : view.right_page; if (to >= 0) swap((uint8_t)to); return; }
  if (n) { int k = s + dir; if (k < 0) k = 0; if (k >= n) k = n - 1; set(k); }
}

// ---------------------------------------------------------------- touch
void Ui::touch(int x, int y, bool down, uint32_t now) {
  if (top_ < 0) return; // not started yet
  if (down && !fin_.down) { fin_ = {true, false, false, x, y, x, y, y, now}; if (locked_) { t_locked_note_ = now; fin_.eaten = true; } else if (asleep_) { wake(now); fin_.eaten = true; } t_used_ = now; t_nap_ = 0; return; }
  if (down) {
    fin_.x = x; fin_.y = y; t_used_ = locked_ ? t_used_ : now; if (abs(x - fin_.x0) > 14 || abs(y - fin_.y0) > 14) fin_.moved = true;
    if (fin_.eaten || !fin_.moved || vm.sos || fin_.y0 < 60 || fin_.y0 > H - 60 || fin_.x0 < 24 || !ready_ || page() == P_BYE || overlay_layout(view.layout)) return;
    if (view.layout == L_TORCH) { int t = torch_ + (fin_.yref - y) / 3; if (abs(fin_.yref - y) >= 3) { torch_ = (uint8_t)(t < 10 ? 10 : t > 100 ? 100 : t); fin_.yref = y; } return; }
    if (view.layout == L_QUICK) { if (fin_.moved) for (int i = 0; i < hits_.n; i++) { const Hit& h = hits_.h[i]; if (h.item == 8 && h.r.w > 300 && fin_.y0 >= h.r.y && fin_.y0 < h.r.y + h.r.h) act(A_STEP, S_BRIGHT, now, x); } return; }
    while (abs(y - fin_.yref) >= 52) { int dir = y < fin_.yref ? 1 : -1; fin_.yref -= dir * 52; if ((page() != P_HOME || face_ != FACE_HOIST) && view.layout != L_TILES && view.layout != L_ROWS && view.layout != L_SAY) { sideways(dir * 2, now); compose(now); } }
    return;
  }
  if (!fin_.down) return;
  fin_.down = false; if (fin_.eaten) return; int dx = fin_.x - fin_.x0, dy = fin_.y - fin_.y0;
  if (vm.sos) { if (!fin_.moved && fin_.y0 > 380 && fin_.x0 > 230) press(KEY_A, now); return; }
  if (!ready_ || (page() == P_BYE && !overlay_layout(view.layout))) return;
  if (fin_.moved) {
    if (overlay_layout(view.layout) || !vm.s.setup_done) return;
    if (ban_.on && dy < -20 && fin_.y0 < 130) { ban_.on = false; miss(ban_.icon, ban_.big, ban_.small, ban_.page, ban_.arg, now); return; }
    if (fin_.y0 < 60 && dy > 60) { if (page() != P_QUICK) open(P_QUICK); } else if (fin_.y0 > H - 60 && dy < -60) home(); else if (fin_.x0 < 24 && dx > 60) back();
    return;
  }
  for (int i = hits_.n - 1; i >= 0; i--) {
    const Hit& h = hits_.h[i]; if (x < h.r.x || y < h.r.y || x >= h.r.x + h.r.w || y >= h.r.y + h.r.h) continue;
    buzz(HAP_CLICK);
    if (h.item >= 0) { if (overlay_layout(view.layout)) osel_ = (uint8_t)h.item; else { st_[top_].sel = h.item; st_[top_].key = h.item < view.n ? view.it[h.item].key : 0; } act_item(h.item, now, view.layout == L_QUICK && h.r.w > 300 ? x : -1); }
    else if (h.item == HIT_PREV || h.item == HIT_NEXT) sideways((h.item == HIT_PREV ? -1 : 1) * (page() == P_HOME ? 2 : 1), now);
    else if (h.item == HIT_BACK) back(); else if (h.item == HIT_TOOLS) open(P_TOOLS); else if (h.item == HIT_QUICK) open(P_QUICK);
    else if (h.item == HIT_BANNER) { ban_.on = false; act(A_OPEN, open_arg(ban_.page, ban_.arg), now); } else if (h.item == HIT_LEAVE) press(KEY_B, now);
    return;
  }
}

// ---------------------------------------------------------------- what is on the screen now
void Ui::overlay(uint32_t now) { // SOS, start-up and the dim clock sit above everything else
  View& o = view; char b[24]; bool holding = (keys_ & KEY_SOS) && now - t_sos_press_ >= 250 && now - t_sos_press_ < 2300;
  if (holding && !(vm.sos != sos_from_)) {
    o.reset(L_SOSHOLD); float f = (float)(now - t_sos_press_) / 2000.0f; o.level = f > 1 ? 1 : f; bool stop = vm.sos; put(o.big, "%s", stop ? "Keep holding to stop" : f < 0.55f ? "Keep holding" : "Keep holding for 1 more second"); put(o.small, "%s", stop ? "Let go to keep sending" : "Let go to cancel"); return;
  }
  if (vm.sos) {
    o.reset(L_SOS); o.age = still ? 60000 : now - vm.t_sos; int who = -1, com = -1; for (int i = 0; i < vm.n_heard; i++) { who = i; if (vm.coming[i]) com = i; } if (com >= 0) who = com;
    put(o.hint, "%s", "Hold SOS 2 s to stop"); put(o.right, "%s", vm.muted ? "A: sound" : "A: mute"); if (!vm.s.siren) o.right[0] = 0;
    if (!vm.lora.ok) { put(o.big, "%s", "The radio is not answering"); put(o.body, "%s", "Nobody gets this yet. Trying again every 5 seconds. Make noise and light."); return; }
    if (who >= 0) {
      o.pick = 1; const char* n = vm.who(vm.heard[who]); const Friend* f = vm.find_friend(vm.heard[who]); char d[16]; put(o.big, com >= 0 ? "%s is coming" : "Reached %s", n);
      size_t k = 0; if (f && f->has_pos && vm.have_pos) k = (size_t)snprintf(o.body, sizeof o.body, "%s away. ", fmt_dist(vm, vm.dist_to(f->lat, f->lon), d, sizeof d)); snprintf(o.body + k, sizeof o.body - k, com >= 0 ? "Stay where you are if you can." : "It shows on their screen now. Stay where you are if you can.");
      put(o.small, vm.n_heard > 1 ? "%d devices got it. Still sending" : "Still sending every 20 seconds", vm.n_heard); return;
    }
    if (vm.gps()) { put(o.big, "%s", "Sending your position every 20 seconds"); put(o.body, "Nobody has answered yet\n%.4f, %.4f", vm.lat, vm.lon); }
    else if (vm.have_pos) { put(o.big, "%s", "Sending your last known place"); if (vm.t_fix) put(o.body, "From %s. No GPS now. Go to open sky if you can. It updates by itself.", fmt_clock(vm, vm.t_fix, b, sizeof b)); else put(o.body, "%s", "From before it was switched on. Go to open sky if you can. It updates by itself."); }
    else { put(o.big, "%s", "Sending, but without a place"); put(o.body, "%s", "GPS has not found you yet. Go to open sky if you can. It adds your place by itself."); }
    return;
  }
  if (sos_over_) { o.reset(L_SOSOVER); o.age = still ? 60000 : now - t_over_; put(o.big, "%s", "Stopped"); put(o.body, "%s", "Everyone in range is being told you are OK."); o.add("Done", A_SOS_AGAIN, 0); o.add("I still need help", A_SOS_AGAIN, 1); o.sel = osel_ < o.n ? osel_ : 0; return; }
  if (const Friend* f = vm.friend_sos(false)) {
    o.reset(L_SOSFRIEND); char d[16]; const char* n = vm.who(f->id); put(o.big, "%s needs help", n); o.age = f->id; // age carries the friend here
    if (f->has_pos && vm.have_pos) { float g = vm.bearing_to(f->lat, f->lon); put(o.num, "%s", fmt_dist(vm, vm.dist_to(f->lat, f->lon), d, sizeof d)); put(o.small, "%s, %s", wind_word(g), f->live || f->pos_age_known ? fmt_ago(now, f->t_pos, d, sizeof d) : "some time ago"); o.aimed = true; o.deg = vm.moving() ? g - vm.heading : g; put(o.hint, "%s", vm.moving() ? "" : "North is up"); }
    else if (f->has_pos) { put(o.num, "%.4f", f->lat); put(o.small, "%.4f", f->lon); } else { put(o.num, "%s", "No place"); put(o.small, "%s", "Their GPS has not found them"); }
    if (locked_) put(o.body, "%s", "Unlock to answer"); else { if (f->has_pos) { put(d, "%s", ""); char t[34]; put(t, "Take me to %s", n); o.add(t, A_GO_FRIEND, f->id); } char t[34]; put(t, "Tell %s I'm coming", n); o.add(t, A_COMING, f->id); }
    if (olayout_ != L_SOSFRIEND) osel_ = 0;
    o.sel = osel_ < o.n ? osel_ : 0; return;
  }
  if (!ready_ || now - t_boot_ < 1500) { if (!ready_ && now - t_boot_ < 400) { o.reset(L_BLANK); return; } o.reset(L_BOOT); o.age = now - t_boot_; put(o.big, "%s", "SignalOS"); put(o.small, "%s", "for Signal Scout"); return; } // which face to wear is not known at once
  if (!asleep_) return;
  if (!vm.s.aod && !(locked_ && now - t_locked_note_ < 4000)) { o.reset(L_BLANK); return; }
  Ctx c{vm, missed_, n_missed_, torch_, torch_red_, tried_update_, 255, 0, share_code_, face_, 0, "", 0}; o.reset(L_DIM); fmt_clock(vm, now, o.num, sizeof o.num); fmt_date(vm, o.small, sizeof o.small); if (vm.have_power && vm.power.gauge_ok) put(o.right, "%d%%", (int)lroundf(vm.power.pct));
  if (locked_ && now - t_locked_note_ < 4000) o.tone = 1; else if (vm.power.usb) { o.tone = 2; o.level = vm.power.pct / 100; put(o.big, "%s", vm.power.charging ? "Charging" : vm.power.pct > 95 ? "Full" : "Plugged in"); } else home_flags(c, o);
  o.pick = (uint8_t)((now / 120000) % 4); // moves a little every two minutes, so nothing burns in
}
void Ui::compose(uint32_t now) {
  if (top_ < 0) home();
  Place& p = st_[top_]; Ctx c{vm, missed_, n_missed_, torch_, torch_red_, tried_update_, top_ > 0 ? st_[top_ - 1].page : (uint8_t)P_HOME, p.opened, share_code_, face_, there_took_, "", there_m_}; put(c.there, "%s", there_);
  View& o = view; build(p.page, p.arg, c, o);
  // the lit item: keep it on the same thing when the list changes, start fresh when the screen changes kind
  if (p.layout != o.layout) { p.layout = o.layout; if (p.sel >= o.n || p.key == 0) p.sel = p.sel < o.n && p.sel >= 0 && o.layout != L_CHAT ? p.sel : (int16_t)-1; }
  if (p.sel < 0) { p.sel = o.layout == L_CHAT ? (int16_t)o.body_items() : o.layout == L_WHERE ? 1 : o.layout == L_NAMES ? 0 : 0; p.key = p.sel < o.n ? o.it[p.sel].key : 0; }
  if (p.key && (p.sel >= o.n || o.it[p.sel].key != p.key)) { int k = -1; for (int i = 0; i < o.n; i++) if (o.it[i].key == p.key) k = i; if (k >= 0) p.sel = (int16_t)k; else p.key = p.sel < o.n ? o.it[p.sel].key : 0; }
  if (p.sel >= o.n) p.sel = o.n ? (int16_t)(o.n - 1) : 0;
  o.sel = (uint8_t)p.sel; o.lit = p.page != P_HOME || lit_; o.age = still ? 60000 : now - p.opened; o.page = p.page;
  if (o.layout == L_BYE && still) o.age = 0;
  if (o.layout == L_FACES) { build(P_HOME, 0, c, home_view_); home_view_.age = 60000; }
  if (o.layout == L_GO) o.deg = ease(0, o.deg, 6, true);
  if (o.layout == L_SWEEP) o.level = ease(1, o.level, 9);
  if (o.layout == L_LEVEL) { o.level = ease(1, o.level, 14); o.level2 = ease(2, o.level2, 14); }
  if (o.layout == L_AIR && o.n) for (int i = 0; i < 4 && i < o.body_items(); i++) { int k = o.sel < o.body_items() ? o.sel + i : i; if (k < o.body_items()) o.it[k].level = ease(1 + i, o.it[k].level, 7); }
  if (ban_.on) { o.ban.on = true; put(o.ban.big, "%s", ban_.big); put(o.ban.small, "%s", ban_.small); o.ban.icon = ban_.icon; o.ban.tone = ban_.tone; float f = still ? 1 : (float)(now - ban_.t) / 350.0f; o.ban.slide = f > 1 ? 1 : f; }
  overlay(now); olayout_ = o.layout;
}
void Ui::tick(uint32_t now) {
  now_ = now; vm.now = now; if (!t_boot_) { t_boot_ = now ? now : 1; t_used_ = now; top_ = -1; home(); }
  if (!(keys_ & KEY_SOS)) sos_from_ = vm.sos;
  Event e; while (bus_.events.pop(e)) event(e, now);
  repeat(now); rules(now);
  uint32_t every = asleep_ && !vm.sos && !(keys_ & KEY_SOS) && !(locked_ && now - t_locked_note_ < 4500) ? 500 : 33;
  if (t_draw_ && now - t_draw_ < every) { device(now); return; }
  t_draw_ = now; compose(now); device(now);
  List& l = screen_.begin(); hits_.n = 0; face::P q{l, hits_, view, vm, &home_view_}; draw_face(face_, q); screen_.end();
}
}}
