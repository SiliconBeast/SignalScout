// Browser simulator: the real SignalOS and services on simulated parts, compiled
// to WebAssembly (WASI reactor) by tools/build_web.sh. web/index.html shows it.
#include "../sim/sim.h"
using namespace ss;
#define EXPORT(name) extern "C" __attribute__((export_name(name)))

static Sim* sim = nullptr; static uint32_t rgba[gfx::W * gfx::H]; static bool was_usb = false;

EXPORT("ss_init") void ss_init(uint32_t unix_now, int tz_min, int first_time) {
  delete sim; const uint32_t t0 = 3 * 3600 * 1000 + 5000; sim = new Sim(t0);
  char st[80]; snprintf(st, sizeof st, "screen_off_s=60\ntz_min=%d\nsetup_done=%d\n", tz_min, first_time ? 0 : 1); sim->used(st); sim->pressure(); sim->rig.imu.y = 0.03f;
  sim->rig.gnss.unix0 = unix_now - t0 / 1000; sim->rig.net.unix_at_0 = unix_now - t0 / 1000; sim->rig.net.tz_s = tz_min * 60; sim->rig.lora.peer_pos = {535376500, -1135290700, 64, mesh::FIX_LIVE, 0};
  sim->step(300); sim->at(0x3A10, 53.4966, -113.5300, mesh::FIX_LIVE, 0, 51); sim->at(0xB7C4, 53.53765, -113.52907); sim->ui.vm.n_msg = 0;
}
// Off and on again: what is stored stays, the world around it stays, the rest starts from nothing.
static void reboot(bool crash) {
  Sim* o = sim; sim = new Sim(o->rig.clk.ms); auto &a = sim->rig, &b = o->rig; a.flash.data = b.flash.data; a.storage.files = b.storage.files; a.storage.present = b.storage.present; a.storage.full = b.storage.full; a.sys.crash = crash; sim->pressure(); sim->seed = o->seed;
  a.imu.x = b.imu.x; a.imu.y = b.imu.y; a.gnss.unix0 = b.gnss.unix0; a.gnss.lat = b.gnss.lat; a.gnss.lon = b.gnss.lon; a.gnss.silent = b.gnss.silent; a.net.unix_at_0 = b.net.unix_at_0; a.net.tz_s = b.net.tz_s; a.net.offline = b.net.offline; a.lora.peer_pos = b.lora.peer_pos; a.lora.answer = b.lora.answer; a.sled.attached = b.sled.attached; a.charger.chg = b.charger.chg; a.charger.usb = b.charger.usb; a.gauge.soc = b.gauge.soc; a.gauge.volts = b.gauge.volts; a.ble.extra = b.ble.extra; a.haptics.plays = b.haptics.plays; a.buttons.mask = b.buttons.mask & KEY_LOCK;
  delete o;
}
EXPORT("ss_step") void ss_step(uint32_t ms) { // a wrong clock in the page must not lock it up
  auto& r = sim->rig; if (r.sys.slept) { if (r.buttons.mask & ~KEY_LOCK || r.charger.usb != was_usb) reboot(false); else return; } if (r.net.restarts) reboot(false); was_usb = sim->rig.charger.usb; sim->step(ms > 1000 ? 1000 : ms);
} // a wrong clock in the page must not lock it up
EXPORT("ss_keys") void ss_keys(uint32_t mask) { sim->rig.buttons.mask = (uint16_t)mask; }
EXPORT("ss_touch") void ss_touch(int x, int y, int down) { sim->ui.touch(x, y, down != 0, sim->rig.clk.ms); }
// Things a friend can do: 0 write, 1 ask where you are, 2 send an SOS, 3 say they are OK, 4 send where they are.
EXPORT("ss_friend") void ss_friend(int what) {
  static int n = 0; static const char* M[] = {"Camp is at waypoint 2", "At the trailhead, heading up", "Weather turning, back by 5", "Did you bring the stove?"}; auto& l = sim->rig.lora; uint8_t b[12]; mesh::pack(l.peer_pos, b);
  if (what == 0) { const char* t = M[n++ % 4]; sim->heard(0xB7C4, mesh::TEXT, (const uint8_t*)t, (uint8_t)strlen(t)); } else if (what == 1) sim->heard(0xB7C4, mesh::ASK_POS, nullptr, 0); else sim->heard(0xB7C4, what == 2 ? mesh::SOS : what == 3 ? mesh::SOS_CLEAR : mesh::POSITION, b, 12);
}
enum { W_SLED, W_USB, W_GPS, W_CARD, W_FRIENDS, W_BATTERY, W_INTERNET, W_WALK, W_TAG, W_RADIO, W_WATER, W_CRASH, W_FULL };
EXPORT("ss_world") void ss_world(int what, int v) {
  auto& r = sim->rig;
  switch (what) {
    case W_SLED: r.sled.attached = v; if (!v) r.sled.out.clear(); break; case W_USB: r.charger.chg = r.charger.usb = v; break; case W_GPS: r.gnss.silent = !v; break; case W_CARD: r.storage.present = v; break;
    case W_FRIENDS: r.lora.answer = v; break; case W_BATTERY: r.gauge.soc = v ? (float)v : .4f; r.gauge.volts = v ? 3.92f : 3.2f; break; case W_CRASH: reboot(true); break; case W_FULL: r.storage.full = v; break; case W_INTERNET: r.net.offline = !v; break; case W_WALK: sim->walking = v; sim->pace = 6; if (!v) sim->stand(); break; case W_TAG: r.ble.extra = v; break; case W_RADIO: r.lora.fail = !v; { Cmd c(CMD_SET_SETTINGS); c.settings = sim->svc.shared.settings; c.settings.lora_power = v ? 20 : 19; sim->bus.cmds.push(c); } break;
    case W_WATER: r.imu.x = (float)v / 100; r.imu.y = (float)v / 170; break; default: break;
  }
}
EXPORT("ss_wear") void ss_wear(int f) { Cmd c(CMD_SET_SETTINGS); c.settings = sim->svc.shared.settings; c.settings.face = (uint8_t)(f % FACE_COUNT); c.settings.auto_face = false; sim->bus.cmds.push(c); }
EXPORT("ss_face") int ss_face() { return sim->ui.face(); }
EXPORT("ss_led") uint32_t ss_led() { return ((uint32_t)sim->rig.led.r << 16) | ((uint32_t)sim->rig.led.g << 8) | sim->rig.led.b; }
EXPORT("ss_haptic_count") int ss_haptic_count() { return sim->rig.haptics.plays; }
EXPORT("ss_siren") int ss_siren() { return sim->rig.siren.on ? sim->rig.siren.hz : 0; }
EXPORT("ss_brightness") int ss_brightness() { return sim->rig.backlight.pct; }
EXPORT("ss_going") int ss_going() { return sim->ui.vm.go.on; }
// RGBA8888 copy of the frame, or 0 if nothing changed since the last call.
EXPORT("ss_frame") uint32_t* ss_frame() {
  if (!sim->panel.changed) return nullptr;
  sim->panel.changed = false;
  for (int i = 0; i < gfx::W * gfx::H; i++) { uint16_t p = sim->panel.fb[i]; uint32_t r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31; rgba[i] = 0xFF000000u | (((b << 3) | (b >> 2)) << 16) | (((g << 2) | (g >> 4)) << 8) | ((r << 3) | (r >> 2)); }
  return rgba;
}
