// Desktop simulator.
//   sim                    interactive window (build with -DSS_SDL)
//   sim --shots <dir>      forces every state the device can be in and writes one PNG each
// Keys: arrows = D-pad, Z = A, X = B, H = side button, S = SOS (hold), L = lock switch; mouse = touch.
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <memory>
#include <vector>
#include "sim.h"
#include "face.h"
#include <math.h>
#include <strings.h>
#ifdef SS_SDL
#include <SDL2/SDL.h>
#endif
using namespace ss; using namespace ss::os;

// Minimal PNG writer (stored deflate blocks, no compression library needed).
static uint32_t crc_tab[256];
static uint32_t crc32(uint32_t c, const uint8_t* p, size_t n) {
  if (!crc_tab[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t k = i; for (int j = 0; j < 8; j++) k = (k & 1) ? 0xEDB88320u ^ (k >> 1) : k >> 1; crc_tab[i] = k; }
  c = ~c; for (size_t i = 0; i < n; i++) c = crc_tab[(c ^ p[i]) & 0xFF] ^ (c >> 8); return ~c;
}
static void chunk(FILE* f, const char* type, const std::vector<uint8_t>& d) {
  uint8_t len[4] = {(uint8_t)(d.size() >> 24), (uint8_t)(d.size() >> 16), (uint8_t)(d.size() >> 8), (uint8_t)d.size()};
  fwrite(len, 1, 4, f); fwrite(type, 1, 4, f); if (!d.empty()) fwrite(d.data(), 1, d.size(), f);
  uint32_t c = crc32(0, (const uint8_t*)type, 4); if (!d.empty()) c = crc32(c, d.data(), d.size());
  uint8_t cb[4] = {(uint8_t)(c >> 24), (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c}; fwrite(cb, 1, 4, f);
}
static bool write_png(const std::string& path, const uint16_t* fb) {
  const int w = gfx::W, h = gfx::H; std::vector<uint8_t> raw; raw.reserve((size_t)h * (w * 3 + 1));
  for (int y = 0; y < h; y++) {
    raw.push_back(0);
    for (int x = 0; x < w; x++) { uint16_t p = fb[y * w + x]; uint8_t r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
      raw.push_back((uint8_t)((r << 3) | (r >> 2))); raw.push_back((uint8_t)((g << 2) | (g >> 4))); raw.push_back((uint8_t)((b << 3) | (b >> 2))); }
  }
  std::vector<uint8_t> z = {0x78, 0x01}; uint32_t a = 1, b2 = 0; size_t pos = 0;
  while (pos < raw.size()) {
    size_t n = raw.size() - pos; if (n > 65535) n = 65535; bool last = pos + n == raw.size();
    z.push_back(last ? 1 : 0); z.push_back((uint8_t)n); z.push_back((uint8_t)(n >> 8)); z.push_back((uint8_t)~n); z.push_back((uint8_t)(~n >> 8));
    for (size_t i = 0; i < n; i++) { uint8_t v = raw[pos + i]; z.push_back(v); a = (a + v) % 65521; b2 = (b2 + a) % 65521; }
    pos += n;
  }
  uint32_t ad = (b2 << 16) | a; z.push_back((uint8_t)(ad >> 24)); z.push_back((uint8_t)(ad >> 16)); z.push_back((uint8_t)(ad >> 8)); z.push_back((uint8_t)ad);
  FILE* f = fopen(path.c_str(), "wb"); if (!f) return false;
  fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
  std::vector<uint8_t> ih = {(uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t)w, (uint8_t)(h >> 24), (uint8_t)(h >> 16), (uint8_t)(h >> 8), (uint8_t)h, 8, 2, 0, 0, 0};
  chunk(f, "IHDR", ih); chunk(f, "IDAT", z); chunk(f, "IEND", {}); fclose(f); return true;
}

// ---------------------------------------------------------------- every state
static const char* dir; static int bad = 0, made = 0; static const char* only = nullptr; static int wear = -1; // wear: draw everything in this face
using Fn = std::function<void(Sim&)>;
// Prepares a used device, runs the story, takes the picture. `expect` names the page it must end on.
static void scene(const char* name, int expect, const Fn& before, const Fn& story) {
  if (only && !strstr(name, only)) return;
  auto s = std::make_unique<Sim>(); s->used(); s->pressure(); if (before) before(*s);
  if (wear >= 0 && !s->rig.flash.data.count("settings")) s->rig.flash.data["settings"] = "setup_done=0\n";
  if (wear >= 0) s->rig.flash.data["settings"] += "\nface=" + std::to_string(wear) + "\n";
  s->step(9000); if (story) story(*s);
  s->ui.still = true; s->step(120); made++;
  if (expect >= 0 && s->ui.page() != expect) { fprintf(stderr, "%s: on page %d, expected %d\n", name, s->ui.page(), expect); bad++; }
  const gfx::List& l = s->ui.screen().shown(); auto fault = [&](const char* what, const char* t) { fprintf(stderr, "%s: %s %s\n", name, what, t); bad++; };
  if (getenv("SS_CUT")) for (int i = 0; i < l.size(); i++) if (l.op(i).type == gfx::OP_TEXT && strstr(l.str(l.op(i)), "\u2026")) printf("%s: cut: %s\n", name, l.str(l.op(i))); // words that did not fit
  if (l.full()) fault("drawing list is full", "");
  for (int i = 0; i < l.size(); i++) { const gfx::Op& o = l.op(i); if (o.type != gfx::OP_TEXT) continue; float w = gfx::text_width(o.text.font, o.text.size, l.str(o)); if (o.text.size < 17 && s->ui.view.layout != L_FACES) fault("text under 17 px:", l.str(o)); if (o.text.x < 0 || o.text.x + w > gfx::W + 0.5f || o.text.base > gfx::H - 3) fault("text off the edge:", l.str(o)); }
  const View& o = s->ui.view; if (o.n && o.sel < o.n && o.it[o.sel].act != A_NONE && !s->ui.banner() && o.layout != L_DIM) { bool there = false; for (int i = 0; i < s->ui.hits().n; i++) there |= s->ui.hits().h[i].item == o.sel; if (!there) fault("the lit item is not on the screen:", o.it[o.sel].big); }
  if (!s->ui.banner() && s->ui.view.layout != L_FACES) for (int i = 0; i < l.size(); i++) for (int j = 0; j < i; j++) { // words on top of words
    const gfx::Op &a = l.op(i), &b = l.op(j); if (a.type != gfx::OP_TEXT || b.type != gfx::OP_TEXT) continue;
    auto wide = [&](const gfx::Op& o) { return gfx::text_width(o.text.font, o.text.size, l.str(o)); }; float x = fminf(a.text.x + wide(a), b.text.x + wide(b)) - fmaxf(a.text.x, b.text.x), y = fminf(a.text.base + a.text.size * .1f, b.text.base + b.text.size * .1f) - fmaxf(a.text.base - a.text.size * .7f, b.text.base - b.text.size * .7f);
    if (x > 2 && y > 2) fault("words overlap:", (std::string(l.str(a)) + " / " + l.str(b)).c_str()); }
  for (int i = 0; i < s->ui.hits().n; i++) { const auto& h = s->ui.hits().h[i]; if (h.r.w < 44 || (h.r.h < 44 && h.item != HIT_QUICK)) { char b[60]; snprintf(b, sizeof b, "item %d, %d x %d", h.item, h.r.w, h.r.h); fault("touch area under 44 px:", b); } }
  if (!write_png(std::string(dir) + "/" + name + ".png", s->panel.fb)) bad++;
}
static void sams(Sim& s) { s.at(0xB7C4, 53.53765, -113.52907); s.at(0x3A10, 53.4966, -113.5300, 1, 0, 51); s.heard(0x7C21, mesh::HELLO, (const uint8_t*)"\x30", 1); s.skip(13 * 60000); s.press(KEY_SIDE); s.ui.vm.n_msg = 0; }
static void online(Sim& s) { Settings q = s.svc.shared.settings; q.wifi = true; Cmd c(CMD_SET_SETTINGS); c.settings = q; s.bus.cmds.push(c); s.until([&] { return s.ui.vm.have_wx; }); s.step(500); }
static void set(Sim& s, const std::function<void(Settings&)>& f) { Cmd c(CMD_SET_SETTINGS); c.settings = s.svc.shared.settings; f(c.settings); s.bus.cmds.push(c); s.step(100); }
static void calm(Sim& s) { s.step(4500); s.press(KEY_SIDE); if (s.ui.page() != P_HOME) s.press(KEY_SIDE); }
static void open(Sim& s, uint8_t p, int32_t a = 0, uint32_t ms = 400) { s.ui.open(p, a); s.step(ms); }

static void item(Sim& s, int i) { const Hits& h = s.ui.hits(); for (int k = 0; k < h.n; k++) if (h.h[k].item == i) { s.tap(h.h[k].r.x + h.h[k].r.w / 2, h.h[k].r.y + h.h[k].r.h / 2); s.step(400); return; } } // taps the item, wherever this face puts it

static int shots() {
  Fn none; auto uses = [](int u) { return [u](Sim& s) { char b[80]; snprintf(b, sizeof b, "use=%d\nflag0=%d\nflag1=%d\nflag2=%d\n", u, USE_FLAGS[u][0], USE_FLAGS[u][1], USE_FLAGS[u][2]); s.used(b); }; };
  // start-up
  scene("001_boot", -1, [](Sim& s) { s.rig.flash.data.clear(); }, nullptr);
  { auto s = std::make_unique<Sim>(); s->used(); if (wear >= 0) s->rig.flash.data["settings"] += "\nface=" + std::to_string(wear) + "\n"; s->step(1100); s->ui.still = true; if (!only) { write_png(std::string(dir) + "/001_boot.png", s->panel.fb); } }
  scene("002_first_use", P_USE, [](Sim& s) { s.rig.flash.data.clear(); }, nullptr);
  scene("0025_first_face", P_FACE, [](Sim& s) { s.rig.flash.data.clear(); }, [](Sim& s) { s.press(KEY_A); });
  scene("003_home_new", P_HOME, [](Sim& s) { s.rig.flash.data.clear(); s.rig.gnss.silent = true; s.svc.house.plog = wx::PressureLog(); }, [](Sim& s) { s.press(KEY_A); s.press(KEY_A); });
  // Home
  scene("010_home_everyday", P_HOME, none, [](Sim& s) { sams(s); online(s); calm(s); });
  scene("011_home_message", P_HOME, none, [](Sim& s) { sams(s); online(s); calm(s); s.text(0xB7C4, "Camp is at waypoint 2"); s.press(KEY_DOWN); s.press(KEY_A); s.press(KEY_DOWN); });
  scene("012_home_wifi", P_HOME, uses(USE_WIFI), [](Sim& s) { set(s, [](Settings& q) { q.logging = true; }); s.step(5000); });
  scene("013_home_outdoors", P_HOME, uses(USE_OUTDOORS), [](Sim& s) { sams(s); online(s); calm(s); });
  scene("014_home_signals", P_HOME, uses(USE_SIGNALS), [](Sim& s) { s.step(5000); open(s, P_SWEEP, 0, 12500); s.until([&] { return s.ui.vm.rf.state == corr::UNEXPLAINED; }); s.press(KEY_SIDE); s.rig.ble.extra = true; s.skip(31000); s.step(9000); s.press(KEY_B); });
  scene("015_home_running", P_HOME, none, [](Sim& s) { set(s, [](Settings& q) { q.logging = true; }); s.bus.cmds.push(Cmd(CMD_HOTSPOT, 1)); s.ui.vm.go_place(0); s.walking = true; s.step(3000); s.text(0xB7C4, "On my way"); s.press(KEY_B); });
  scene("016_home_download", P_HOME, none, [](Sim& s) { online(s); s.until([&] { return s.ui.vm.ota.state == OTA_AVAILABLE; }); calm(s); open(s, P_UPDATE); s.press(KEY_A, 4000); s.press(KEY_SIDE); });
  scene("017_home_low_battery", P_HOME, none, [](Sim& s) { s.rig.gauge.soc = 18; s.step(2500); s.press(KEY_DOWN); s.press(KEY_A); });
  scene("018_home_lit", P_HOME, none, [](Sim& s) { sams(s); s.press(KEY_DOWN); s.press(KEY_DOWN); });
  // around
  scene("020_dim", P_HOME, none, [](Sim& s) { sams(s); online(s); calm(s); s.text(0xB7C4, "Camp?"); s.press(KEY_B); s.step(241000); });
  scene("021_locked", -1, none, [](Sim& s) { s.rig.buttons.mask = KEY_LOCK; s.step(300); s.press(KEY_A, 100); });
  scene("022_charging", -1, none, [](Sim& s) { s.rig.charger.chg = s.rig.charger.usb = true; s.step(242000); });
  scene("023_alert", P_ALERT, none, [](Sim& s) { sams(s); s.text(0xB7C4, "Camp is at waypoint 2"); s.step(500); });
  scene("024_banner", P_AIR, none, [](Sim& s) { open(s, P_AIR, 0, 4000); s.text(0xB7C4, "Camp is at waypoint 2"); s.step(600); });
  scene("025_missed", P_MISSED, none, [](Sim& s) { online(s); s.until([&] { return s.ui.vm.ota.state == OTA_AVAILABLE; }); s.step(5000); open(s, P_TORCH); s.text(0xB7C4, "Camp is at waypoint 2"); s.press(KEY_B); open(s, P_MISSED); });
  scene("026_missed_none", P_MISSED, none, [](Sim& s) { open(s, P_MISSED); });
  scene("027_quick", P_QUICK, none, [](Sim& s) { s.press(KEY_SIDE); });
  scene("028_tools", P_TOOLS, none, [](Sim& s) { s.tap(100, 50); s.press(KEY_DOWN); });
  scene("029_shortcuts", P_HOLD, none, [](Sim& s) { s.tap(100, 50); s.press(KEY_DOWN); s.hold(KEY_A, 800); });
  scene("030_flags", P_FLAGS, none, [](Sim& s) { open(s, P_FLAGS); });
  // Wi-Fi and Bluetooth
  scene("040_air_looking", P_AIR, none, [](Sim& s) { open(s, P_AIR, 0, 500); });
  scene("041_air", P_AIR, none, [](Sim& s) { open(s, P_AIR, 0, 6000); });
  scene("042_air_scrolled", P_AIR, none, [](Sim& s) { open(s, P_AIR, 0, 4000); for (int i = 0; i < 7; i++) s.press(KEY_DOWN); });
  scene("043_air_none", P_AIR, [](Sim& s) { s.rig.wifi.aps.clear(); }, [](Sim& s) { open(s, P_AIR, 0, 3000); });
  scene("044_network", P_NET, none, [](Sim& s) { open(s, P_AIR, 0, 50000); s.press(KEY_A); });
  scene("045_channels", P_CHAN, none, [](Sim& s) { open(s, P_AIR, 0, 4000); s.press(KEY_RIGHT); });
  scene("046_bluetooth", P_BT, none, [](Sim& s) { open(s, P_BT, 0, 9000); s.rig.ble.extra = true; s.step(9000); });
  scene("047_bluetooth_none", P_BT, [](Sim& s) { s.rig.ble.count = 0; }, [](Sim& s) { open(s, P_BT, 0, 6000); });
  scene("048_device", P_BLE, none, [](Sim& s) { open(s, P_BT, 0, 9000); s.rig.ble.extra = true; s.step(40000); s.press(KEY_A); });
  scene("049_find", P_FIND, none, [](Sim& s) { open(s, P_BT, 0, 9000); s.press(KEY_A); s.press(KEY_A); s.step(30000); });
  scene("050_find_lost", P_FIND, none, [](Sim& s) { open(s, P_BT, 0, 9000); s.press(KEY_DOWN); s.press(KEY_A); s.press(KEY_A); s.step(12000); s.rig.ble.count = 0; s.step(12000); });
  // Sweep
  scene("060_sweep_no_sled", P_SWEEP, [](Sim& s) { s.rig.sled.attached = false; }, [](Sim& s) { open(s, P_SWEEP); });
  scene("061_sweep_waking", P_SWEEP, none, [](Sim& s) { s.rig.sled.silent = true; open(s, P_SWEEP); });
  scene("0615_sweep_comparing", P_SWEEP, none, [](Sim& s) { open(s, P_SWEEP, 0, 900); });
  scene("062_sweep_explained", P_SWEEP, none, [](Sim& s) { open(s, P_SWEEP, 0, 9000); s.until([&] { return s.ui.vm.rf.state == corr::EXPLAINED; }); s.step(500); });
  scene("063_sweep_quiet", P_SWEEP, none, [](Sim& s) { s.rig.sled.low = true; open(s, P_SWEEP, 0, 9000); });
  scene("064_sweep_unexplained", P_SWEEP, none, [](Sim& s) { open(s, P_SWEEP, 0, 9000); s.until([&] { return s.ui.vm.rf.state == corr::UNEXPLAINED; }); s.step(800); });
  // places
  scene("070_where_looking", P_WHERE, [](Sim& s) { s.rig.gnss.ttff_ms = 1u << 30; }, [](Sim& s) { open(s, P_WHERE); });
  scene("071_where", P_WHERE, none, [](Sim& s) { open(s, P_WHERE); });
  scene("072_name", P_NAME, none, [](Sim& s) { open(s, P_WHERE); s.press(KEY_A, 400); });
  scene("073_places", P_PLACES, none, [](Sim& s) { open(s, P_PLACES); });
  scene("074_places_none", P_PLACES, [](Sim& s) { s.rig.flash.data["places"] = ""; }, [](Sim& s) { open(s, P_PLACES); });
  scene("075_place", P_PLACE, none, [](Sim& s) { open(s, P_PLACES); s.press(KEY_A); });
  scene("076_places_full", P_NOSAVE, [](Sim& s) { std::string t; for (int i = 1; i <= 16; i++) t += "Place " + std::to_string(i) + ",53.5" + std::to_string(200 + i * 13) + ",-113.53\n"; s.rig.flash.data["places"] = t; }, [](Sim& s) { open(s, P_QUICK); item(s, 9); });
  scene("077_save_no_gps", P_NOSAVE, [](Sim& s) { s.rig.gnss.silent = true; }, [](Sim& s) { open(s, P_PLACES); for (int i = 0; i < 5; i++) s.press(KEY_DOWN); s.press(KEY_A, 400); });
  scene("0755_place_delete", P_SURE, none, [](Sim& s) { open(s, P_PLACES); s.press(KEY_A); for (int i = 0; i < 3; i++) s.press(KEY_DOWN); s.press(KEY_A); });
  scene("078_places_no_position", P_PLACES, [](Sim& s) { s.rig.gnss.silent = true; s.rig.flash.data.erase("last"); }, [](Sim& s) { open(s, P_PLACES); });
  scene("079_places_sixteen", P_PLACES, [](Sim& s) { std::string t; for (int i = 1; i <= 16; i++) t += "Place " + std::to_string(i) + ",53.5" + std::to_string(200 + i * 13) + ",-113.53\n"; s.rig.flash.data["places"] = t; }, [](Sim& s) { open(s, P_PLACES); for (int i = 0; i < 9; i++) s.press(KEY_DOWN); });
  // going
  auto go = [](Sim& s) { open(s, P_PLACES); s.press(KEY_DOWN); s.press(KEY_A); s.press(KEY_A); };
  scene("080_go_standing", P_GO, none, [go](Sim& s) { go(s); });
  scene("081_go", P_GO, none, [go](Sim& s) { go(s); s.walking = true; s.step(4000); });
  scene("082_go_lost", P_GO, none, [go](Sim& s) { go(s); s.walking = true; s.step(4000); s.rig.gnss.silent = true; s.step(8000); });
  scene("083_arrived", P_THERE, none, [go](Sim& s) { go(s); s.walking = true; s.pace = 6; s.until([&] { return s.ui.page() == P_THERE; }, 400000); });
  // friends
  scene("090_mesh_nobody", P_MESH, [](Sim& s) { s.rig.flash.data["names"] = ""; }, [](Sim& s) { open(s, P_MESH); });
  scene("091_mesh", P_MESH, none, [](Sim& s) { sams(s); s.text(0xB7C4, "At the trailhead, heading up"); s.press(KEY_A); s.press(KEY_A); s.step(3000); s.press(KEY_A); s.skip(400000); s.press(KEY_SIDE); s.text(0xB7C4, "Camp is at waypoint 2"); s.press(KEY_B); open(s, P_MESH); });
  scene("092_mesh_no_messages", P_MESH, none, [](Sim& s) { sams(s); open(s, P_MESH); });
  scene("093_people", P_PEOPLE, none, [](Sim& s) { sams(s); open(s, P_PEOPLE); });
  scene("094_person", P_PERSON, none, [](Sim& s) { sams(s); open(s, P_PERSON, 0xB7C4); });
  scene("095_person_no_place", P_PERSON, none, [](Sim& s) { sams(s); open(s, P_PERSON, 0x7C21); });
  scene("096_reply", P_REPLY, none, [](Sim& s) { sams(s); open(s, P_REPLY, 0xB7C4); });
  scene("097_reply_scrolled", P_REPLY, none, [](Sim& s) { sams(s); open(s, P_REPLY, 0xB7C4); for (int i = 0; i < 9; i++) s.press(KEY_DOWN); });
  scene("098_sending", P_SENT, [](Sim& s) { s.rig.lora.answer = false; }, [](Sim& s) { sams(s); open(s, P_REPLY, 0xB7C4); s.press(KEY_A, 9000); });
  scene("099_delivered", P_SENT, none, [](Sim& s) { sams(s); open(s, P_REPLY, 0xB7C4); s.press(KEY_A, 3000); });
  scene("100_no_answer", P_SENT, [](Sim& s) { s.rig.lora.answer = false; }, [](Sim& s) { sams(s); open(s, P_REPLY, 0xB7C4); s.press(KEY_A, 26000); });
  scene("101_mesh_off", P_MESH, none, [](Sim& s) { set(s, [](Settings& q) { q.mesh = false; }); open(s, P_MESH); });
  scene("102_friend_asks", P_ASKED, none, [](Sim& s) { sams(s); s.heard(0xB7C4, mesh::ASK_POS, nullptr, 0); s.step(400); });
  scene("103_ask_answered", P_PERSON, none, [](Sim& s) { sams(s); open(s, P_PERSON, 0xB7C4); s.press(KEY_DOWN); s.press(KEY_DOWN); s.press(KEY_A, 4000); });
  scene("104_radio_silent", P_MESH, [](Sim& s) { s.rig.lora.fail = true; }, [](Sim& s) { s.step(9000); open(s, P_MESH); s.step(6000); });
  // ask, sky, tools
  scene("110_ask", P_ASK, none, [](Sim& s) { open(s, P_ASK); });
  scene("111_sky", P_SKY, none, [](Sim& s) { online(s); s.step(5000); open(s, P_SKY); });
  scene("112_sky_offline", P_SKY, none, [](Sim& s) { open(s, P_SKY); });
  scene("113_sky_learning", P_SKY, [](Sim& s) { s.svc.house.plog = wx::PressureLog(); }, [](Sim& s) { open(s, P_SKY); });
  scene("114_sky_no_sensor", P_SKY, [](Sim& s) { s.rig.env.ok = false; }, [](Sim& s) { open(s, P_SKY); });
  scene("115_level", P_LEVEL, none, [](Sim& s) { open(s, P_LEVEL, 0, 1500); });
  scene("116_level_flat", P_LEVEL, [](Sim& s) { s.rig.imu.x = s.rig.imu.y = 0; }, [](Sim& s) { open(s, P_LEVEL, 0, 1500); });
  scene("117_level_broken", P_LEVEL, [](Sim& s) { s.rig.hal.faults = F_IMU; }, [](Sim& s) { open(s, P_LEVEL); });
  scene("118_torch", P_TORCH, none, [](Sim& s) { open(s, P_TORCH); });
  scene("119_torch_red", P_TORCH, none, [](Sim& s) { open(s, P_TORCH); s.press(KEY_A); s.press(KEY_DOWN); });
  scene("120_share_off", P_SHARE, none, [](Sim& s) { open(s, P_SHARE); });
  scene("121_share_code", P_SHARE, none, [](Sim& s) { open(s, P_SHARE); s.press(KEY_A, 1000); });
  scene("122_share_joined", P_SHARE, none, [](Sim& s) { open(s, P_SHARE); s.press(KEY_A, 9000); });
  scene("123_share_failed", P_SHARE, [](Sim& s) { s.rig.net.no_ap = true; }, [](Sim& s) { open(s, P_SHARE); s.press(KEY_A, 1000); });
  // updates
  scene("130_update_offline", P_UPDATE, none, [](Sim& s) { open(s, P_UPDATE); });
  scene("131_update_could_not", P_UPDATE, none, [](Sim& s) { open(s, P_UPDATE); s.press(KEY_A); });
  scene("132_update_new", P_UPDATE, none, [](Sim& s) { online(s); s.step(5000); open(s, P_UPDATE); });
  scene("133_update_downloading", P_UPDATE, none, [](Sim& s) { online(s); s.step(5000); open(s, P_UPDATE); s.press(KEY_A, 5400); });
  scene("134_update_ready", P_UPDATE, none, [](Sim& s) { online(s); s.step(5000); open(s, P_UPDATE); s.press(KEY_A, 11000); });
  scene("135_update_went_back", P_UPDATE, [](Sim& s) { s.rig.sys.back = true; }, nullptr);
  scene("136_update_newest", P_UPDATE, none, [](Sim& s) { s.ui.open(P_UPDATE); Event e(EV_OTA, s.rig.clk.ms); e.u.ota.state = OTA_UP_TO_DATE; s.bus.events.push(e); s.step(100); });
  scene("137_update_worked", P_UPDATE, [](Sim& s) { s.rig.flash.data["fw"] = "1.9.0"; }, nullptr);
  scene("138_update_charge_first", P_UPDATE, none, [](Sim& s) { online(s); s.step(5000); s.rig.gauge.soc = 12; s.step(2500); s.press(KEY_SIDE); open(s, P_UPDATE); });
  scene("139_restarting", P_BYE, none, [](Sim& s) { open(s, P_BYE, BYE_RESTART, 300); });
  // setup
  for (auto& q : std::vector<std::pair<const char*, int>>{{"140_setup", P_SETUP}, {"141_setup_screen", P_SCREEN}, {"142_setup_wifi_off", P_WIFI}, {"144_setup_radio", P_RADIO}, {"145_setup_units", P_UNITS}, {"146_setup_card", P_CARD}, {"147_setup_about", P_ABOUT}, {"148_setup_face", P_FACE}, {"1485_setup_by_itself", P_WHEN}}) scene(q.first, q.second, none, [q](Sim& s) { open(s, (uint8_t)q.second); if (q.second != P_SETUP) s.press(KEY_DOWN); });
  scene("143_setup_wifi", P_WIFI, none, [](Sim& s) { online(s); s.step(5000); open(s, P_WIFI); });
  scene("149_wifi_unknown", P_WIFI, [](Sim& s) { s.rig.net.offline = true; }, [](Sim& s) { set(s, [](Settings& q) { q.wifi = true; }); open(s, P_WIFI, 0, 16000); });
  scene("1491_networks", P_NETS, none, [](Sim& s) { Cmd c(CMD_WIFI_ADD); snprintf(c.text, sizeof c.text, "Cabin at the lake\tpinecone88"); s.bus.cmds.push(c); online(s); s.step(9000); open(s, P_NETS); });
  scene("1492_networks_none", P_NETS, [](Sim& s) { s.rig.flash.data["nets"] = ""; }, [](Sim& s) { open(s, P_NETS); });
  scene("1493_network_forget", P_SURE, none, [](Sim& s) { open(s, P_NETS); s.press(KEY_A); });
  scene("1494_erase", P_SURE, none, [](Sim& s) { open(s, P_ABOUT); for (int i = 0; i < 5; i++) s.press(KEY_DOWN); s.press(KEY_A); });
  scene("1495_erasing", P_BYE, none, [](Sim& s) { open(s, P_BYE, BYE_ERASE, 300); });
  // power and parts
  scene("150_low", P_LOW, none, [](Sim& s) { s.rig.gauge.soc = 20; s.step(2500); });
  scene("151_dying", P_DYING, none, [](Sim& s) { s.rig.gauge.soc = 5; s.step(2500); });
  scene("152_off", P_OFF, none, [](Sim& s) { open(s, P_OFF); });
  scene("153_sled_on", P_HOME, [](Sim& s) { s.rig.sled.attached = false; }, [](Sim& s) { s.rig.sled.attached = true; s.step(1800); });
  scene("154_card_out", P_NOCARD, none, [](Sim& s) { set(s, [](Settings& q) { q.logging = true; }); s.step(500); s.rig.storage.present = false; s.step(3600); s.press(KEY_A); });
  scene("155_no_card", P_CARD, [](Sim& s) { s.rig.storage.present = false; }, [](Sim& s) { open(s, P_CARD); });
  scene("156_part_silent", P_FAULT, [](Sim& s) { s.rig.hal.faults = F_IMU; }, nullptr);
  scene("1521_turning_off", P_BYE, none, [](Sim& s) { open(s, P_OFF); s.press(KEY_A, 300); });
  scene("1522_battery_empty", P_BYE, none, [](Sim& s) { s.rig.gauge.soc = 0.4f; s.rig.gauge.volts = 3.2f; s.step(21500); });
  scene("1541_card_full", P_NOCARD, none, [](Sim& s) { set(s, [](Settings& q) { q.logging = true; }); s.rig.storage.full = true; open(s, P_SWEEP, 0, 9000); s.press(KEY_SIDE); if (s.ui.page() != P_HOME) s.press(KEY_SIDE); open(s, P_NOCARD); });
  scene("157_restarted_by_itself", P_CRASHED, [](Sim& s) { s.rig.sys.crash = true; }, nullptr);
  // SOS
  auto sos = [](Sim& s) { s.rig.buttons.mask |= KEY_SOS; s.step(2100); s.rig.buttons.mask &= (uint16_t)~KEY_SOS; };
  scene("160_sos_holding", -1, none, [](Sim& s) { s.rig.buttons.mask = KEY_SOS; s.step(1300); });
  scene("161_sos", -1, [](Sim& s) { s.rig.lora.answer = false; }, [sos](Sim& s) { sos(s); s.step(2000); });
  scene("162_sos_last_place", -1, [](Sim& s) { s.rig.lora.answer = false; }, [sos](Sim& s) { s.rig.gnss.silent = true; s.skip(400000); sos(s); s.step(2000); });
  scene("163_sos_no_place", -1, [](Sim& s) { s.rig.lora.answer = false; s.rig.gnss.silent = true; s.rig.flash.data.erase("last"); }, [sos](Sim& s) { sos(s); s.step(2000); });
  scene("164_sos_reached", -1, none, [sos](Sim& s) { sams(s); sos(s); s.step(4000); });
  scene("165_sos_coming", -1, none, [sos](Sim& s) { sams(s); sos(s); s.step(4000); Event e(EV_SENT, s.rig.clk.ms); e.u.sent.kind = mesh::SOS; e.u.sent.state = SENT_OK; e.u.sent.by = 0xB7C4; e.u.sent.person = true; s.bus.events.push(e); s.step(100); });
  scene("166_sos_radio_silent", -1, [](Sim& s) { s.rig.lora.fail = true; }, [sos](Sim& s) { sos(s); s.step(2000); });
  scene("167_sos_stopped", -1, none, [sos](Sim& s) { sos(s); s.step(3000); sos(s); s.step(500); });
  scene("168_friend_sos", -1, none, [](Sim& s) { sams(s); s.at(0xB7C4, 53.53765, -113.52907, 1, 0, 40, mesh::SOS); s.step(500); });
  scene("169_friend_sos_locked", -1, none, [](Sim& s) { s.rig.buttons.mask = KEY_LOCK; s.step(5000); s.at(0xB7C4, 53.53765, -113.52907, 2, 12, 40, mesh::SOS); s.step(500); });
  scene("170_friend_sos_no_place", -1, none, [](Sim& s) { s.at(0xB7C4, 0, 0, 0, mesh::AGE_UNKNOWN, 40, mesh::SOS); s.step(500); });
  scene("171_friend_sos_put_aside", P_HOME, none, [](Sim& s) { s.at(0xB7C4, 53.53765, -113.52907, 1, 0, 40, mesh::SOS); s.step(500); s.press(KEY_B); });
  scene("172_sos_hold_to_stop", -1, none, [sos](Sim& s) { sos(s); s.step(2000); s.rig.buttons.mask = KEY_SOS; s.step(1200); });
  // awkward contents
  scene("180_long_names", P_PEOPLE, [](Sim& s) { s.rig.flash.data["names"] = "B7C4,0,Wolfeschleg\n3A10,0,Zo\xC3\xAB M\xC3\xBCller\n"; }, [](Sim& s) { sams(s); open(s, P_PEOPLE); });
  scene("181_long_message", P_ALERT, none, [](Sim& s) { s.text(0xB7C4, "Bridge is out past the second marker, take the upper trail back"); s.step(500); });
  scene("182_imperial", P_HOME, [](Sim& s) { s.used("metric=0\n"); }, [](Sim& s) { sams(s); online(s); calm(s); });
  scene("183_imperial_go", P_GO, [](Sim& s) { s.used("metric=0\n"); }, [go](Sim& s) { go(s); s.walking = true; s.step(4000); });
  printf("%d pictures, %d problems\n", made, bad); return bad;
}

int main(int argc, char** argv) {
  if (argc >= 3 && !strcmp(argv[1], "--shots")) { dir = argv[2]; for (int i = 3; i < argc; i++) if (!strcmp(argv[i], "--face") && i + 1 < argc) { i++; for (int f = 0; f < FACE_COUNT; f++) if (!strcasecmp(argv[i], face::NAME[f])) wear = f; } else only = argv[i]; return shots(); }
#ifdef SS_SDL
  SDL_Init(SDL_INIT_VIDEO); SDL_Window* w = SDL_CreateWindow("Signal Scout", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, gfx::W, gfx::H, 0); SDL_Renderer* r = SDL_CreateRenderer(w, -1, 0); SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, gfx::W, gfx::H);
  auto s = std::make_unique<Sim>(); s->used(); s->pressure(); s->rig.lora.peer = true; s->rig.lora.peer_every = 60000; bool lock = false; uint32_t last = SDL_GetTicks();
  for (bool run = true; run;) {
    SDL_Event e; while (SDL_PollEvent(&e)) { if (e.type == SDL_QUIT) run = false; if (e.type == SDL_KEYDOWN && !e.key.repeat && e.key.keysym.scancode == SDL_SCANCODE_L) lock = !lock; }
    const Uint8* k = SDL_GetKeyboardState(nullptr); uint16_t m = lock ? KEY_LOCK : 0; const struct { int k; uint16_t b; } M[] = {{SDL_SCANCODE_UP, KEY_UP}, {SDL_SCANCODE_DOWN, KEY_DOWN}, {SDL_SCANCODE_LEFT, KEY_LEFT}, {SDL_SCANCODE_RIGHT, KEY_RIGHT}, {SDL_SCANCODE_Z, KEY_A}, {SDL_SCANCODE_X, KEY_B}, {SDL_SCANCODE_H, KEY_SIDE}, {SDL_SCANCODE_S, KEY_SOS}};
    for (auto& q : M) if (k[q.k]) m |= q.b;
    s->rig.buttons.mask = m; int x, y; bool down = SDL_GetMouseState(&x, &y) & 1; s->ui.touch(x, y, down, s->rig.clk.ms);
    uint32_t now = SDL_GetTicks(), d = (now - last) / 10 * 10; if (d) { last += d; s->step(d > 200 ? 200 : d); }
    if (s->panel.changed) { s->panel.changed = false; SDL_UpdateTexture(t, nullptr, s->panel.fb, gfx::W * 2); SDL_RenderCopy(r, t, nullptr, nullptr); SDL_RenderPresent(r); } SDL_Delay(8);
  }
  SDL_Quit(); return 0;
#else
  fprintf(stderr, "usage: %s --shots <output dir> [part of a name]   (the window needs an SDL build)\n", argv[0]); return 2;
#endif
}
