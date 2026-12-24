# Screenshots

Every state the device can be in, rendered by the simulator from the code that runs on the device:

```sh
cd firmware
pio run -e sim
.pio/build/sim/program --shots ../docs/screenshots
```

`tools/contact_sheet.py` tiles them into `sheet_N.png` (ignored by git).
