# Tools

| Script | Purpose |
|---|---|
| `gen_pins.py` | Generate `firmware/include/pins.h` and `docs/PINMAP.md` from the KiCad boards |
| `sync_shared.py` | Copy the shared protocol source into the sled sketch (`--check` to verify) |
| `gen_vectors.py` | Regenerate `tests/vectors/*.csv` from the Python reference implementations |
| `gen_outlines.py` | Turn the font, numerals and icons into the outlines SignalOS draws |
| `contact_sheet.py` | Tile screenshots into contact sheets |
| `make_image.py` | One file with bootloader, partition table and SignalOS, for a blank board |
| `make_release.py` | Write the OTA manifest for a release |
| `build_web.sh` | Build the browser simulator (needs `ziglang`) |
| `check_web.mjs` | Run the browser simulator in Node: starts, every face differs, switches off and on |
| `pack_web.py` | Put the browser simulator into one HTML file |
