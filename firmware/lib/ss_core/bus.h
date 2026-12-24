// SPDX-License-Identifier: MIT
// Message bus between the UI and the services. The UI never touches a driver
// or a service object: it pops Events and pushes Cmds, nothing else.
#pragma once
#include <string.h>
#include "model.h"
#ifdef ARDUINO
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#else
#include <deque>
#ifndef __wasi__
#include <mutex>
#endif
#endif
namespace ss {

enum EvType : uint8_t {
  EV_KEY, EV_POWER, EV_ENV, EV_GNSS, EV_RF, EV_SLED, EV_LORA, EV_SOS, EV_MSG, EV_SETTINGS, EV_STORAGE,
  EV_WIFI_BEGIN, EV_WIFI_AP, EV_WIFI_END, EV_BLE_BEGIN, EV_BLE_DEV, EV_BLE_END,
  EV_WP_BEGIN, EV_WP_ITEM, EV_WP_END, EV_TOAST,
  EV_NET, EV_TIME, EV_WEATHER, EV_OTA, EV_TILT,
  EV_SENT, EV_NAME, EV_SAVED, EV_FIND, EV_LOG, EV_FAULTS, EV_LAST, EV_NETS, EV_CRASHED,
};
struct LoraStatus { bool ok; uint8_t channel; uint16_t node_id; uint16_t tx_count, rx_count; uint8_t budget_pct; bool asleep; };
struct Event {
  EvType type; uint32_t t_ms;
  union U {
    U() {}
    struct { uint16_t keys, pressed, released; } key;
    Power power; Env env; GnssFix gnss; RfReading rf; LoraStatus lora; MeshText msg; Settings settings;
    WifiAp ap; BleDev ble; Waypoint wp;
    struct { bool linked; uint16_t fw; } sled;
    struct { bool active; } sos;
    struct { bool mounted; } storage;
    char toast[48];
    NetStatus net; Weather wx; OtaStatus ota;
    struct { uint32_t utc; int16_t tz_min; uint8_t source; } time; // source: 1 GNSS, 2 network
    struct { float pitch, roll; } tilt;
    struct { uint16_t id, by; uint8_t kind, state, tries; bool person; } sent;  // by: who answered; person: they pressed something
    struct { uint16_t id; char name[16]; } name;
    struct { uint8_t result; int8_t index; } saved;                             // Saved: 0 ok, 1 no GPS, 2 list is full
    struct { int8_t rssi; bool seen; } find;
    struct { uint16_t sweep, route, msgs; bool stuck; } log;                    // lines written since switched on; stuck: the card takes no more
    struct { char name[4][33]; uint8_t n; } nets;                               // saved networks, names only
    uint32_t faults;
    struct { int32_t lat_e7, lon_e7; } last;                                    // where we were before switching off
  } u;
  Event() { memset((void*)this, 0, sizeof *this); }
  explicit Event(EvType t, uint32_t now = 0) { memset((void*)this, 0, sizeof *this); type = t; t_ms = now; }
};

enum CmdType : uint8_t {
  CMD_SET_MODE,      // a = Mode
  CMD_SEND_TEXT,     // text, a = friend (0 or 0xFFFF = everyone)
  CMD_SOS,           // a = 1 on, 0 off, 2 toggle
  CMD_WP_SAVE,       // text = name ("" = auto)
  CMD_WP_DELETE,     // a = index
  CMD_SET_SETTINGS,  // settings
  CMD_HAPTIC,        // a = effect (Haptic)
  CMD_SLEEP,
  CMD_NET,           // a = 1 join saved networks, 0 Wi-Fi off
  CMD_HOTSPOT,       // a = 1 start the web console access point, 0 stop
  CMD_OTA,           // a = 0 check, 1 download + install, 2 restart into the new firmware
  CMD_WX_REFRESH,
  CMD_BRIGHTNESS,    // a = override % (torch, AOD); -1 = back to the setting
  CMD_WIFI_ADD,      // text = "ssid\tpassword"
  CMD_SEND_POS,      // a = friend, 0xFFFF = everyone
  CMD_ASK_POS,       // a = friend, 0xFFFF = everyone
  CMD_COMING,        // a = friend who sent the SOS
  CMD_SIREN_MUTE,    // a = 1 quiet for this SOS, 0 loud again
  CMD_WP_RENAME,     // a = index, text = name
  CMD_NAME,          // a = friend, text = name; bit 16 set = chosen on this device, wins over theirs
  CMD_FIND,          // a = 0 stop, 1 Wi-Fi (text = 6 address bytes + channel), 2 Bluetooth (6 address bytes)
  CMD_LEVEL_ZERO,
  CMD_WIFI_FORGET,   // a = index of the saved network
  CMD_ERASE,         // everything kept inside the device, then restart
};
enum Haptic : uint8_t { HAP_CLICK = 1, HAP_DOUBLE = 10, HAP_BUZZ = 14, HAP_ALERT = 16 }; // DRV2605 ROM effects
struct Cmd {
  CmdType type; int32_t a; char text[100]; Settings settings;
  Cmd() { memset((void*)this, 0, sizeof *this); }
  explicit Cmd(CmdType t, int32_t a_ = 0) { memset((void*)this, 0, sizeof *this); type = t; a = a_; }
};

#ifdef ARDUINO
template <class T> class SsQueue {
 public:
  explicit SsQueue(int depth = 16) : q_(xQueueCreate(depth, sizeof(T))) {}
  bool push(const T& v) { return xQueueSend(q_, &v, 0) == pdTRUE; }
  bool pop(T& v, uint32_t wait_ms = 0) { return xQueueReceive(q_, &v, pdMS_TO_TICKS(wait_ms)) == pdTRUE; }
 private:
  QueueHandle_t q_;
};
#else
#ifdef __wasi__ // browser simulator: single-threaded, no std::mutex
struct SsNoLock { void lock() {} void unlock() {} };
#define SS_LOCK_T SsNoLock
#define SS_GUARD(m) (void)0
#else
#define SS_LOCK_T std::mutex
#define SS_GUARD(m) std::lock_guard<std::mutex> l(m)
#endif
template <class T> class SsQueue {
 public:
  explicit SsQueue(int depth = 16) : depth_((size_t)depth) {}
  bool push(const T& v) { SS_GUARD(m_); if (q_.size() >= depth_) return false; q_.push_back(v); return true; }
  bool pop(T& v, uint32_t = 0) { SS_GUARD(m_); if (q_.empty()) return false; v = q_.front(); q_.pop_front(); return true; }
 private:
  size_t depth_; std::deque<T> q_; SS_LOCK_T m_;
};
#endif

struct Bus {
  SsQueue<Event> events{128}; // services -> UI
  SsQueue<Cmd> cmds{16};     // UI -> services
};
}
