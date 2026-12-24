// Runs web/signalos.wasm without a browser: it must start, survive a wrong clock, look different in every face
// on every kind of screen, and come back after being switched off. Usage: node tools/check_web.mjs
import fs from 'fs'; import crypto from 'crypto';
let mem, last = '', bad = 0; const wasi = new Proxy({ fd_write(f, p, n, w) { const v = new DataView(mem.buffer); let t = 0; for (let i = 0; i < n; i++) t += v.getUint32(p + i * 8 + 4, true); v.setUint32(w, t, true); return 0; } }, { get: (o, k) => o[k] || (() => 0) });
const { instance } = await WebAssembly.instantiate(fs.readFileSync(new URL('../web/signalos.wasm', import.meta.url)), { wasi_snapshot_preview1: wasi }); const ex = instance.exports; mem = ex.memory; ex._initialize && ex._initialize();
const A = 16, B = 32, SIDE = 64, SOS = 128, DOWN = 2, RIGHT = 8;
const run = ms => { for (let t = 0; t < ms; t += 20) { ex.ss_step(20); const p = ex.ss_frame(); if (p) last = crypto.createHash('md5').update(new Uint8Array(mem.buffer, p, 368 * 448 * 4)).digest('hex'); } };
const key = (k, after = 500, down = 80) => { ex.ss_keys(k); run(down); ex.ss_keys(0); run(after); };
const check = (ok, what) => { console.log((ok ? 'ok    ' : 'WRONG ') + what); if (!ok) bad++; };
const faces = what => { const r = []; for (let f = 0; f < 4; f++) { ex.ss_wear(f); run(1000); r.push(last); } ex.ss_wear(0); run(600); check(new Set(r).size === 4, what + ': every face looks different'); };
ex.ss_init(1798000000, -420, 1); const t0 = performance.now(); ex.ss_step(-10); ex.ss_step(4294967286); check(performance.now() - t0 < 5000, 'a wrong clock does not lock it up');
run(3000); faces('first question'); key(A, 1500); faces('choosing a face'); key(RIGHT); faces('choosing a face, after Right'); ex.ss_wear(0); run(300); key(A, 800); faces('Home');
key(SIDE); faces('Quick panel'); key(B); key(SOS, 2500, 2400); faces('your SOS'); key(SOS, 800, 2400); faces('SOS stopped'); key(A, 900); ex.ss_friend(2); run(1500); faces("a friend's SOS"); key(B, 800);
key(SIDE); for (let i = 0; i < 8; i++) key(DOWN, 200); key(RIGHT, 300); key(A, 500); key(A, 2500); check(ex.ss_brightness() === 0, 'switches off'); run(3000); check(ex.ss_brightness() === 0, 'stays off'); key(A, 700); check(ex.ss_brightness() > 0, 'any button starts it again'); run(3000);
key(SOS, 1000, 2400); ex.ss_world(11, 1); run(3000); check(ex.ss_led() !== undefined, 'survives a crash'); faces('SOS goes on after a crash'); process.exit(bad ? 1 : 0);
