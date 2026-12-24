// SPDX-License-Identifier: MIT
// Signal Scout LoRa mesh: managed flooding with TTL, de-duplication, SOS
// priority and a self-imposed airtime budget. Radio-independent (unit-tested).
#pragma once
#include <stdint.h>
#include <stddef.h>
namespace ss { namespace mesh {

static const uint8_t MAGIC = 0x53, VERSION = 1;
static const uint16_t BROADCAST = 0xFFFF;
static const size_t HEADER = 10, CRC = 2, MAX_PAYLOAD = 96, MAX_PACKET = HEADER + MAX_PAYLOAD + CRC;
static const uint8_t DEFAULT_TTL = 3;

enum Type : uint8_t { TEXT = 1, POSITION = 2, SOS = 3, SOS_CLEAR = 4, ACK = 5, ASK_POS = 6, HELLO = 7 };
enum Prio : uint8_t { P_NORMAL = 0, P_SOS = 1 };

struct Packet {
  uint8_t type = 0, ttl = 0, hops = 0;
  uint16_t src = 0, dst = BROADCAST, id = 0;
  uint8_t len = 0;
  uint8_t payload[MAX_PAYLOAD];
};
// Position payload (POSITION, SOS): lat/lon in 1e-7 deg, battery %, fix, age.
// A place that is no longer live still goes out, marked FIX_LAST with its age.
enum FixKind : uint8_t { FIX_NONE = 0, FIX_LIVE = 1, FIX_LAST = 2 };
static const uint16_t AGE_UNKNOWN = 0xFFFF;
struct Position { int32_t lat_e7, lon_e7; uint8_t batt_pct; uint8_t fix; uint16_t age_min; };
static const size_t POSITION_BYTES = 12;
// ACK payload: which message, and whether a person answered or only the device got it.
struct Ack { uint16_t id; uint8_t type, person; };
static const size_t ACK_BYTES = 4;
// A repeat of a message keeps its number (low 14 bits) and changes the try (high 2 bits):
// relays forward it again, the receiver recognises it and does not show it twice.
static const uint16_t ID_MASK = 0x3FFF;
inline uint16_t base_id(uint16_t id) { return (uint16_t)(id & ID_MASK); }

size_t encode(const Packet& p, uint8_t* out, size_t cap);       // 0 on error
bool decode(const uint8_t* in, size_t n, Packet& p);            // checks magic, version, length, CRC
size_t pack(const Position& p, uint8_t* out);
bool unpack(const uint8_t* in, size_t n, Position& p);       // also reads the 10-byte form of 1.1 (no age)
size_t pack(const Ack& a, uint8_t* out);
bool unpack(const uint8_t* in, size_t n, Ack& a);

// LoRa time on air in ms (explicit header, CRC on, low-data-rate-optimise auto).
float airtime_ms(size_t bytes, int sf, float bw_khz, int cr_denom, int preamble = 8);

// Token-bucket airtime limiter. duty = 0.10 means 10 % of wall time.
class DutyLimiter {
 public:
  DutyLimiter(float duty = 0.10f, uint32_t burst_ms = 6000) : duty_(duty), burst_(burst_ms), tokens_((float)burst_ms) {}
  bool allow(uint32_t now_ms, float cost_ms, bool force = false); // force: SOS may overdraw
  float tokens() const { return tokens_; }
 private:
  float duty_; uint32_t burst_; float tokens_; uint32_t last_ = 0; bool init_ = false;
};

struct RxResult { bool valid = false, duplicate = false, deliver = false, forwarded = false; Packet pkt; };

class Node {
 public:
  // seed: random at every start, or friends take the first messages after a restart for old ones.
  explicit Node(uint16_t self_id, uint32_t seed = 1) : self_(self_id), next_id_((uint16_t)(1 + (seed ^ (seed >> 16)) % (ID_MASK - 1))), rng_(seed ? seed : 1) {}
  uint16_t id() const { return self_; }
  // Originate a packet. Returns the message id, or 0 if the tx queue is full.
  uint16_t originate(Type t, const uint8_t* payload, uint8_t len, uint32_t now_ms, uint16_t dst = BROADCAST, uint8_t ttl = DEFAULT_TTL);
  // Send the same message again (try 1..3) under the same number.
  bool repeat(uint16_t id, uint8_t attempt, Type t, const uint8_t* payload, uint8_t len, uint32_t now_ms, uint16_t dst = BROADCAST, uint8_t ttl = DEFAULT_TTL);
  // Queue an answer after a short random wait, so several friends do not all answer at once.
  void acknowledge(const Packet& p, bool person, uint32_t now_ms);
  // Put a packet back that could not be sent yet.
  void hold(const uint8_t* raw, size_t n, uint8_t prio, uint32_t due);
  // Handle a received raw packet: dedupe, decide deliver/forward, queue the rebroadcast.
  RxResult on_receive(const uint8_t* raw, size_t n, uint32_t now_ms);
  // Next raw packet due for transmission (SOS first), or 0 if none is due.
  size_t next_tx(uint32_t now_ms, uint8_t* out, size_t cap, uint8_t* prio = nullptr);
  size_t pending() const;
  bool pending_sos() const; // something urgent is still waiting to go out
  bool seen(uint16_t src, uint16_t id) const;
 private:
  struct Tx { bool used = false; uint8_t prio = 0; uint32_t due = 0; uint8_t n = 0; uint8_t raw[MAX_PACKET]; };
  static const int NTX = 12, NSEEN = 64;
  bool enqueue(const Packet& p, uint8_t prio, uint32_t due);
  bool send(uint16_t id, uint8_t t, const uint8_t* payload, uint8_t len, uint32_t due, uint16_t dst, uint8_t ttl, uint8_t prio);
  void remember(uint16_t src, uint16_t id);
  uint32_t rnd();
  uint16_t self_, next_id_; uint32_t rng_;
  Tx tx_[NTX];
  uint32_t seen_[NSEEN] = {0}; int seen_n_ = 0, seen_w_ = 0;
};
}}
