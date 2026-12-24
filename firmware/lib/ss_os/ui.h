// SignalOS: buttons, touch, moving between screens, what may interrupt you, sleep and SOS.
#pragma once
#include "bus.h"
#include "gfx.h"
#include "screens.h"
namespace ss { namespace os {

struct Hit { gfx::Rect r; int16_t item; };
enum : int16_t { HIT_BACK = -1, HIT_TOOLS = -2, HIT_QUICK = -3, HIT_BANNER = -4, HIT_LEAVE = -5, HIT_PREV = -6, HIT_NEXT = -7 };
struct Hits { Hit h[60]; int n = 0; void add(int x, int y, int w, int h_, int item) { if (n < 60) h[n++] = {{(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h_}, (int16_t)item}; } };

enum Prio : uint8_t { PR_INFO, PR_UPDATE, PR_SIGNAL, PR_ARRIVAL, PR_MESSAGE, PR_BATTERY };

class Ui {
 public:
  Ui(Bus& b, gfx::IDisplay& d) : bus_(b), screen_(d) {}
  void tick(uint32_t now);                       // about 30 times a second, more often is fine
  void touch(int x, int y, bool down, uint32_t now);
  void open(uint8_t page, int32_t arg = 0);      // on top of where you are
  uint8_t page() const { return top_ < 0 ? (uint8_t)P_HOME : st_[top_].page; }
  bool asleep() const { return asleep_; } bool banner() const { return ban_.on; } int missed() const { return n_missed_; }
  uint8_t face() const { return face_; }
  Vm vm; View view; bool still = false;          // still: no movement, for screenshots and tests
  gfx::Screen& screen() { return screen_; } const Hits& hits() const { return hits_; }
  static const uint32_t HOLD_MS = 600, BANNER_MS = 4000, QUIET_MS = 45000;
 private:
  struct Place { uint8_t page; int32_t arg; int16_t sel; uint32_t key, opened; uint8_t layout; };
  void event(const Event& e, uint32_t now); void keys(const Event& e, uint32_t now); void repeat(uint32_t now);
  void press(uint16_t k, uint32_t now); void hold(uint16_t k, uint32_t now); void wake(uint32_t now); void sleep(uint32_t now);
  void act(uint8_t a, int32_t arg, uint32_t now, int x = -1); void act_item(int i, uint32_t now, int x = -1);
  void back(); void home(); void swap(uint8_t page, int32_t arg = 0); void go(uint8_t page, int32_t arg);
  void sideways(int d, uint32_t now); void compose(uint32_t now); void overlay(uint32_t now); void rules(uint32_t now); void device(uint32_t now);
  void notify(uint8_t icon, uint8_t prio, const char* big, const char* small, uint8_t page, int32_t arg, uint32_t now, bool full = false); void miss(uint8_t icon, const char* big, const char* small, uint8_t page, int32_t arg, uint32_t now); void unmiss(uint8_t page);
  void bye(uint8_t why) { ban_.on = false; asleep_ = false; bye_done_ = false; open(P_BYE, why); }
  void cmd(CmdType t, int32_t a = 0, const char* text = nullptr); void save(const Settings& s); void buzz(uint8_t e) { cmd(CMD_HAPTIC, e); }
  void sending(uint8_t kind, uint16_t to, const char* text); bool stays_on() const; float ease(int slot, float want, float rate, bool angle = false);
  Bus& bus_; gfx::Screen screen_; Hits hits_;
  Place st_[10]; int top_ = -1; bool asleep_ = false, locked_ = false, ready_ = false, lit_ = false;
  uint32_t now_ = 0, t_boot_ = 0, t_used_ = 0, t_slept_ = 0, t_draw_ = 0, t_locked_note_ = 0, t_nap_ = 0; uint16_t keys_ = 0, held_ = 0; uint32_t t_press_ = 0, t_rep_ = 0, t_sos_press_ = 0;
  bool sos_was_ = false, sos_over_ = false, sos_from_ = false; uint8_t osel_ = 0, olayout_ = 255;
  struct { bool on; uint8_t icon, page, tone, prio; int32_t arg; char big[34], small[64]; uint32_t t, t_a; } ban_{};
  uint32_t t_tool_[gfx::IC_COUNT] = {0}; Missed missed_[8]; int n_missed_ = 0;
  uint8_t torch_ = 100; bool torch_red_ = false, share_code_ = false, tried_update_ = false, warned20_ = false, warned5_ = false, warned_radio_ = false; uint32_t t_radio_bad_ = 0, t_empty_ = 0, t_over_ = 0; bool bye_done_ = false; char told_version_[16] = {0};
  char there_[16] = {0}; float there_m_ = 0; uint32_t there_took_ = 0; int mode_ = -1, bright_ = -2;
  struct { bool set; float v; uint32_t t; } ease_[6] = {}; 
  struct { bool down, moved, eaten; int x0, y0, x, y, yref; uint32_t t; } fin_{};
  bool idle_dim_ = false; uint8_t face_ = FACE_HOIST; bool face_set_ = false; uint32_t t_stood_ = 0, t_walked_ = 0; uint8_t face_for_now(uint32_t now); View home_view_; // the last one feeds the face preview
};
}}
