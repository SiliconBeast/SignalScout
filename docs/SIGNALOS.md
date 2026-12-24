# SignalOS 2

The interface of Signal Scout. Everything in it is drawn for this product: icons, numerals, shapes, movement and flow.

![Home](screenshots/010_home_everyday.png) ![A message](screenshots/023_alert.png) ![On the way](screenshots/081_go.png) ![SOS](screenshots/164_sos_reached.png)

## Ideas behind it

1. **Flags on a rope.** The default face, Hoist, hangs what matters as flags. The shape says what kind of thing it is: a swallowtail needs you, a square is information, a pennant is a tool or a way to go. Amber is what the A button does.
2. **Every action works with buttons and with touch.**
3. **Honest.** It says where a number comes from and what is missing. Sweep says "Not Wi-Fi", never "bug found". "Reached Sam" means Sam's device answered; "Sam is coming" means Sam pressed the button.
4. **SOS cannot be locked out.** It works from any screen, locked, with the mesh turned off and without GPS.
5. **Quiet.** One banner per tool every 45 s, small news only on Home, the rest in "What you missed".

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

## Updates

1. Each release publishes `firmware.bin` and `manifest.json`.
2. The device fetches the manifest over TLS and offers the update if it is newer and the running version is at least `min_version`.
3. The download goes to the spare slot. Size and SHA-256 are checked, then ESP-IDF validates the image.
4. If the new version does not run for 30 s, the bootloader goes back to the old one and SignalOS says so. Holding B at power-on goes back by hand.
5. Nothing installs or restarts during SOS.

## How it is built

`Event`s from the services go into a model (`vm`), the model into a `View` (what a screen says and does, `screens.cpp`), and a face draws the `View` (`hoist.cpp`). `ui.cpp` handles buttons, touch, interruptions and sleep. More faces (Sentence, Traces, Ember) are further drawings of the same views.

The renderer (`ss_gfx`) keeps a list of shapes and words. Each frame it compares the list with the last one and redraws only what changed, in 40-row bands. Letters, numerals and icons are outlines filled at any size, about 87 KB for everything; there are no bitmaps and no widget library. Regenerate them with `tools/gen_outlines.py`.
