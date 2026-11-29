# Roadmap

What Signal Scout can become with software updates alone, and what would need new hardware. The hardware covers seven capabilities: Wi-Fi and BLE (ESP32-S3, plus dual-band on the UNO Q sled), a broadband RF detector (AD8317), GNSS (MAX-M10S), LoRa (SX1262), motion (LSM6DSO), a barometer (BME280) and haptics (DRV2605L), with a touch AMOLED and a Linux board on the sled. Most of the product's value can therefore ship over the air (see [SIGNALOS.md](SIGNALOS.md#over-the-air-updates)).

★ = first in line.

## Software only (OTA)

### Safety
| | Feature | How |
|---|---|---|
| ★ | **Meshtastic compatibility** | ESP32-S3 + SX1262 is the same core as common Meshtastic boards. A compatibility mode joins the existing community mesh. |
| ★ | **Fall / crash detection with auto-SOS** | IMU sees an impact followed by stillness, then a 30 s haptic countdown before SOS goes out automatically. |
| ★ | **Dead-man check-in** | "If I haven't checked in by 18:00, broadcast my position and track." |
| ★ | **Unknown-tracker detection** | Flags BLE devices that stay with you across locations (AirTag, Tile, cheap BLE trackers). |
| | Group radar | Other units' positions as a compass and distance view. |
| | Find my unit | Ping another unit over the mesh; it beeps and buzzes. |
| | Storm alarm | Rapid pressure drop triggers a notification (builds on the barometer forecast). |

### RF and network tools (Hackerspace)
| | Feature | How |
|---|---|---|
| ★ | **Wi-Fi site survey heat map** | Walk the site; RSSI per AP tagged with GPS (or steps indoors); export CSV/KML from the web console. |
| ★ | **RF fingerprinting by timing** | The AD8317 can't see frequency, but the STM32 can sample burst timing. Microwave ovens, BLE advertising, phone uplink bursts and beacons have distinct patterns, so "unexplained" becomes "looks like a phone transmitting". |
| | Network health check | DHCP/DNS timing, gateway ping, captive-portal detection, throughput, roaming behaviour (when joined). |
| | RF exposure log | Broadband level over a day or a route, plotted. |
| | Learned RF baseline on the sled | The QRB2210 learns a room's normal and flags deviations: on-device ML that serves the instrument rather than a chatbot. |
| | Crowd density | Counts of anonymous probe requests only; nothing stored per device. |

### Outdoor and navigation (Adventure)
| | Feature | How |
|---|---|---|
| ★ | **Breadcrumb track-back** | Record the route and follow it back, not just a straight line to a waypoint. |
| | GPX trip recorder | Tracks and stats on the card. |
| | Offline vector maps | OpenStreetMap extracts on microSD, line rendering in PSRAM. |
| | Haptic navigation | Left/right buzz patterns so the screen stays in your pocket. |
| | Barometric altitude | Blended with GNSS; elevation gain. |
| | Sunrise / sunset | Dusk warnings on the AOD. |

### Platform
| | Feature | How |
|---|---|---|
| ★ | **Phone companion over BLE** | Free-text mesh messages from the phone keyboard; waypoint and log sync. |
| | Installable apps | Small scripting runtime (Berry or Lua) loading apps from the card, so the community can build on it. |
| | LoRaWAN mode | Telemetry through public gateways (The Things Network). |
| | More AOD faces, complications, profiles | e.g. an "Event" profile for AV crews. |

### Agent mode: an everyday helper, not a gadget
Turns Signal Scout into a hardware tool that AI agents (Claude Code, Claude, a phone chat) can use, and a desk companion that tells you what they are doing. Built on Espressif's [ESP-Claw](https://github.com/espressif/esp-claw/), which runs on the ESP32-S3 and needs 8 MB flash and 8 MB PSRAM; the N16R8 module has 16 MB and 8 MB. ESP-Claw is an MCP server (it exposes the device's hardware to agents) and an MCP client, with Lua rules that keep running on the device offline.

**MCP tools the device exposes**

| Tool | What an agent can do with it |
|---|---|
| `i2c_scan`, `i2c_read`, `i2c_write` | Probe a sensor on the Qwiic port while it writes the driver |
| `uart_monitor`, `uart_send` | Watch another board's serial log over the Qwiic/spare UART and react to crashes |
| `wifi_scan`, `ble_scan`, `net_check` | Check the network a device under test is on: RSSI, channel, DHCP/DNS timing |
| `rf_level` (sled) | Confirm a radio under test is actually transmitting |
| `gnss_fix`, `time` | Real position and GPS-accurate time for logs and tests |
| `lora_send`, `lora_listen` | Test or relay on the mesh |
| `notify`, `ask` | Show a message with haptics; ask a yes/no question answered with A or B |

**Uses**
- **Agent companion on the desk.** Long builds, test runs and agent tasks report progress to the always-on display; done or failed buzzes the device. "Needs your input" shows the question, and A/B answers simple yes/no prompts from your own agent session.
- **Hardware in the loop for agentic development.** A coding agent writing firmware for another board can scan its I2C bus, read its UART and check its radio through Signal Scout, so it tests against real hardware instead of guessing.
- **Standing rules in plain language.** "Buzz me if the lab Wi-Fi drops", "log RF here overnight and summarise in the morning", "tell me when the build server goes quiet". The agent writes them as Lua rules; they run on the device without a connection.
- **Daily helper.** Calendar glance, timers, weather, reminders and mesh messages, from the same chat.

**How**
- Transport: USB-C (MCP over serial, no network needed) or Wi-Fi; pairing code shown on the screen.
- Build: ESP-Claw is ESP-IDF. Either move SignalOS to ESP-IDF with Arduino as a component, or ship Agent mode as a second firmware image selected over OTA. PSRAM budget to measure: display buffers plus LVGL plus ESP-Claw within 8 MB.
- Safety: tools that write (I2C write, UART send, LoRa send) need confirmation on the device by default; SOS and the safety features never depend on the agent.

## Needs hardware (sleds or a board revision)

The sled connector is the expansion path; the sled ID EEPROM is already wired so the base can tell which sled is attached.

| Want | Needs |
|---|---|
| True compass heading | Magnetometer |
| Identify frequencies, spectrum view | SDR sled |
| 5 GHz without the sled | ESP32-C5 class base radio |
| NFC, RFID, infrared | Additional sled hardware |
| Voice notes, audio | Microphone and speaker |
| Messaging with no mesh peers in range | Satellite module (brings a subscription back) |

## Out of scope

No deauthentication, jamming or spoofing. Receive-only analysis plus the unit's own LoRa traffic is what makes the instrument credible for installers.

## Suggested demo order

1. Meshtastic compatibility: one device joins an existing network.
2. Fall detection with auto-SOS: safety with no subscription.
3. Wi-Fi site-survey heat map: a pro diagnostic.
4. Agent mode: Claude Code scans a sensor's I2C bus through Signal Scout and buzzes you when the build is done.

None of them needs new hardware.
