# Changelog

All notable changes are listed here. Versions follow `SS_FW_VERSION` in `firmware/include/board.h`.

## Unreleased

- SignalOS 2 (firmware 2.0.0): a new interface from scratch with its own renderer. LVGL is no longer used.
- Four faces: Hoist, Sentence, Traces and Ember. Pick one at first start or in Setup, or let it switch by itself: most of the day, on known Wi-Fi, out walking, after dark.
- Mesh: messages are answered, repeated up to three times, and shown as delivered or not. Ask for and send positions. Names for friends. The mesh can be turned off; SOS turns it on.
- SOS: sends the last known place and its age without GPS, shows who it reached and who is coming, siren can be muted, retries a silent radio.
- Settings, places, names and networks are kept inside the device instead of on the card.
- Find one network or Bluetooth device by strength; new Bluetooth devices are marked.
- Fixed: messages from a friend who had just restarted could be ignored; the pressure forecast could announce a storm before the height was known; Sweep could say "unexplained" before the first Wi-Fi scan; long Wi-Fi passwords were cut.

- Repository housekeeping: contribution guides, issue and pull request templates, and docs.

## 1.1.0

- Current firmware version at the time this changelog was started. See the git history and release notes for details.
