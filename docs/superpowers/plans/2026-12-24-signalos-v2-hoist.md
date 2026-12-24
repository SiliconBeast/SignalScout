# SignalOS 2 (Hoist) implementation plan

**Goal:** replace the 1.1 interface with SignalOS 2 in the Hoist face, and add the mesh, SOS and storage behaviour its screens depend on.

**Architecture:** services keep talking to the UI through `Bus` only. Pure code turns events into a model (`Vm`), the model into a `View` (what a screen says and does), and a face turns a `View` into a display list. A small renderer draws only what changed. Sentence, Traces and Ember will be extra faces on the same views.

**Spec:** the approved SignalOS 2 design (project doc `SignalOS_v2_Design.md`) and the SignalOS canvas.

## Constraints
- Screen 368 x 448. Text 17 px or larger. Touch targets 44 px or larger. Every action works with buttons alone.
- Only small things move. No full-screen fades.
- Services never draw, the UI never touches a driver.

## Tasks
1. **Mesh**: `ACK`, `ASK_POS`, `HELLO`; retries (3 tries, 8 s apart) with delivery state; random first message id; last known place with its age in `Position`; mesh on/off, SOS forces it on; siren mute. Tests in `test_core`.
2. **Inside storage**: `IFlash` (NVS on the device); settings, places, networks, friend names, last position; one-time import from the card. Tests.
3. **Other services**: rename a place, find one device, remembered Bluetooth devices, save power, level zero, log counts, faults, rolled-back notice. Tests.
4. **Renderer** `ss_gfx`: exact-area polygon fill, outline font (Archivo), display list with dirty rectangles. Tests.
5. **Model and rules** `ss_os`: `Vm`, wording, Home order, notifications, stay-awake rules. Tests.
6. **Hoist**: layouts, then every screen, buttons and touch, SOS.
7. **States**: a simulator run that forces every state and writes one picture each.
8. **Browser simulator**, docs, ESP32-S3 build.

## Review focus
- A friend restarts and their first messages must not be dropped as duplicates.
- A text whose confirmation is lost must not appear twice.
- SOS with the mesh off, the radio failing at first, no GPS ever, or the card missing.
- A place list or settings file damaged or from version 1.1.
- Long names, non-English letters and empty names on every screen.
