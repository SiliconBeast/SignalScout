# Known limitations

- Nothing has run on the real boards yet.
- The display driver assumes a CO5300 controller at 368 x 448 (TOH204XVT-01CG) with a 16-column offset. The offset is not confirmed by a datasheet.
- Speed, battery life and touch have not been measured.
- The automatic face after dark works from the sun's position, so it needs the time; without a GPS place it uses 20:00 to 07:00.
- "New here" in Bluetooth is a hint: phones and many tags change their address and are never marked.
- "Reached" during SOS means the other device answered, not that a person has seen it.
- The Sweep detector is broadband and uncalibrated until the constants in the sled sketch are set against a known source.
- The navigation arrow uses GPS course over ground, so it only settles while moving. There is no magnetometer.
- Messages are canned quick replies; there is no keyboard.
- Touch assumes an CST820 (or FT3168) controller with axes matching the panel.
- Over-the-air updates need a published release.
- LoRa settings target the 902 to 928 MHz band (Canada/US).
