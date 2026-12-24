// Traces: every signal is one unbroken line, and the line draws the thing it is about.
// One colour per tool. What is lit has the coloured line, the rest is grey.
#include "face.h"
#include "qr.h"
#include <math.h>
#include <stdlib.h>
namespace ss { namespace os {
using namespace gfx; using namespace face;
namespace {
const uint32_t WH = 0xd5d8da, GL = 0x596068, PL = 0x121416, DG = 0x9aa0a6, RED_ = 0xe0604e, AMB = 0xd9a441;
const uint32_t AIR = 0xcfb458, BT = 0xc98f55, SWP = 0xc873b4, GO_ = 0x6fbd87, MSH = 0x5fb3c8, SKY = 0x8d9bc9;
uint32_t channel(uint8_t icon) { switch (icon) { case IC_AIR: case IC_TORCH: return AIR; case IC_BT: case IC_SHARE: return BT; case IC_SWEEP: return SWP; case IC_GO: case IC_LEVEL: return GO_; case IC_MESH: case IC_UPDATE: return MSH; case IC_SKY: return SKY; case IC_POWER: return AMB; case IC_SOS: return RED_; default: return WH; } }

struct Pen { // builds one line, left to right
  float q[2 * 200]; int n = 0;
  void to(float x, float y) { if (n < 200) { q[2 * n] = x; q[2 * n + 1] = y; n++; } }
  static float wide(uint8_t k, float s) { const int16_t* p = POINTS + OVER[k].off; int m = 0; for (int i = 0; i < p[0]; i++) if (p[1 + 2 * i] > m) m = p[1 + 2 * i]; return m * s / 1000; }
  void shape(uint8_t k, float x, float y, float s) { if (k >= SIL_COUNT) return; const int16_t* p = POINTS + OVER[k].off; for (int i = 0; i < p[0]; i++) to(x + p[1 + 2 * i] * s / 1000, y + p[2 + 2 * i] * s / 1000); }
  void draw(List& l, float w, uint32_t c, float upto = 1) { l.line(q, n, w, c, upto); }
};
// a needle standing with its lowest point on the line
void needle(List& l, float cx, float base, float s, float deg, float w, uint32_t c, float upto = 1, float x0 = 0, float x1 = W) {
  static const float A[4][2] = {{0, -48}, {38, 42}, {0, 24}, {-38, 42}}; float r = deg * .01745329f, k = s / 100, x[4], y[4]; int lo = 0; for (int i = 0; i < 4; i++) { x[i] = cx + k * (A[i][0] * cosf(r) - A[i][1] * sinf(r)); y[i] = k * (A[i][0] * sinf(r) + A[i][1] * cosf(r)); if (y[i] > y[lo] + .5f || (y[i] > y[lo] - .5f && x[i] < x[lo])) lo = i; }
  Pen p; float d = base - y[lo]; p.to(x0, base); for (int i = 0; i <= 4; i++) p.to(x[(lo + i) % 4], y[(lo + i) % 4] + d); p.to(x1, base); p.draw(l, w, c, upto);
}
void trace(List& l, uint8_t k, float right, float y, float s, float w, uint32_t c, float upto = 1, float x0 = 0, float x1 = W) { if (k == IC_GO) { needle(l, right - .4f * s, y, s, 0, w, c, upto, x0, x1); return; } Pen p; p.to(x0, y); p.shape(k, right - Pen::wide(k, s), y, s); p.to(x1, y); p.draw(l, w, c, upto); }
void flat(List& l, float y, float w, uint32_t c, float x0 = 0, float x1 = W) { const float q[] = {x0, y, x1, y}; l.line(q, 2, w, c); }
float cut(List* l, const char* s, float x, float base, float h, float w, uint32_t c) { // digits with cut corners
  float x0 = x; for (; *s; s++) { char ch = *s; if ((unsigned char)ch == 0xC2) continue; if ((unsigned char)ch == 0xB0) ch = 'o'; const char* q = strchr(STROKE_CHARS, ch); if (!q) continue; const Stroke& d = CUT_DIGITS[q - STROKE_CHARS]; if (l) l->stroke(d.p, x, base, h / 1000, h / 1000, w, c); x += d.adv * h / 1000; } return x - x0 - .24f * h;
}
float cut_w(const char* s, float h) { return cut(nullptr, s, 0, 0, h, 0, 0); }
float hum(float i, float t) { return .6f * sinf(i * 1.9f + t) + .4f * sinf(i * 3.7f - t * 1.6f); } // a quiet, regular noise
void buzz(Pen& p, float x0, float x1, float y, float amp, float t) { for (float x = x0; x <= x1; x += 6) p.to(x, y - amp * hum(x * .25f, t) * (.35f + .65f * sinf((x - x0) / (x1 - x0) * 3.1416f))); }

void head(P& p, const char* t, uint32_t c, const char* r = "") {
  float rw = r[0] ? text_width(F_MONO, 19, r) : 0; squeeze(p.l, 16, 12, 336 - (rw ? rw + 12 : 0), 22, 18, t, c, F_MONO, LEFT, 28); if (r[0]) p.l.text(352, 13, 19, r, WH, F_MONO, RIGHT, 26);
  if (p.v.back) p.h.add(0, 0, 230, 52, HIT_BACK);
}
void key(P& p, int i, int x, int y, int w, int h, float size, uint32_t c) { bool on = p.v.sel == i; p.l.rect(x, y, w, h, PL); if (on) p.l.rect(x, y - 2, w, 5, c); squeeze(p.l, (float)x + 16, (float)y + ((float)h - size * 1.2f) / 2 + 1, (float)w - 24, size, 17, p.v.it[i].big, on ? c : WH, F_MONO); }
void foot(P& p, uint32_t c, int b = -1) {
if (b < 0) b = p.v.body_items();
  int n = p.v.n - b; if (n < 1) return; if (n > 2) n = 2;
  if (n == 1) { key(p, b, 0, 386, W, 62, 22, c); p.h.add(0, 380, W, 68, b); return; }
  float u = text_width(F_MONO, 21, p.v.it[b].big) + 30, v = text_width(F_MONO, 21, p.v.it[b + 1].big) + 30; int w = (int)(364 * u / (u + v)); if (w < 112) w = 112; if (w > 252) w = 252;
  key(p, b, 0, 386, w, 62, 21, c); key(p, b + 1, w + 4, 386, W - 4 - w, 62, 21, c); p.h.add(0, 380, w + 2, 68, b); p.h.add(w + 2, 380, W - 2 - w, 68, b + 1);
}
void more(List& l, int y0, int y1, int first, int vis, int n) { if (n <= vis) return; float h = (float)(y1 - y0); l.rect(364, y0, 4, (int)h, PL); l.rect(364, y0 + (int)(h * first / n), 4, (int)(h * vis / n), DG); }
// a line through the last readings, newest at the right edge
void history(List& l, const int8_t* s, int n, int cap, float y, float h, float w, uint32_t c) { if (n < 1) return; Pen p; float st = 368.f / (cap - 1), x0 = 368 - (n - 1) * st; if (x0 > 0) p.to(0, y); if (x0 > 20) p.to(x0 - 8, y); for (int i = 0; i < n && i < 40; i++) { float v = (s[i] + 95) / 65.f; v = v < 0 ? 0 : v > 1 ? 1 : v; p.to(x0 + i * st, y - h * v); } p.draw(l, w, c); }

// ---------------------------------------------------------------- Home and the dim clock
void home(P& p) { // what needs you is open, the other two wait below
  const View& v = p.v; List& l = p.l; cut(&l, v.num, 16, 68, 54, 6, WH); flat(l, 80, 4, WH); l.text(352, 5, 18, v.small, DG, F_MONO, RIGHT, 22); l.text(352, 28, 18, v.right, WH, F_MONO, RIGHT, 22); char x[52]; snprintf(x, sizeof x, "%s%s%s", v.extra[0], v.extra[0][0] && v.extra[1][0] ? " " : "", v.extra[1]); if (x[0]) l.text(352, 51, 17, x, RED_, F_MONO, RIGHT, 21);
  p.h.add(0, 0, 236, 84, HIT_TOOLS); p.h.add(236, 0, 132, 84, HIT_QUICK); if (v.n < 1) return; int s = v.sel < v.n ? v.sel : 0; const Item& t = v.it[s]; uint32_t c = t.tone == RED ? RED_ : channel(t.icon);
  uint8_t k = t.icon == IC_MESH && t.shape == SWALLOW ? (uint8_t)SIL_PERSON : silhouette(t.icon, t.small); trace(l, k, 340, 234, 92, 6, c, ease_out((float)v.age / 600)); squeeze(l, 16, 92, 220, 43, 25, t.big, c, F_MONO, LEFT, 50); l.para(16, 148, 212, 20, t.small, WH, F_MONO, 26, 3);
  l.rect(0, 242, 232, 56, PL); l.rect(0, 240, 232, 5, c); l.text(16, 256, 23, t.act == A_SAVE ? "Save" : t.tone == AMBER && t.icon == IC_MESH ? "Read" : "Open", c, F_MONO, LEFT, 28); l.rect(236, 242, 132, 56, PL); l.text(252, 256, 23, "Next", WH, F_MONO, LEFT, 28); p.h.add(0, 88, 232, 212, s); p.h.add(232, 88, 136, 212, HIT_NEXT);
  for (int i = 1; i < 3 && i < v.n; i++) { int j = (s + i) % v.n; const Item& q = v.it[j]; float y = 366.f + (i - 1) * 74; uint32_t d = q.tone == RED ? RED_ : channel(q.icon); trace(l, silhouette(q.icon, q.small), 344, y, 44, 5, d); squeeze(l, 16, y - 42, 250, 26, 19, q.big, d, F_MONO, LEFT, 32); p.h.add(0, (int)y - 64, W, 72, j); }
}
void dim(P& p) {
  const View& v = p.v; List& l = p.l; const uint32_t g = 0x8a8d92, d = 0x5c6066; static const int DX[] = {0, 3, 3, 0}, DY[] = {0, 0, 4, 4}; l.shift((float)DX[v.pick & 3], (float)DY[v.pick & 3]); cut(&l, v.num, 28, 158, 86, 5, g); flat(l, 168, 4, g, -8, W + 8);
  if (v.tone == 1) { l.shift(0, 0); l.text(16, 206, 32, "Locked", WH, F_MONO, LEFT, 40); l.para(16, 252, 336, 20, "Slide the switch on the side to unlock. SOS still works.", DG, F_MONO, 28, 4); }
  else if (v.tone == 2) { float x = 14 + 340 * v.level; flat(l, 300, 12, 0x25282c, 14, 354); flat(l, 300, 12, AMB, 14, fmaxf(x, 15)); l.text(16, 232, 40, v.right, g, F_MONO, LEFT, 48); l.text(352, 246, 21, v.big, g, F_MONO, RIGHT, 28); }
  else { Pen q; q.to(-8, 292); for (int i = 0; i < 3 && i < v.n; i++) { uint8_t k = silhouette(v.it[i].icon, v.it[i].small); q.shape(k, 60.f + i * 122 - Pen::wide(k, 48) / 2, 292, 48); } q.to(W + 8, 292); q.draw(l, 4, d); for (int i = 0; i < 3 && i < v.n; i++) { bool need = v.it[i].tone == AMBER || v.it[i].tone == RED; squeeze(l, 60.f + i * 122, 304, 114, 19, 17, v.it[i].val, need ? WH : g, F_MONO, CENTER, 26); } }
  l.text(18, 400, 19, v.small, g, F_MONO); l.text(348, 400, 19, v.right, g, F_MONO, RIGHT); l.shift(0, 0);
}

// ---------------------------------------------------------------- shared layouts
void say(P& p) {
  const View& v = p.v; List& l = p.l; uint32_t c = v.tone == RED ? RED_ : channel(v.icon); head(p, v.title, c, v.right); const float y = 158;
  if (v.blink) { Pen q; q.to(0, y); q.to(52, y); buzz(q, 60, 330, y - 34, 30, (float)v.age / 260); q.to(338, y); q.to(368, y); q.draw(l, 6, c); } else trace(l, silhouette(v.icon, v.title), 340, y, 92, 6, c, ease_out((float)v.age / 500));
  float z = fit_size(v.big, 338, 1, 36, 28, F_MONO); if (wraps(v.big, 338, z, F_MONO) > 1) z = fit_size(v.big, 338, 2, 36, 24, F_MONO); float lh = roundf(z * 1.25f); int n = l.para(16, 172, 340, z, v.big, WH, F_MONO, lh, 2); float b = 180 + n * lh; l.para(16, b, 338, 19, v.body, DG, F_MONO, 26, (int)((382 - b) / 26)); foot(p, c, 0);
}
void stack(P& p) {
  const View& v = p.v; List& l = p.l; uint32_t c = channel(v.icon); int b = v.body_items(), end = v.n > b ? 372 : 440, y0 = 48, vis = b < 4 ? b : 4; if (b && v.it[0].has_deg && vis > 3) vis = 3; if (b > 4 && v.n == b) vis = 5; if (vis < 1) vis = 1;
  int h = (end - y0) / vis; if (h > 110) h = 110; int first = window(b, vis, v.sel < b ? v.sel : b - 1); head(p, v.title, c, v.right);
  for (int i = 0; i < vis && first + i < b; i++) {
    const Item& t = v.it[first + i]; float y = (float)(y0 + (i + 1) * h) - 4; bool on = v.sel == first + i, alarm = t.tone == RED; uint32_t own = v.icon == IC_ASK || v.icon == IC_MESH ? channel(t.icon == IC_NONE ? v.icon : t.icon) : c, k = alarm ? RED_ : on ? own : GL, tc = alarm ? RED_ : on ? own : WH; float s = fminf(66, h - 18.f), tw = 336;
    if (t.has_deg) { needle(l, 300, y, 74, t.deg, on ? 6 : 5, k); tw = 236; } else { uint8_t q = v.icon == IC_MESH && t.icon == IC_MESH ? (uint8_t)SIL_PERSON : silhouette(t.icon, t.big); trace(l, q, 346, y, s, on ? 6 : 5, k); tw = 330 - Pen::wide(q, s) - 8; }
    if (t.small[0]) { squeeze(l, 16, y - 68, tw, t.has_deg ? 36 : 26, 20, t.big, tc, F_MONO, LEFT, t.has_deg ? 42 : 34); squeeze(l, 16, y - (t.has_deg ? 28 : 34), tw, 19, 17, t.small, on ? tc : DG, F_MONO, LEFT, 24); }
    else { float z = 23; int k2 = wraps(t.big, tw, z, F_MONO); if (k2 > 2) z = 20; l.para(16, y - (k2 > 1 ? 64 : 42), tw, z, t.big, tc, F_MONO, 28, 2); }
    p.h.add(0, (int)y - h + 4, W, h, first + i);
  }
  more(l, y0 + 6, y0 + vis * h, first, vis, b); foot(p, c);
}
void tiles(P& p) {
  List& l = p.l; for (int i = 0; i < p.v.n; i++) { int j = i % 2, x = j * 186; float y = 66.f + (i / 2) * 75; bool on = p.v.sel == i && p.v.lit; uint32_t c = on ? channel(p.v.it[i].icon) : GL; trace(l, p.v.it[i].icon, (float)x + 176, y, 42, on ? 6 : 4, c, 1, (float)x, (float)x + 182); l.text((float)x + 14, y - 34, 18, p.v.it[i].big, on ? c : WH, F_MONO, LEFT, 26); p.h.add(x, (int)y - 62, 184, 74, i); }
}
void quick(P& p) { // a switch that is on has jumped up
  const View& v = p.v; List& l = p.l; static const uint8_t ch[] = {IC_AIR, IC_AIR, IC_TORCH, IC_SWEEP, IC_MESH, IC_MESH, IC_GO, IC_MESH};
  for (int i = 0; i < 8; i++) { const Item& t = v.it[i]; int x = (i % 2) * 186; float y = 54.f + (i / 2) * 58; bool lit = v.sel == i; uint32_t c = t.on ? channel(ch[i]) : GL; if (lit) l.rect(x, (int)y - 48, 182, 52, 0x1e2226); float X = (float)x; if (t.on) { const float q[] = {X, y, X + 132, y, X + 132, y - 26, X + 164, y - 26, X + 164, y, X + 182, y}; l.line(q, 6, 5, c); } else flat(l, y, 5, c, X, X + 182); l.text(X + 12, y - 38, 20, t.big, t.on ? c : lit ? WH : DG, F_MONO, LEFT, 26); p.h.add(x, (int)y - 50, 184, 58, i); }
  bool on = v.sel == 8; float x = 368 * v.it[8].level; if (on) l.rect(0, 246, W, 74, 0x1e2226); flat(l, 306, 10, 0x25282c); flat(l, 306, 10, on ? WH : DG, 0, x); l.text(14, 256, 21, v.it[8].big, WH, F_MONO, LEFT, 28); l.text(354, 257, 18, v.small, DG, F_MONO, RIGHT, 28); p.h.add(0, 246, W, 76, 8);
  for (int i = 0; i < 4 && 9 + i < v.n; i++) { int a = (i % 2) * 186, y = 328 + (i / 2) * 60; key(p, 9 + i, a, y, 182, 56, 19, WH); p.h.add(a, y - 4, 184, 60, 9 + i); }
}
void rows(P& p) {
  const View& v = p.v; List& l = p.l; uint32_t c = v.icon == IC_SETUP ? SWP : channel(v.icon); int step = v.n > 7 ? 49 : v.n > 6 ? 52 : v.n > 5 ? 54 : 56; head(p, v.title, WH, v.right);
  for (int i = 0; i < v.n; i++) { const Item& t = v.it[i]; float y = 46.f + (i + 1) * step - 5; bool on = v.sel == i, st = t.act == A_STEP; uint32_t k = on ? c : WH; if (on) { const float q[] = {0, y, 16, y, 26, y - 7, 36, y, 368, y}; l.line(q, 5, 5, c); } else flat(l, y, 2, 0x2f3439); float ty = y - 38, lw = text_width(F_MONO, 21, t.big);
    if (t.small[0]) { l.text(16, ty, 20, "Use", k, F_MONO, LEFT, 28); squeeze(l, 352, ty, 284, 18, 17, t.small, on ? k : DG, F_MONO, RIGHT, 28); }
    else { l.text(16, ty, 21, t.big, k, F_MONO, LEFT, 28); if (t.val[0]) { float right = st && on ? 330.f : 352.f; squeeze(l, right, ty, right - 16 - lw - (st && on ? 34 : 12), 20, 17, t.val, on ? k : DG, F_MONO, RIGHT, 28);
        if (st && on) { float w = fminf(text_width(F_MONO, 20, t.val), right - 16 - lw - 34), a = right - w - 12, cy = ty + 15; const float q[] = {a, cy - 7, a - 8, cy, a, cy + 7}, r[] = {341, cy - 7, 349, cy, 341, cy + 7}; l.line(q, 3, 4, c); l.line(r, 3, 4, c); } } }
    p.h.add(0, 46 + i * step, W, step, i); }
  int y = 46 + v.n * step + 10; if (v.body[0] && y < 400) l.para(16, (float)y, 338, 18, v.body, DG, F_MONO, 24, (H - 4 - y) / 24);
}
void card(P& p) {
  const View& v = p.v; List& l = p.l; uint32_t c = v.tone == RED ? RED_ : channel(v.icon); int y0;
  if (v.pick) { trace(l, v.icon, 344, 112, 76, 7, c); squeeze(l, 16, 34, 240, 36, 22, v.title, c, F_MONO, LEFT, 44); l.text(16, 78, 18, v.small, DG, F_MONO, LEFT, 24); p.h.add(0, 0, W, 116, HIT_BACK); y0 = 126; }
  else { head(p, v.title, c, v.right); if (v.aimed) needle(l, 300, 164, 104, v.deg, 7, c); else trace(l, silhouette(v.icon, v.title), 344, 154, 84, 7, c); squeeze(l, 16, 58, 218, 42, 22, v.big, WH, F_MONO, LEFT, 50); squeeze(l, 16, 112, 226, 19, 17, v.small, DG, F_MONO, LEFT, 26); y0 = v.aimed ? 184 : 176; }
  int step = v.pick ? (v.n > 4 ? 62 : 70) : v.hint[0] ? 56 : 62; for (int i = 0; i < v.n; i++) { key(p, i, 0, y0 + i * step, W, step - 6, v.pick ? 24 : 22, c); p.h.add(0, y0 + i * step - 3, W, step, i); }
  if (v.hint[0]) l.text(16, 414, 18, v.hint, DG, F_MONO, LEFT, 26);
}

// ---------------------------------------------------------------- radio
void air(P& p) { // the lit network is live, the next ones hum below it
  const View& v = p.v; List& l = p.l; int b = v.body_items(), s = v.sel < b ? v.sel : 0; const Item& t = v.it[s]; bool on = v.sel < b, off = t.tone == DIMMED; uint32_t c = off ? DG : AIR; head(p, v.title, AIR, v.right); float ph = (float)v.age / 300;
  cut(&l, t.val, 14, 118, 62, 7, c); Pen q; q.to(0, 164); q.to(170, 164); buzz(q, 176, 344, 124, off ? 4 : 8 + 30 * fminf(1, fmaxf(0, t.level)), ph); q.to(350, 164); q.to(368, 164); q.draw(l, on ? 7 : 5, c); squeeze(l, 16, 130, 150, 21, 17, t.big, on ? c : WH, F_MONO, LEFT, 28); l.text(352, 172, 18, t.small, DG, F_MONO, RIGHT, 24); l.text(16, 172, 18, off ? "Gone quiet" : strength(atoi(t.val)), DG, F_MONO, LEFT, 24); p.h.add(0, 52, W, 146, s);
  for (int i = 0; i < 3; i++) { int k = s + 1 + i; if (k >= b) { if (!i) l.text(16, 216, 18, "That is all of them", DG, F_MONO, LEFT, 24); break; } const Item& u = v.it[k]; float y = 248.f + i * 58, a = 4 + 16 * fminf(1, fmaxf(0, u.level)); Pen r; r.to(0, y); r.to(196, y); buzz(r, 204, 296, y - a - 4, a, ph + i + 1); r.to(304, y); r.to(368, y); r.draw(l, 4, u.tone == DIMMED ? 0x3a3f45 : GL); squeeze(l, 16, y - 36, 190, 20, 17, u.big, WH, F_MONO, LEFT, 26); l.text(352, y - 36, 20, u.val, WH, F_MONO, RIGHT, 26); p.h.add(0, (int)y - 48, W, 58, k); }
  more(l, 60, 370, s, 4, b); foot(p, AIR);
}
void one(P& p) {
  const View& v = p.v; List& l = p.l; uint32_t c = channel(v.icon); head(p, v.title, c); cut(&l, v.num, 16, 124, 66, 7, WH); float x = 44 + cut_w(v.num, 66); squeeze(l, x, 62, 354 - x, 24, 18, v.big, c, F_MONO, LEFT, 30); squeeze(l, x, 96, 354 - x, 19, 17, v.small, DG, F_MONO, LEFT, 26); history(l, v.series, v.ns, 15, 258, 100, 6, c);
  for (int i = 0; i < 2; i++) { float y = 276.f + i * 48; l.text(16, y, 19, v.extra[i * 2], DG, F_MONO, LEFT, 28); squeeze(l, 352, y, 216, 19, 17, v.extra[i * 2 + 1], WH, F_MONO, RIGHT, 28); if (!i) flat(l, y + 37, 2, 0x2f3439); } foot(p, c);
}
void chan(P& p) { // one line over all thirteen channels; the pointer sits on the best one
  const View& v = p.v; List& l = p.l; head(p, v.title, AIR); l.fit(16, 50, 336, 34, v.big, WH, F_MONO, LEFT, 42); squeeze(l, 16, 96, 338, 19, 17, v.small, DG, F_MONO, LEFT, 26); for (int i = 0; i < 4; i++) l.rect(0, 206 + i * 50, W, 1, 0x24282d); Pen q; q.to(0, 392);
  for (int i = 0; i < 13; i++) { float x = 13 + i * 26.4f, h = 8 + v.bars[i] * 1.75f; q.to(x, 392); q.to(x + 4, 392 - h); q.to(x + 21, 392 - h); q.to(x + 25, 392); char t[4]; snprintf(t, sizeof t, "%d", i + 1); l.text(x + 12.5f, 404, 17, t, i + 1 == v.pick ? WH : DG, F_MONO, CENTER, 24); } q.to(368, 392); q.draw(l, 5, AIR);
  if (v.pick) { float x = 13 + (v.pick - 1) * 26.4f + 12.5f, y = 392 - 8 - v.bars[v.pick - 1] * 1.75f - 14; if (y > 176) { const float a[] = {x, 146, x, y}, b[] = {x - 11, y - 12, x, y, x + 11, y - 12}; l.line(a, 2, 5, WH); l.line(b, 3, 5, WH); } } p.h.add(0, 52, W, 396, HIT_BACK);
}
void bars(P& p) { // pulses: the taller, the closer
  const View& v = p.v; List& l = p.l; head(p, v.title, BT, v.right); int vis = 5, f = window(v.n, vis, v.sel);
  for (int i = 0; i < vis && f + i < v.n; i++) { const Item& t = v.it[f + i]; bool on = v.sel == f + i, fresh = t.shape == SWALLOW, off = t.tone == DIMMED; float y = 122.f + i * 78, lv = t.level < 0 ? 0 : t.level > 1 ? 1 : t.level, h = 8 + 46 * lv; uint32_t c = on ? BT : fresh ? 0x9a7350 : off ? 0x3a3f45 : GL; Pen q; q.to(0, y); q.to(262, y); q.to(262, y - h); q.to(282, y - h); q.to(282, y); q.to(296, y); q.to(296, y - h * .6f); q.to(308, y - h * .6f); q.to(308, y); q.to(322, y); q.to(322, y - h); q.to(342, y - h); q.to(342, y); q.to(368, y); q.draw(l, on ? 6 : 5, c);
    squeeze(l, 16, y - 60, 236, 23, 18, t.big, on ? BT : off ? DG : WH, F_MONO, LEFT, 30); squeeze(l, 16, y - 31, 236, 18, 17, t.small, on ? BT : DG, F_MONO, LEFT, 24); p.h.add(0, (int)y - 68, W, 78, f + i); }
  more(l, 56, 440, f, vis, v.n);
}
void sweep(P& p) { // what is heard against what the known radios explain
  const View& v = p.v; List& l = p.l; head(p, v.title, SWP); cut(&l, v.num, 16, 124, 66, 7, v.ok ? SWP : DG); squeeze(l, 192, 56, 168, 23, 18, v.big, v.ok ? SWP : WH, F_MONO, LEFT, 30); l.para(192, 88, 168, 18, v.body, WH, F_MONO, 24, 4);
for (int i = 0; i < 4; i++) l.rect(0, 218 + i * 40, W, 1, 0x24282d);
  const float base = 366, k = v.ok ? (v.level < 0 ? 0 : v.level > 1 ? 1 : v.level) * 150 : 0, ph = (float)v.age / 280; bool odd = v.tone == RED; if (odd) { const float q[] = {128, base - 40, 142, base - k, 244, base - k, 258, base - 40}; l.poly(q, 4, 0x2a1427); }
  Pen q; for (float x = 0; x <= 120; x += 8) q.to(x, base - 8 - 5 * hum(x * .3f, ph)); for (float x = 140; x <= 246; x += 7) q.to(x, base - (v.ok ? fmaxf(k, 14) : 10) - (v.ok ? 7 : 4) * hum(x * .4f, ph * 1.3f)); for (float x = 264; x <= 368; x += 8) q.to(x, base - 8 - 5 * hum(x * .3f, ph)); q.draw(l, 6, v.ok ? SWP : GL);
  if (v.ok) { for (int i = 0; i < 16; i++) flat(l, base - 40, 4, AIR, 4 + i * 23.f, 14 + i * 23.f); l.text(12, 294, 18, "Expected", AIR, F_MONO, LEFT, 24); l.text(356, 294, 18, v.small, AIR, F_MONO, RIGHT, 24); } foot(p, SWP);
}
void find(P& p) { // the line climbs as you get closer
  const View& v = p.v; List& l = p.l; uint32_t c = v.ok ? SWP : GL; cut(&l, v.num, 16, 104, 82, 8, v.ok ? SWP : DG); float x = 44 + cut_w(v.num, 82); squeeze(l, x, 22, 356 - x, 26, 18, v.big, WH, F_MONO, LEFT, 34); squeeze(l, x, 62, 356 - x, 19, 17, v.title, DG, F_MONO, LEFT, 26); squeeze(l, 16, 128, 338, 19, 17, v.small, DG, F_MONO, LEFT, 26); for (int i = 0; i < 4; i++) l.rect(0, 200 + i * 50, W, 1, 0x24282d);
  history(l, v.series, v.ns, 32, 364, 180, 7, c); foot(p, SWP);
}

// ---------------------------------------------------------------- places
void where(P& p) {
  const View& v = p.v; List& l = p.l; head(p, v.title, GO_, v.right); squeeze(l, 16, 54, 338, 44, 34, v.big, WH, F_MONO, LEFT, 54); squeeze(l, 16, 108, 338, 44, 34, v.body, WH, F_MONO, LEFT, 54); Pen q; q.to(0, 184); q.to(118, 184); q.to(118, 172); q.to(122, 172); q.to(122, 184); q.to(242, 184); q.to(242, 172); q.to(246, 172); q.to(246, 184); q.to(368, 184); q.draw(l, 5, GO_); static const char* N[] = {"Height", "Within", "Speed"};
  for (int i = 0; i < 3; i++) { l.text(14.f + i * 122, 198, 18, N[i], DG, F_MONO, LEFT, 24); squeeze(l, 14.f + i * 122, 226, 108, 22, 17, v.extra[i], WH, F_MONO, LEFT, 28); }
  bool on = v.sel == 0; l.rect(0, 276, W, 94, PL); if (on) l.rect(0, 274, W, 5, GO_); l.text(16, 292, 24, v.it[0].big, on ? GO_ : WH, F_MONO, LEFT, 32); squeeze(l, 16, 328, 338, 19, 17, v.it[0].small, DG, F_MONO, LEFT, 26); p.h.add(0, 268, W, 106, 0); foot(p, GO_);
}
void names(P& p) { const View& v = p.v; List& l = p.l; head(p, v.title, GO_); squeeze(l, 16, 48, 338, 19, 17, v.small, DG, F_MONO, LEFT, 26); for (int i = 0; i < v.n; i++) { int x = (i % 2) * 186, y = 88 + (i / 2) * 76; key(p, i, x, y, 182, 68, 23, GO_); p.h.add(x, y - 4, 184, 76, i); } squeeze(l, 16, 406, 340, 18, 17, v.hint, DG, F_MONO, LEFT, 26); }
void going(P& p) {
  const View& v = p.v; List& l = p.l; bool have = v.num[0] != '-'; uint32_t c = v.aimed ? GO_ : v.ok ? DG : GL; if (have) needle(l, 184, 246, 206, v.deg, v.aimed ? 9 : 6, c); else flat(l, 246, 6, GL);
  if (have && !v.aimed && v.ok) { const float q[] = {173, 50, 184, 38, 195, 50}; l.line(q, 3, 5, DG); } l.text(16, 12, 21, v.right, GO_, F_MONO, LEFT, 28); if (v.hint[0]) l.text(352, 13, 18, v.hint, DG, F_MONO, RIGHT, 26);
  cut(&l, v.num, 18, 358, 72, 8, v.ok ? WH : DG); float x = 44 + cut_w(v.num, 72); squeeze(l, x, 284, 358 - x, 24, 17, v.big, WH, F_MONO, LEFT, 32); squeeze(l, x, 322, 360 - x, 19, 17, v.small, DG, F_MONO, LEFT, 26);
  l.rect(0, 386, 232, 62, PL); squeeze(l, 16, 402, 206, 22, 17, v.title, WH, F_MONO, LEFT, 30); l.rect(236, 386, 132, 62, PL); l.rect(236, 384, 132, 5, GO_); l.text(252, 402, 22, "Stop", GO_, F_MONO, LEFT, 30); p.h.add(0, 0, 140, 60, HIT_BACK); p.h.add(234, 380, 134, 68, 0);
}
void there(P& p) {
  const View& v = p.v; List& l = p.l; trace(l, silhouette(IC_GO, v.big), 262, 150, 128, 8, GO_, ease_out((float)v.age / 700)); float z = fit_size(v.big, 338, 2, 42, 28, F_MONO), lh = roundf(z * 1.2f); int n = l.para(16, 168, 338, z, v.big, WH, F_MONO, lh, 2); l.para(16, 176 + n * lh, 338, 20, v.body, DG, F_MONO, 26, 2);
  for (int i = 0; i < v.n && i < 2; i++) { key(p, i, 0, 322 + i * 64, W, 62 - i * 2, 23, GO_); p.h.add(0, 318 + i * 64, W, 65, i); }
}

// ---------------------------------------------------------------- friends
void chat(P& p) { // everyone's words stand on a line, theirs from the left, yours from the right
  const View& v = p.v; List& l = p.l; int b = v.body_items(), last = v.sel < b ? v.sel : b - 1; float y = 368; bool first = true;
  for (int i = last; i >= 0 && y > 70; i--) {
    const Item& t = v.it[i]; bool newest = i == b - 1 && !t.on; float s = newest ? 74 : 46, off = Pen::wide(SIL_PERSON, s) + 26, w = 344 - off, sz = newest ? 25 : 20; int n = wraps(t.small, w, sz, F_MONO); if (n > 3) n = 3; float lh = newest ? 32 : 26, h = fmaxf(n * lh + 24, s + 6); if (y - h < 48 && !first) break;
    uint32_t c = newest ? MSH : t.on ? (t.tone == DIMMED ? GL : WH) : DG; if (t.on) trace(l, SIL_PERSON, 354, y, s, 5, t.tone == DIMMED ? 0x3a3f45 : DG); else trace(l, SIL_PERSON, 14 + Pen::wide(SIL_PERSON, s), y, s, newest ? 7 : 4, newest ? MSH : GL);
    float tw = n == 1 ? text_width(F_MONO, sz, t.small) : w, x = t.on ? 354 - off + 12 - tw : off; l.para(x, y - 28 - n * lh, w + 1, sz, t.small, c, F_MONO, lh, 3); squeeze(l, t.on ? 354 - off + 12 : off, y - 27, w, 17, 17, t.val, DG, F_MONO, t.on ? RIGHT : LEFT, 22); y -= h + 16; first = false;
  }
  l.rect(0, 0, W, 46, 0); head(p, v.title, MSH, v.right); foot(p, MSH);
}
void reply(P& p) { // the one you will send is the one that pulses
  const View& v = p.v; List& l = p.l; squeeze(l, 16, 12, 336, 22, 18, v.title, MSH, F_MONO, LEFT, 28); p.h.add(0, 0, W, 50, HIT_BACK); int f = window(v.n, 5, v.sel);
  for (int i = 0; i < 5 && f + i < v.n; i++) { float y = 116.f + i * 79; bool on = v.sel == f + i; uint32_t c = v.it[f + i].tone == RED ? RED_ : on ? MSH : WH; if (on) { Pen q; q.to(0, y); for (int k = 0; k < 3; k++) { float x = 278.f + k * 27, h = k == 1 ? 52.f : 34.f; q.to(x, y); q.to(x, y - h); q.to(x + 14, y - h); q.to(x + 14, y); } q.to(368, y); q.draw(l, 7, c); } else flat(l, y, 4, 0x3a3f45); squeeze(l, 16, y - 52, on ? 244 : 336, 28, 20, v.it[f + i].big, c, F_MONO, LEFT, 36); p.h.add(0, (int)y - 68, W, 79, f + i); }
  more(l, 54, 440, f, 5, v.n);
}
void alert(P& p) {
  const View& v = p.v; List& l = p.l; uint32_t c = channel(v.icon); trace(l, SIL_PERSON, 346, 176, 132, 7, c, ease_out((float)v.age / 600)); squeeze(l, 16, 22, 210, 54, 28, v.title, c, F_MONO, LEFT, 64); l.para(16, 96, 200, 19, v.small, WH, F_MONO, 26, 2);
  float z = fit_size(v.body, 338, 4, 36, 22, F_MONO); l.para(16, 194, 340, z, v.body, WH, F_MONO, roundf(z * 1.28f), 5); foot(p, c, 0);
}

// ---------------------------------------------------------------- sky and tools
void sky(P& p) {
  const View& v = p.v; List& l = p.l; bool w = v.nh && wet(v.conds[0]), clear = v.nh && v.conds[0] <= 1; trace(l, (uint8_t)(clear ? (int)SIL_SUN : (int)IC_SKY), 350, 150, clear ? 104 : 128, 7, SKY); if (w) for (int i = 0; i < 5; i++) { float x = 232.f + i * 24, y = 162.f + (i & 1) * 9; const float q[] = {x, y, x, y + 8}; l.line(q, 2, 5, WH); }
  cut(&l, v.num, 14, 92, 70, 7, WH); squeeze(l, 16, 106, 190, 21, 17, v.big, SKY, F_MONO, LEFT, 28); squeeze(l, 16, w ? 186 : 166, 338, 20, 17, v.small, WH, F_MONO, LEFT, 26);
  int lo = 127, hi = -127; for (int i = 0; i < v.nh; i++) { if (v.temps[i] < lo) lo = v.temps[i]; if (v.temps[i] > hi) hi = v.temps[i]; } float s = 48.f / (hi - lo > 5 ? hi - lo : 5); Pen q; for (int i = 0; i < v.nh; i++) { float x = 36.f + i * 74, y = 310 - (v.temps[i] - lo) * s; if (!i) q.to(0, y); q.to(x, y); if (i == v.nh - 1) q.to(368, y); } if (v.nh) q.draw(l, 5, SKY);
  for (int i = 0; i < v.nh; i++) { float x = 36.f + i * 74, y = 310 - (v.temps[i] - lo) * s; char t[8]; l.ring(x, y, 9, 0, SKY); l.ring(x, y, 5, 0, wet(v.conds[i]) ? SKY : 0); snprintf(t, sizeof t, "%d\u00b0", v.temps[i]); l.text(x, y - 38, 19, t, WH, F_MONO, CENTER, 24); snprintf(t, sizeof t, "%d", v.hours[i]); l.text(x, 324, 18, t, DG, F_MONO, CENTER, 24); }
  squeeze(l, 16, 364, 338, 18, 17, v.body, DG, F_MONO, LEFT, 24); l.text(16, 404, 18, v.extra[0], WH, F_MONO, LEFT, 26); l.text(352, 404, 18, v.extra[1], WH, F_MONO, RIGHT, 26); p.h.add(0, 0, W, H, HIT_BACK);
}
void skyoff(P& p) { // the pressure line says where it is going
  const View& v = p.v; List& l = p.l; head(p, v.title, SKY); cut(&l, v.num, 14, 126, 72, 7, WH); { float z = fit_size(v.big, 168, 3, 21, 17, F_MONO); int k = l.para(178, 50, 184, z, v.big, SKY, F_MONO, roundf(z * 1.2f), 3); l.para(178, 58 + k * roundf(z * 1.2f), 186, 17, v.small, DG, F_MONO, 21, 2); }
  float d = v.level < 0 ? 30 : v.level > 0 ? -30 : 0; Pen q; q.to(0, 218 - d); q.to(150, 218 - d); q.to(290, 218 + d); q.to(368, 218 + d); q.draw(l, 7, SKY); if (d != 0) { float y = 218 + d; const float a[] = {300, y - (d > 0 ? 34 : -34), 318, y - (d > 0 ? 14 : -14), 336, y - (d > 0 ? 34 : -34)}; l.line(a, 3, 6, WH); }
  l.text(16, 264, 25, v.extra[0], WH, F_MONO, LEFT, 34); l.text(352, 266, 18, v.extra[1], DG, F_MONO, RIGHT, 28); l.para(16, 312, 338, 19, v.body, DG, F_MONO, 26, 2); foot(p, SKY);
}
void level(P& p) { // one line, and it is the ground
  const View& v = p.v; List& l = p.l; uint32_t c = v.ok ? 0x000000 : WH; if (v.ok) l.rect(0, 0, W, H, GO_); float a = v.level * .01745f, cs = cosf(a), sn = sinf(a); Pen q; auto at = [&](float x, float y) { q.to(184 + x * cs - y * sn, 224 + x * sn + y * cs); }; at(-420, 0); for (int i = 0; i <= 24; i++) at(-66 * cosf(i * .1309f), -66 * sinf(i * .1309f)); for (int i = 0; i <= 24; i++) at(66 * cosf(i * .1309f), 66 * sinf(i * .1309f)); at(-66, 0); at(-66 * .966f, 66 * .259f);
  { Pen r; auto to = [&](float x, float y) { r.to(184 + x * cs - y * sn, 224 + x * sn + y * cs); }; to(66, 0); to(420, 0); r.draw(l, 6, v.ok ? 0 : GO_); } q.draw(l, 6, v.ok ? 0 : GO_);
  float bx = v.level * 10, by = v.level2 * 10, m = sqrtf(bx * bx + by * by); if (m > 90) { bx *= 90 / m; by *= 90 / m; } l.ring(184 + bx, 224 + by, 28, 0, c);
  cut(&l, v.num, 18, 76, 54, 6, c); squeeze(l, 40 + cut_w(v.num, 54), 36, 120, 22, 17, v.big, v.ok ? c : GO_, F_MONO, LEFT, 30); cut(&l, v.extra[1], 18, 424, 54, 6, c); l.text(40 + cut_w(v.extra[1], 54), 384, 21, v.small, v.ok ? c : GO_, F_MONO, LEFT, 30); l.rect(268, 386, 100, 62, v.ok ? 0 : PL); l.rect(268, 384, 100, 5, v.ok ? 0 : GO_); l.text(284, 402, 21, "Zero", GO_, F_MONO, LEFT, 30); p.h.add(0, 0, W, 330, HIT_BACK); p.h.add(250, 366, 118, 82, 0);
}
void torch(P& p) { const View& v = p.v; List& l = p.l; uint32_t bg = v.ok ? 0xf01800 : 0xfffaf0, c = v.ok ? 0x1c0200 : 0x4a4538; l.rect(0, 0, W, H, bg); trace(l, IC_TORCH, 344, 330, 150, 8, c); l.text(16, 14, 52, v.big, c, F_MONO, LEFT, 62); l.text(16, 80, 19, v.small, c, F_MONO, LEFT, 26); for (int i = 0; i < 2; i++) { bool on = v.sel == i; float x = i ? 268.f : 16.f; l.text(x, 396, 23, v.it[i].big, c, F_MONO, LEFT, 30); if (on) flat(l, 434, 6, c, x, x + text_width(F_MONO, 23, v.it[i].big)); } p.h.add(0, 372, 240, 76, 0); p.h.add(240, 372, 128, 76, 1); }
void qr(P& p) { const View& v = p.v; List& l = p.l; l.rect(62, 10, 244, 244, 0xffffff); uint32_t r[QR_N]; if (qr_make(v.body, r)) l.bits(82, 30, 7, r, QR_N, 0x000000); flat(l, 262, 5, BT); l.text(16, 270, 24, "Scan to join", BT, F_MONO, LEFT, 30); l.text(16, 302, 20, v.extra[0], WH, F_MONO, LEFT, 26); l.text(16, 328, 20, v.extra[1], WH, F_MONO, LEFT, 26); l.text(16, 354, 18, "then open 192.168.4.1", DG, F_MONO, LEFT, 24); foot(p, BT); p.h.add(0, 0, W, 256, HIT_BACK); }
void joined(P& p) { const View& v = p.v; List& l = p.l; head(p, v.title, BT); trace(l, IC_SHARE, 344, 128, 66, 7, BT); squeeze(l, 16, 62, 250, 20, 17, v.big, WH, F_MONO, LEFT, 26); l.text(16, 140, 42, "192.168.4.1", BT, F_MONO, LEFT, 52); l.text(16, 194, 19, "in its browser", DG, F_MONO, LEFT, 26); l.text(16, 240, 20, v.extra[0], WH, F_MONO, LEFT, 26); l.text(16, 268, 20, v.extra[1], WH, F_MONO, LEFT, 26); l.para(16, 310, 338, 18, "Only phones on this Wi-Fi can open it.", DG, F_MONO, 24, 2); foot(p, BT); }
void download(P& p) { const View& v = p.v; List& l = p.l; trace(l, IC_UPDATE, 254, 184, 150, 7, GL); trace(l, IC_UPDATE, 254, 184, 150, 7, MSH, v.level); squeeze(l, 16, 206, 338, 34, 24, v.big, WH, F_MONO, LEFT, 42); l.text(16, 256, 21, v.small, MSH, F_MONO, LEFT, 28); l.para(16, 292, 338, 19, v.body, DG, F_MONO, 26, 3); foot(p, MSH); }
void flags3(P& p) { const View& v = p.v; List& l = p.l; head(p, v.title, WH); for (int i = 0; i < 3; i++) { float y = 154.f + i * 110; bool on = v.sel == i; uint32_t c = on ? channel(v.it[i].icon) : GL; trace(l, v.it[i].icon, 342, y, 62, on ? 7 : 5, c); squeeze(l, on ? 40 : 16, y - 76, 200, 28, 20, v.it[i].big, on ? c : WH, F_MONO, LEFT, 34); squeeze(l, 16, y - 36, 226, 18, 17, v.it[i].small, DG, F_MONO, LEFT, 24); if (on) { float a = y - 58, x = 48 + fminf(200, text_width(F_MONO, 28, v.it[i].big)); const float q[] = {26, a - 9, 17, a, 26, a + 9}, r[] = {x + 4, a - 9, x + 13, a, x + 4, a + 9}; l.line(q, 3, 5, c); l.line(r, 3, 5, c); } p.h.add(0, (int)y - 98, W, 110, i); } l.text(16, 400, 19, v.hint, DG, F_MONO, LEFT, 26); }

// ---------------------------------------------------------------- start-up, choosing, SOS
void boot(P& p) { // one line comes in, writes an S and leaves; switching off pulls it back
  const View& v = p.v; List& l = p.l; float t = (float)v.age / 1100; if (v.layout == L_BYE) t = 1 - (float)v.age / 900; t = t < 0 ? 0 : t > 1 ? 1 : t; const float x = 118, y = 70, w = 132, h = 88;
  const float q[] = {-10, y + 2 * h, x + w, y + 2 * h, x + w, y + h, x, y + h, x, y, 378, y}; l.line(q, 6, 11, WH, t); float z = fit_size(v.big, 336, 1, 38, 24, F_MONO); l.text(16, 306, z, v.big, WH, F_MONO, LEFT, 50); l.para(16, 366, 338, 19, v.small, DG, F_MONO, 27, 2);
}
void pick(P& p) {
  const View& v = p.v; List& l = p.l; l.text(16, 8, 27, v.big, WH, F_MONO, LEFT, 36); l.para(16, 46, 340, 17, v.body, DG, F_MONO, 23, 2);
  for (int i = 0; i < v.n; i++) { float y = 180.f + i * 84; bool on = v.sel == i; uint32_t c = on ? channel(v.it[i].icon) : GL; trace(l, v.it[i].icon, 350, y, 54, on ? 7 : 5, c, ease_out(((float)v.age - i * 90) / 500)); squeeze(l, 16, y - 66, 262, 25, 20, v.it[i].big, on ? c : WH, F_MONO, LEFT, 32); squeeze(l, 16, y - 33, 262, 18, 17, v.it[i].small, on ? WH : DG, F_MONO, LEFT, 24); p.h.add(0, (int)y - 74, W, 82, i); }
}
void faces(P& p) { const View& v = p.v; List& l = p.l; preview(p, 0x25282c, MSH, 6); squeeze(l, 16, 306, 336, 28, 20, NAME[v.pick], MSH, F_MONO, LEFT, 34); squeeze(l, 16, 344, 338, 18, 17, v.body[0] ? v.body : ABOUT[v.pick], DG, F_MONO, LEFT, 24); foot(p, MSH, 0); }
// SOS the way a radio sends it: three short, three long, three short
void morse(List& l, float y, float up, float w, uint32_t c, float upto = 1) { Pen q; q.to(-8, y); float x = 22; for (int i = 0; i < 9; i++) { float on = i / 3 == 1 ? 32 : 14; q.to(x, y); q.to(x, y - up); q.to(x + on, y - up); q.to(x + on, y); x += on + (i % 3 == 2 ? 24 : 14); } q.to(W + 8, y); q.draw(l, w, c, upto); }
void soshold(P& p) { const View& v = p.v; List& l = p.l; l.text(16, 10, 92, "SOS", v.level > .55f ? RED_ : WH, F_MONO, LEFT, 104); morse(l, 204, 66, 7, 0x3a1a18); morse(l, 204, 66, 8, 0xf04a3a, v.level); l.para(16, 232, 340, 30, v.big, WH, F_MONO, 40, 3); l.text(16, 404, 20, v.small, DG, F_MONO, LEFT, 28); }
void sos(P& p) {
  const View& v = p.v; List& l = p.l; l.rect(0, 0, W, H, 0x2b0508); l.rect(0, 0, W, 148, 0xc8101d); l.text(16, 4, 54, "SOS", 0xffffff, F_MONO, LEFT, 64); float t = (float)((v.age + 2000) % 2500) / 1800; morse(l, 134, 52, 7, 0xe8737a); morse(l, 134, 52, 7, 0xffffff, t > 1 ? 1 : t);
  float z = fit_size(v.big, 338, v.pick ? 2 : 3, 33, 22, F_MONO), lh = roundf(z * 1.24f); int n = l.para(16, 160, 340, z, v.big, 0xffffff, F_MONO, lh, 3); float y = 168 + n * lh, end = v.small[0] ? 350 : 380; float b = fit_size(v.body, 334, (int)((end - y) / 25), 21, 17, F_MONO); l.para(16, y, 340, b, v.body, 0xf3c4c4, F_MONO, roundf(b * 1.36f), (int)((end - y) / (b * 1.36f))); squeeze(l, 16, 354, 340, 18, 17, v.small, 0xffffff, F_MONO, LEFT, 26);
  l.rect(0, 388, W, 60, 0x120204); squeeze(l, 16, 402, 230, 20, 17, v.hint, 0xffffff, F_MONO, LEFT, 30); l.text(352, 403, 17, v.right, 0xf3c4c4, F_MONO, RIGHT, 28);
}
void sosover(P& p) { const View& v = p.v; List& l = p.l; trace(l, SIL_PERSON, 340, 170, 128, 8, GO_, ease_out((float)v.age / 600)); l.text(16, 14, 46, "SOS", DG, F_MONO, LEFT, 56); squeeze(l, 16, 72, 208, 38, 24, v.big, GO_, F_MONO, LEFT, 48); l.para(16, 192, 338, 24, v.body, WH, F_MONO, 34, 4); foot(p, GO_, 0); }
void sosfriend(P& p) {
  const View& v = p.v; List& l = p.l; const uint32_t R = 0xff6a5c; l.rect(0, 0, W, H, 0x2b0508); int top = v.n > 1 ? 296 : 372; float z = fit_size(v.big, 338, 2, 36, 24, F_MONO); l.rect(0, 0, W, 104, 0xc8101d); l.para(16, 8 + (wraps(v.big, 338, z, F_MONO) > 1 ? 0 : 22), 340, z, v.big, 0xffffff, F_MONO, 44, 2);
  if (v.aimed) needle(l, 296, 262, 112, v.deg, 9, 0xffffff); else if (top > 300) trace(l, SIL_PERSON, 344, 340, 110, 8, R); float w = v.aimed ? 214 : 338; squeeze(l, 16, 116, w, 46, 24, v.num, 0xffffff, F_MONO, LEFT, 56); l.para(16, 178, w, 18, v.small, 0xf3c4c4, F_MONO, 25, 2); squeeze(l, 16, 266, 338, 18, 17, v.hint, 0xf3c4c4, F_MONO, LEFT, 24);
  if (v.body[0]) { l.rect(0, 372, W, 76, 0x120204); l.text(16, 392, 24, v.body, 0xffffff, F_MONO, LEFT, 36); } for (int i = 0; i < v.n && i < 2; i++) { int y = v.n == 1 || i ? 376 : 300; key(p, i, 0, y, W, 72, 24, R); p.h.add(0, y - 2, W, 76, i); }
}

void banner(P& p) {
  const View& v = p.v; List& l = p.l; p.h.n = 0; l.shade(0, 118, W, H - 118, 100); l.shift(0, -124 * (1 - ease_out(v.ban.slide))); l.rect(0, 0, W, 118, 0); uint32_t c = channel(v.ban.icon); uint8_t k = v.ban.icon == IC_MESH && v.ban.tone == AMBER ? (uint8_t)SIL_PERSON : silhouette(v.ban.icon, ""); trace(l, k, 350, 108, 72, 7, c, ease_out(v.ban.slide));
  float w = 336 - Pen::wide(k, 72) - 12; squeeze(l, 16, 8, w, 27, 19, v.ban.big, c, F_MONO, LEFT, 36); l.para(16, 46, w, 19, v.ban.small, WH, F_MONO, 26, 2); l.shift(0, 0); p.h.add(0, 124, W, H - 124, HIT_LEAVE); p.h.add(0, 0, W, 118, HIT_BANNER);
}
} // namespace

void draw_traces(P& p) {
  switch (p.v.layout) {
    case L_HOME: home(p); break; case L_DIM: dim(p); return; case L_SAY: say(p); break; case L_STACK: stack(p); break; case L_TILES: tiles(p); break; case L_QUICK: quick(p); break; case L_AIR: air(p); break; case L_ONE: one(p); break; case L_CHAN: chan(p); break; case L_BARS: bars(p); break;
    case L_SWEEP: sweep(p); break; case L_FIND: find(p); break; case L_ROWS: rows(p); break; case L_CARD: card(p); break; case L_WHERE: where(p); break; case L_NAMES: names(p); break; case L_GO: going(p); break; case L_THERE: there(p); break; case L_CHAT: chat(p); break; case L_REPLY: reply(p); break; case L_ALERT: alert(p); break;
    case L_SKY: sky(p); break; case L_SKYOFF: skyoff(p); break; case L_LEVEL: level(p); break; case L_TORCH: torch(p); break; case L_QR: qr(p); break; case L_JOINED: joined(p); break; case L_DOWNLOAD: download(p); break; case L_FLAGS: flags3(p); break;
    case L_BOOT: case L_BYE: boot(p); break; case L_PICK: pick(p); break; case L_FACES: faces(p); break; case L_SOSHOLD: soshold(p); break; case L_SOS: sos(p); break; case L_SOSOVER: sosover(p); break; case L_SOSFRIEND: sosfriend(p); break; default: break;
  }
  if (p.v.ban.on) banner(p);
}
}}
