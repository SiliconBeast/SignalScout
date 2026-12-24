#!/usr/bin/env python3
"""One self-contained page: puts web/signalos.wasm inside web/index.html. Usage: tools/pack_web.py out.html"""
import base64, os, sys
r = os.path.join(os.path.dirname(__file__), '..', 'web'); h = open(os.path.join(r, 'index.html'), encoding='utf-8').read(); w = base64.b64encode(open(os.path.join(r, 'signalos.wasm'), 'rb').read()).decode()
i = h.rindex('<script>'); open(sys.argv[1], 'w', encoding='utf-8').write(h[:i] + '<script type="text/plain" id="wasm">' + w + '</script>\n' + h[i:])
