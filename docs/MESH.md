# LoRa mesh

- Radio: RadioLib driving the SX1262, 500 kHz bandwidth, SF9, 902 to 928 MHz.
- Routing: managed flooding with a hop limit, duplicate suppression and a random relay delay.
- Priority: SOS messages, and the answers to them, go first.
- Airtime: a self-imposed 10 % budget (SOS may exceed it). A message that does not fit waits.
- Peer to peer, no subscription. Not private: anyone on the same channel can read messages.

## Messages

| Type | Number | Payload | Answered |
|---|---|---|---|
| Text | 1 | up to 63 bytes | yes |
| Position | 2 | place, battery, fix, age | yes |
| SOS | 3 | the same, every 20 s | yes |
| SOS over | 4 | the same, sent three times | no |
| Answer | 5 | message number, type, person | |
| Ask for a position | 6 | empty | yes; the position itself only if the person agrees |
| Hello | 7 | battery, name | no |

**Position:** latitude and longitude in 1e-7 degrees, battery %, fix (0 none, 1 live, 2 last known), age in minutes (0xFFFF unknown). 12 bytes; the 10-byte form of firmware 1.1 is still read.

**Answers:** a device answers by itself (`person` = 0). "Tell them I'm coming" sends a second answer with `person` = 1.

**Repeats:** a message without an answer goes out up to three times, 8 s apart. The low 14 bits of its number stay the same, the high 2 bits count the try, so relays forward it again and the receiver shows it once. Numbers start at a random value after switching on.

**Hello** goes out shortly after switching on, every 15 minutes, and when a device is heard for the first time.

**SOS** turns the mesh on if it was off, keeps retrying a silent radio every 5 s, and sends the last known place with its age when there is no GPS.

The logic is radio-independent and unit-tested (`firmware/lib/ss_core/mesh.*`, `MeshSvc` in `ss_services`).
