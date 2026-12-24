# SignalOS 2

The interface of Signal Scout. Everything in it is drawn for this product: icons, numerals, shapes, movement and flow.

![Home](screenshots/010_home_everyday.png) ![A message](screenshots/023_alert.png) ![On the way](screenshots/081_go.png) ![SOS](screenshots/164_sos_reached.png)

## Ideas behind it

1. **What matters comes first.** Something that needs you, then something running, then your own three flags. Every face keeps that order.
2. **Every action works with buttons and with touch.**
3. **Honest.** It says where a number comes from and what is missing. Sweep says "Not Wi-Fi", never "bug found". "Reached Sam" means Sam's device answered; "Sam is coming" means Sam pressed the button.
4. **SOS cannot be locked out.** It works from any screen, locked, with the mesh turned off and without GPS.
5. **Quiet.** One banner per tool every 45 s, small news only on Home, the rest in "What you missed".

## Faces

| Face | How it talks | What the A button does is |
|---|---|---|
| Hoist (default) | Flags on a rope. A swallowtail needs you, a square is information, a pennant is a tool or a way to go | amber |
| Sentence | Tells you in words. Bright words are facts and can be tapped, quiet words hold them together | the word in the block |
| Traces | One unbroken line per signal, and the line draws the thing it is about. One colour per tool | the coloured line |
| Ember | Red and dim, for the dark. Solid shapes; brighter means closer, stronger or lit. The torch starts red | the filled shape |

![Hoist](screenshots/073_places.png) ![Sentence](screenshots/sentence/073_places.png) ![Traces](screenshots/traces/073_places.png) ![Ember](screenshots/ember/073_places.png)

All four show the same screens with the same data, and the buttons do the same things. That includes start-up, the first question, SOS and switching off. SOS is red and says the same words in every one.

![Hoist](screenshots/161_sos.png) ![Sentence](screenshots/sentence/161_sos.png) ![Traces](screenshots/traces/161_sos.png) ![Ember](screenshots/ember/161_sos.png)

Choose a face at first start or in Setup > Face: Left and Right show each one on your own Home, A uses it. "By itself" switches for you: most of the day, on known Wi-Fi, out walking without Wi-Fi, and after dark (from the sun where you are). It only changes while the screen is dimmed, never while you use it.

## Buttons

See [CONTROLS.md](CONTROLS.md).

## Home

First start asks what the device is for. The answer picks the three flags; Setup changes them.

| Use | Flags |
|---|---|
| Every day | Friends, weather, nearest place |
| Fixing Wi-Fi | Best channel, Bluetooth, logging |
| Outdoors | Nearest place, weather, friends |
| Finding signals | Sweep, Bluetooth, Wi-Fi |

What needs you takes the top flag, what is running (walking to a place, a download) takes the bottom one, your own flags fill the rest.

## What may interrupt

Order: your own SOS, a friend's SOS, battery at 5 %, a message, arriving, a new signal, an update. Nothing covers your own SOS. With the torch on, or locked, news waits and only buzzes. A friend's SOS wakes the device even when locked. A banner that drops in while you are pressing buttons ignores A for the first 1.2 s.

The screen stays on in Air, Bluetooth, Sweep, Find, Level, Torch, SOS, Share and while downloading. On the way dims but keeps the arrow. Everything else goes to the dim clock.

## Tools

| Tool | What it does |
|---|---|
| Air | Networks, one network, the best of channels 1, 6 and 11 |
| Bluetooth | Devices nearby. "New here" means an address that does not rotate and that this device never met |
| Find | Follows one network or device by its strength |
| Sweep | Broadband level from the sled, compared with what the visible Wi-Fi and Bluetooth explain |
| Go | Where I am, places (16), the way back. The arrow aims only while you walk: there is no compass |
| Mesh | Messages, who is near, replies with "got it" or "no answer", send or ask for a position |
| Sky | Forecast online, or from the air pressure when offline |
| Ask | Shortcuts written as questions |
| Level, Torch, Share, Updates, Setup | |

Position is sent only when you press it. When a friend asks, you decide.

## Share (phone page)

Share starts a hotspot `SignalScout-XXXX` and shows a code to join it. `http://192.168.4.1` then offers your name, friends' names, place names, Wi-Fi networks, the files on the card, all settings and a firmware upload. It runs only on this hotspot, never on a joined network.

## What is kept where

| Inside the device | On the card |
|---|---|
| Settings, places, friends' names, Wi-Fi networks, last known place, met Bluetooth devices | `sweep.csv`, `track.csv`, `mesh.csv` |

`settings.txt`, `waypoints.csv` and `wifi.txt` from firmware 1.1 are read from the card once.

Setup > Wi-Fi > Known networks forgets a network. Setup > About > Erase everything clears all of the left column and starts like new; the card is not touched. Deleting a place asks first.

## Switching off, and when something goes wrong

- Turn off shows a short goodbye before the power goes. A friend's SOS in that second keeps it on. Nothing switches off or restarts during your own SOS.
- Battery empty (under 1 % and under 3.3 V for 20 s): it says so and switches off by itself. With SOS on it keeps sending until the end.
- If it crashes it starts again and says so. An SOS that was on goes on by itself; after a normal start it does not.
- A card that is full or broken, a hotspot that does not start and parts that do not answer each have their own message.

## Loading it

SignalOS is the whole software of the base board: FreeRTOS, the drivers, the services, the interface and the updater are one program. There is nothing else to install on it.

| | File | How | Keeps your data |
|---|---|---|---|
| First time, or a bricked board | `signalos-<version>-install.bin` | USB-C, written to address 0 | no |
| Every version after that | `firmware.bin` | by itself over Wi-Fi, or from the phone page in Share | yes |

The install file holds the bootloader, the partition table and SignalOS. Write it with `esptool.py --chip esp32s3 write_flash 0x0 signalos-<version>-install.bin`, or in Chrome or Edge at <https://espressif.github.io/esptool-js/> with flash address `0x0`. If the board does not show up, hold BOOT, tap EN, release BOOT.

| Flash (16 MB) | Size | |
|---|---|---|
| Bootloader and partition table | 64 KB | written once |
| Settings | 20 KB | places, friends, networks, settings |
| Slot 1 and slot 2 | 6.25 MB each | the running version and the one before or after it |
| Free | 3.4 MB | |

The UNO Q in the sled has its own two programs and does not run SignalOS: a sketch on its STM32 and a Python app on its Linux side, both loaded with Arduino App Lab from `sled/signalscout_sled`.

## Updates

1. Each release publishes `firmware.bin` and `manifest.json`.
2. The device fetches the manifest over TLS and offers the update if it is newer and the running version is at least `min_version`.
3. The download goes to the spare slot. Size and SHA-256 are checked, then ESP-IDF validates the image.
4. If the new version does not run for 30 s, the bootloader goes back to the old one and SignalOS says so. Holding B for 3 s at power-on goes back by hand.
5. Nothing installs or restarts during SOS, and downloading needs 15 % battery or a cable.
6. After an update it says once that the new version is on.

## How it is built

`Event`s from the services go into a model (`vm`), the model into a `View` (what a screen says and does, `screens.cpp`), and a face draws the `View` (`hoist.cpp`, `sentence.cpp`, `traces.cpp`, `ember.cpp`; `shared.cpp` has what they share, such as fitting words). `ui.cpp` handles buttons, touch, interruptions and sleep. A new face is one more function that draws a `View`, plus a line in `draw_face`.

The renderer (`ss_gfx`) keeps a list of shapes and words. Each frame it compares the list with the last one and redraws only what changed, in 40-row bands. Letters, numerals and icons are outlines filled at any size, about 260 KB for everything; there are no bitmaps and no widget library. Regenerate them with `tools/gen_outlines.py`.
