// The whole device on simulated parts: real services, real interface.
#pragma once
#include <functional>
#include "services.h"
#include "mocks.h"
#include "ui.h"
namespace ss {
struct FrameBuffer : gfx::IDisplay {
  uint16_t fb[gfx::W * gfx::H] = {0}; bool changed = true;
  void push(const gfx::Rect& r, const uint16_t* px) override { for (int j = 0; j < r.h; j++) memcpy(fb + (r.y + j) * gfx::W + r.x, px + j * r.w, (size_t)r.w * 2); changed = true; }
};
struct Sim {
  mock::Rig rig; FrameBuffer panel; Bus bus; Services svc; os::Ui ui; bool walking = false; float pace = 1.4f; uint32_t seed = 100;
  explicit Sim(uint32_t start_ms = 3 * 3600 * 1000 + 5000) : svc(bus, rig.hal), ui(bus, panel) { rig.lora.peer = false; rig.clk.ms = start_ms; stand(); }
  // a device that has been in use: places, friends, a saved network
  void used(const char* settings = "") {
    rig.flash.data["settings"] = std::string("setup_done=1\nname=Suvir\nscreen_off_s=240\n") + settings;
    rig.flash.data["places"] = "Truck,53.5305000,-113.5217000\nLookout,53.5286000,-113.5336000\nCamp,53.5120000,-113.5610000\n"; rig.flash.data["names"] = "B7C4,0,Sam\n3A10,0,Priya\n"; rig.flash.data["nets"] = "HackerspaceYEG\tbe-excellent\n";
    rig.flash.data["last"] = "535268700,-1135292100,0,668";
  }
  void pressure() { for (uint32_t t = 0; t <= 3 * 3600; t += 600) svc.house.plog.add(t, 1009.5f - (float)t / 4000.0f); }
  void stand() { rig.gnss.speed = 0; rig.gnss.dlat = rig.gnss.dlon = 0; }
  void walk_to(double lat, double lon, float mps) { double dy = (lat - rig.gnss.lat) * 111320, dx = (lon - rig.gnss.lon) * 111320 * cos(lat * 0.0174533), d = sqrt(dx * dx + dy * dy); if (d < mps) { stand(); return; }
    rig.gnss.speed = 1.4f; rig.gnss.heading = (float)fmod(atan2(dx, dy) * 57.29578 + 360, 360); rig.gnss.dlat = dy / d * mps / 111320; rig.gnss.dlon = dx / d * mps / (111320 * cos(lat * 0.0174533)); }
  void step(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 10) { rig.clk.ms += 10; if (walking && rig.clk.ms % 1000 < 10) { if (ui.vm.go.on) walk_to(ui.vm.go.lat, ui.vm.go.lon, pace); else stand(); } svc.tick_all(rig.clk.ms); ui.tick(rig.clk.ms); } }
  void skip(uint32_t ms) { rig.clk.ms += ms; step(1200); }
  void press(uint16_t k, uint32_t settle = 250) { rig.buttons.mask = (uint16_t)((rig.buttons.mask & KEY_LOCK) | k); step(60); rig.buttons.mask &= KEY_LOCK; step(settle); }
  void hold(uint16_t k, uint32_t ms, uint32_t settle = 300) { rig.buttons.mask = (uint16_t)((rig.buttons.mask & KEY_LOCK) | k); step(ms); rig.buttons.mask &= KEY_LOCK; step(settle); }
  bool until(const std::function<bool()>& f, uint32_t max_ms = 30000) { for (uint32_t t = 0; t < max_ms; t += 50) { if (f()) return true; step(50); } return f(); }
  void tap(int x, int y, uint32_t settle = 250) { ui.touch(x, y, true, rig.clk.ms); step(80); ui.touch(x, y, false, rig.clk.ms); step(settle); }
  void drag(int x0, int y0, int x1, int y1, uint32_t ms = 200) { ui.touch(x0, y0, true, rig.clk.ms); for (uint32_t t = 10; t <= ms; t += 10) { step(10); ui.touch(x0 + (x1 - x0) * (int)t / (int)ms, y0 + (y1 - y0) * (int)t / (int)ms, true, rig.clk.ms); } ui.touch(x1, y1, false, rig.clk.ms); step(250); }
  // a friend's radio, somewhere out there
  void heard(uint16_t id, mesh::Type t, const uint8_t* p, uint8_t n, uint16_t to = mesh::BROADCAST) { mesh::Node f(id, seed += 7919); f.originate(t, p, n, 0, to); uint8_t raw[mesh::MAX_PACKET]; size_t k = f.next_tx(0, raw, sizeof raw); rig.lora.inject(raw, k); step(150); }
  void text(uint16_t id, const char* s) { heard(id, mesh::TEXT, (const uint8_t*)s, (uint8_t)strlen(s)); }
  void at(uint16_t id, double lat, double lon, uint8_t fix = mesh::FIX_LIVE, uint16_t age = 0, uint8_t batt = 64, mesh::Type t = mesh::POSITION) { uint8_t b[12]; mesh::Position q{(int32_t)llround(lat * 1e7), (int32_t)llround(lon * 1e7), batt, fix, age}; mesh::pack(q, b); heard(id, t, b, 12); }
};
}
