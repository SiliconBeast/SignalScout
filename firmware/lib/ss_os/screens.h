#pragma once
#include "view.h"
#include "vm.h"
namespace ss { namespace os {
enum Page : uint8_t { P_HOME, P_TOOLS, P_HOLD, P_FLAGS, P_MISSED, P_QUICK, P_AIR, P_NET, P_CHAN, P_BT, P_BLE, P_FIND, P_SWEEP, P_WHERE, P_NAME, P_PLACES, P_PLACE, P_NOSAVE, P_GO, P_THERE,
  P_MESH, P_PEOPLE, P_PERSON, P_REPLY, P_SENT, P_ASKED, P_ALERT, P_ASK, P_SKY, P_LEVEL, P_TORCH, P_SHARE, P_UPDATE, P_SETUP, P_SCREEN, P_WIFI, P_RADIO, P_UNITS, P_CARD, P_ABOUT, P_FACE, P_LOW, P_DYING, P_OFF, P_NOCARD, P_FAULT, P_USE, P_WHEN, P_SURE, P_NETS, P_CRASHED, P_BYE, P_COUNT };
enum Sure : uint8_t { SURE_DELETE, SURE_FORGET, SURE_ERASE }; enum Bye : uint8_t { BYE_OFF, BYE_RESTART, BYE_EMPTY, BYE_ERASE }; inline int32_t sure_arg(uint8_t what, int32_t k = 0) { return what | (k << 4); }
// tools: the order on the All tools screen
enum Tool : uint8_t { T_AIR, T_BT, T_SWEEP, T_GO, T_MESH, T_SKY, T_ASK, T_LEVEL, T_TORCH, T_SHARE, T_UPDATE, T_SETUP, T_COUNT };
struct ToolInfo { const char* name; uint8_t icon, page; };
extern const ToolInfo TOOLS[T_COUNT];
int tool_of(uint8_t page); // -1 for Home and the like

struct Missed { uint8_t icon, page; int32_t arg; char big[34], small[64]; uint32_t t; };
struct Ctx { // what the screens need besides the model
  const Vm& v; const Missed* missed; int n_missed; uint8_t torch; bool torch_red, tried_update; uint8_t came_from; uint32_t opened; bool share_code; uint8_t face;
  uint32_t there_took; char there[16]; float there_m;
};
inline int32_t open_arg(uint8_t page, int32_t arg = 0) { return (int32_t)page | (arg << 8); }
void build(uint8_t page, int32_t arg, const Ctx& c, View& o);
void home_flags(const Ctx& c, View& o); // the three flags, also used by the dim clock
enum SetId : uint8_t { S_BRIGHT, S_DIM_AFTER, S_AOD, S_BUZZ, S_SIREN, S_WIFI, S_AUTOUP, S_CHANNEL, S_REACH, S_GPS, S_UNITS, S_ZONE, S_LOG, S_MESH, S_HOTSPOT, S_TORCH, S_AUTOFACE, S_WHEN };
bool step_setting(Settings& s, uint8_t id, int dir); // false if it is not a stored setting
extern const char* const REPLIES[]; extern const int N_REPLIES;
extern const char* const NAMES[]; extern const int N_NAMES;
extern const uint8_t USE_FLAGS[USE_COUNT][3];
}}
