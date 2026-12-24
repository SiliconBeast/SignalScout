// What the device knows right now, and how it says it. No drawing here.
#pragma once
#include <stdint.h>
#include "bus.h"
#include "mesh.h"
namespace ss { namespace os {

struct Friend {
  uint16_t id; char name[16]; bool has_pos, live, sos, sos_put_aside; double lat, lon;
  uint32_t t_pos, t_heard; bool pos_age_known; uint8_t batt, hops; // t_pos: when they were there
};
struct Msg { uint16_t src, dst, id; bool mine, unread; uint8_t kind, state, tries; uint16_t by; char text[64]; uint32_t t; };
template <class T> struct Seen { T d; int8_t hist[15]; uint8_t nh; bool now; uint32_t t, t_first; };

struct Vm {
  static const int MAX_FRIENDS = 12, MAX_MSG = 24, MAX_NET = 32, MAX_BLE = 32, MAX_PLACES = 16, FIND_N = 32;
  Settings s; bool have_settings = false;
  uint32_t now = 0;
  Power power; bool have_power = false; Env env; bool have_env = false;
  GnssFix fix; uint32_t t_fix = 0, t_gnss = 0; bool have_pos = false; double lat = 0, lon = 0; // last known place
  float heading = 0; uint32_t t_heading = 0; bool have_heading = false;
  uint32_t utc0 = 0; uint8_t time_from = 0;                     // unix time at uptime 0; 1 GPS, 2 network
  Seen<WifiAp> net_[MAX_NET]; int n_net = 0; int wifi_looks = 0; Seen<BleDev> ble_[MAX_BLE]; int n_ble = 0; int ble_looks = 0;
  RfReading rf; bool have_rf = false; uint32_t t_rf = 0; bool sled = false; float rf_peak = -80;
  LoraStatus lora{}; bool sos = false; uint32_t t_sos = 0; uint16_t heard[6] = {0}; bool coming[6] = {false}; int n_heard = 0; bool muted = false;
  Friend fr[MAX_FRIENDS]; int n_fr = 0; Msg msg[MAX_MSG]; int n_msg = 0;
  Waypoint wp[MAX_PLACES]; int n_wp = 0; bool wp_loaded = false; int saved_index = -1; uint8_t saved_result = 0; uint32_t t_saved = 0;
  bool card = false, storage_known = false; bool card_stuck = false; NetStatus wifi{}; char nets[4][33] = {{0}}; int n_nets = 0; Weather wx{}; bool have_wx = false; uint32_t t_wx = 0; Weather baro{}; bool have_baro = false;
  OtaStatus ota{}; uint32_t t_ota = 0; float pitch = 0, roll = 0; bool have_tilt = false; uint32_t t_tilt = 0; uint16_t logged[3] = {0, 0, 0}; uint32_t faults = 0;
  struct { bool on; bool person; uint16_t id; char name[16]; double lat, lon; uint32_t t0; } go{};
  struct { uint8_t kind; uint8_t addr[7]; char name[33]; int8_t hist[FIND_N]; int n; int8_t rssi; uint32_t t_seen; bool any; } target{};
  struct { uint16_t id, to, by; uint8_t kind, state, tries; char text[64]; uint32_t t; } sent{}; // the last thing we sent

  void apply(const Event& e);
  // places and directions
  bool gps() const { return fix.valid && now - t_fix < 6000; }
  bool moving() const { return have_heading && now - t_heading < 6000; } // there is no compass: only walking tells where the device points
  float dist_to(double la, double lo) const; float bearing_to(double la, double lo) const;
  int nearest() const;                                          // saved place, -1 = none
  void go_place(int i); void go_friend(uint16_t id); bool go_lost() const { return go.on && !gps(); }
  float go_dist() const { return dist_to(go.lat, go.lon); }
  // friends
  Friend* find_friend(uint16_t id); const Friend* find_friend(uint16_t id) const { return const_cast<Vm*>(this)->find_friend(id); }
  const char* who(uint16_t id) const;                           // name, or its code like 7C21
  int unread() const; const Msg* newest_unread() const; void mark_read(); const Friend* friend_sos(bool put_aside) const;
  void order_friends(int* idx) const;                           // most recently heard first
  // radio
  void channel_load(uint8_t out[13]) const; int best_channel() const; int fresh_ble() const; const Seen<BleDev>* newest_fresh() const;
  const Seen<WifiAp>* net_by(const uint8_t* a) const; const Seen<BleDev>* ble_by(const uint8_t* a) const;
  void aim_find(uint8_t kind, const uint8_t* addr, uint8_t ch, const char* name);
  int warmth() const;                                           // -1 colder, 0 same, 1 warmer
  // time
  bool have_time() const { return utc0 != 0; } uint32_t local(uint32_t at_ms) const { return utc0 + at_ms / 1000 + (int32_t)s.tz_min * 60; }
  int hour() const; bool dark() const;                          // the sun is down where you are; without a place, 20:00 to 07:00
};

// ---- words
const char* fmt_clock(const Vm& v, uint32_t at_ms, char* b, size_t n);           // 14:34, or --:--
const char* fmt_date(const Vm& v, char* b, size_t n);                            // Thu 24 Dec
const char* fmt_dist(const Vm& v, float m, char* b, size_t n);                   // 646 m, 2.7 km, 0.4 mi
void split_dist(const Vm& v, float m, char* num, size_t n, const char*& unit);   // "646" + "metres"
const char* fmt_ago(uint32_t now, uint32_t t, char* b, size_t n);                // now, 13 min ago, 2 h ago
const char* fmt_deg(const Vm& v, float c, char* b, size_t n);                    // -6°
const char* fmt_left(int minutes, char* b, size_t n);                            // 7 h left
const char* wind_word(float deg);                                                // north-east
const char* strength(int rssi);
const char* sky_next(const Vm& v, char* b, size_t n);                            // Snow until 17
const char* freq_of(int lora_channel, char* b, size_t n);
const char* first_upper(char* b);
}}
