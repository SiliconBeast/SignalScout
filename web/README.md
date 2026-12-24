# Browser simulator

`index.html` and `signalos.wasm` run the real SignalOS UI, compiled to WebAssembly, inside a clickable device frame.

```sh
python3 -m http.server -d web 8000
```

Open http://localhost:8000. Turn it off, crash it, fill the card or empty the battery with the buttons beside it. Rebuild the wasm with `tools/build_web.sh` (needs `pip install ziglang`), then check it with `node tools/check_web.mjs`.
