// A screen, described: what it says and what you can do. Faces decide how it looks.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include "outlines_gen.h"
namespace ss { namespace os {
using gfx::Icon; using gfx::IC_NONE;

enum Layout : uint8_t { L_HOME, L_DIM, L_SAY, L_STACK, L_TILES, L_QUICK, L_AIR, L_ONE, L_CHAN, L_BARS, L_SWEEP, L_FIND, L_ROWS, L_CARD, L_WHERE, L_NAMES, L_GO, L_THERE, L_CHAT, L_REPLY,
  L_SKY, L_SKYOFF, L_LEVEL, L_TORCH, L_QR, L_JOINED, L_DOWNLOAD, L_ALERT, L_FLAGS, L_BOOT, L_PICK, L_SOSHOLD, L_SOS, L_SOSOVER, L_SOSFRIEND, L_FACES, L_BYE, L_BLANK };
enum Shape : uint8_t { SQUARE, SWALLOW, PENNANT };                  // information, needs you, a tool or a way to go
enum Tone : uint8_t { PLAIN, AMBER, BLUE, RED, DIMMED };

enum Act : uint8_t { A_NONE, A_OPEN, A_SWAP, A_BACK, A_HOME, A_STEP, A_TOGGLE, A_SAVE, A_RENAME, A_DELETE, A_GO_PLACE, A_GO_FRIEND, A_GO_STOP, A_SEND_POS, A_ASK_POS, A_SAY, A_RETRY, A_FIND_NET, A_FIND_BLE, A_CLEAR_MISSED,
  A_FLAG, A_USE, A_ZERO, A_TORCH_RED, A_HOTSPOT, A_OTA, A_JOIN, A_SAVER, A_SLEEP, A_COMING, A_PUT_ASIDE, A_SOS_AGAIN, A_LOG_OFF, A_MESH_ON, A_LAST_PLACE, A_FACE, A_FORGET, A_ERASE };

struct Item {
  char big[34], small[64], val[24]; uint8_t icon, shape, tone, act; int32_t arg; uint32_t key; float level, deg; bool has_deg, foot, on;
};
struct View {
  static const int MAX = 40;
  uint8_t layout, icon, tone, n, sel, page; char title[24], right[24], num[12], big[56], body[180], small[72], hint[48], extra[4][24]; uint8_t back; // back: header leads back
  Item it[MAX]; float deg, level, level2; bool aimed, ok, blink, online; int8_t series[32]; uint8_t ns; uint8_t bars[13], pick; int8_t temps[5]; uint8_t conds[5], hours[5]; uint8_t nh;
  int32_t left, right_page; // sibling screens for Left / Right, -1 = none
  uint32_t age;             // ms since the screen opened
  bool lit;                 // Home: a key has been used, so show which flag is lit
  struct { bool on; float slide; char big[34], small[64]; uint8_t icon, tone; } ban;

  void reset(uint8_t l) { memset((void*)this, 0, sizeof *this); layout = l; icon = IC_NONE; left = right_page = -1; back = 1; }
  void head(uint8_t ic, const char* t, const char* r = "") { icon = ic; snprintf(title, sizeof title, "%s", t); snprintf(right, sizeof right, "%s", r); }
  Item& add(const char* b, uint8_t act = A_NONE, int32_t arg = 0) { Item& i = it[n < MAX ? n++ : MAX - 1]; memset((void*)&i, 0, sizeof i); snprintf(i.big, sizeof i.big, "%s", b); i.act = act; i.arg = arg; i.icon = IC_NONE; return i; }
  Item& foot(const char* b, uint8_t act, int32_t arg = 0) { Item& i = add(b, act, arg); i.foot = true; return i; }
  int body_items() const { int k = 0; while (k < n && !it[k].foot) k++; return k; }
};
template <size_t N> void put(char (&d)[N], const char* f, ...) __attribute__((format(printf, 2, 3)));
template <size_t N> void put(char (&d)[N], const char* f, ...) { va_list a; va_start(a, f); vsnprintf(d, N, f, a); va_end(a); }
}}
