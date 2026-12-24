// Hoist: bold flags on a rope. Swallowtail = needs you, square = information, pennant = a way to go.
// Amber is what the A button does.
#include "face.h"
#include "qr.h"
#include "weather.h"
#include <math.h>
#include <stdlib.h>
namespace ss { namespace os {
using namespace gfx;
using namespace face;
namespace {
const uint32_t RD = 0xb82733, B = 0x1f3d63, Y = 0xc9982b, WH = 0xe0dfd6, K = 0x0a0a0b, BK = 0x060708, F1 = 0x17191c, F2 = 0x25282c, GR = 0x8d9094, ROPE = 0x6d7074, SOFT = 0xc4c5c4, VAL = 0xb9babb, YD = 0x33290f, YM = 0x5b4a1c;

uint32_t tone_bg(uint8_t t) { return t == AMBER ? Y : t == BLUE ? B : t == RED ? RD : F2; }
uint32_t ink(uint32_t bg) { return bg == Y ? K : WH; }
uint32_t ink2(uint32_t bg) { return bg == Y ? K : bg == RD || bg == B ? WH : SOFT; }

// numerals: 40 x 64 box
float num_w(const char* s, float h) { float w = 0; for (; *s; s++) { unsigned char c = (unsigned char)*s; w += c == 0xC2 ? 0 : c == 0xB0 || c == 'o' ? 32 : c == ':' ? 22 : c == '1' || c == '-' ? 34 : c == '.' ? 20 : 48; } return w * h / 64; }
void num(List& l, const char* s, float x, float y, float h, uint32_t c) {
  float k = h / 64;
  for (; *s; s++) { char ch = *s; if ((unsigned char)ch == 0xC2) continue; if ((unsigned char)ch == 0xB0) ch = 'o'; const char* q = strchr(DIGIT_CHARS, ch); if (q) l.path(DIGIT_PATHS[q - DIGIT_CHARS], x, y, k, c); char t[2] = {ch, 0}; x += num_w(t, h); }
}
void icon(List& l, uint8_t k, float x, float y, float s, bool ground = true, uint32_t one = 0) { // one: draw everything in this ink
  if (k >= IC_COUNT) return;
  static const uint32_t G[] = {Y, F2, RD, B, F1, B, F2, F2, F2, F2, F2, F2, F2, RD};
  static const uint32_t C[][2] = {{K, 0}, {B, WH}, {WH, 0}, {WH, 0}, {GR, RD}, {GR, Y}, {WH, K}, {B, WH}, {Y, WH}, {GR, Y}, {RD, 0}, {GR, Y}, {Y, 0}, {WH, 0}};
  if (ground) l.rect((int)x, (int)y, (int)s, (int)s, G[k]);
  for (int i = 0; i < 2; i++) if (ICON_PATHS[k][i].contours) { uint32_t c = C[k][i]; l.path(ICON_PATHS[k][i], x, y, s / 100, one && c != RD && c != GR ? one : c); }
}
void cloth(List& l, int kind, float x, float y, float w, float h, uint32_t c) {
  float n = fminf(34, h * .36f), a = x + w, d = y + h;
  if (kind == SQUARE) l.rect((int)x, (int)y, (int)w, (int)h, c);
  else if (kind == SWALLOW) { const float q[] = {x, y, a, y, a - n, y + h / 2, a, d, x, d}; l.poly(q, 5, c); }
  else { const float q[] = {x, y, a, y + h * .2f, a, y + h * .8f, x, d}; l.poly(q, 4, c); }
}
void rope(List& l, int y0 = 0, int y1 = H, uint32_t c = ROPE) { l.rect(12, y0, 5, y1 - y0, c); }
void clips(List& l, float y, float h, uint32_t c = GR, int t = 7) { l.rect(8, (int)y + 10, 18, t, c); l.rect(8, (int)(y + h) - 10 - t, 18, t, c); }
void arrow(List& l, float x, float y, float deg, float s, uint32_t c) { l.path(ARROW, x, y, s, c, deg); }
void hollow_arrow(List& l, float x, float y, float deg, float s, uint32_t c, uint32_t bg) { arrow(l, x, y, deg, s, c); arrow(l, x, y, deg, s * .72f, bg); }

void head(P& p, uint8_t k, const char* t, const char* r = "") {
  icon(p.l, k, 0, 0, 60); float rw = r[0] ? text_width(1, 20, r) : 0; p.l.fit(74, 15, 368 - 74 - 16 - (r[0] ? rw + 12 : 0), 25, t, WH, 1, LEFT, 30);
  if (r[0]) p.l.text(352, 17, 20, r, WH, 1, RIGHT, 26);
  if (p.v.back) p.h.add(0, 0, 230, 60, HIT_BACK);
}
// the one or two buttons along the bottom edge
void foot(P& p) {
  int b = p.v.body_items(), n = p.v.n - b; if (n < 1) return; if (n > 2) n = 2;
  for (int i = 0; i < n; i++) { int x = i * 186, w = n == 1 ? W : 182; bool on = p.v.sel == b + i; p.l.rect(x, 390, w, 58, on ? Y : F2); p.l.fit(x + 14, 405, w - 24, n == 1 ? 24 : 21, p.v.it[b + i].big, on ? K : WH, 1, LEFT, 28); p.h.add(x, 386, w, 62, b + i); }
}
void more(List& l, int y0, int y1, int first, int vis, int n) { // where you are in a long list
  if (n <= vis) return;
  float h = (float)(y1 - y0), a = h * first / n, b = h * vis / n; l.rect(364, y0, 4, (int)h, F1); l.rect(364, y0 + (int)a, 4, (int)b, GR);
}

// ---------------------------------------------------------------- Home and the dim clock
void home(P& p) {
  const View& v = p.v; List& l = p.l; num(l, v.num, 30, 16, 82, WH); rope(l); l.text(30, 104, 18, v.small, WH, 0); l.text(352, 104, 18, v.right, WH, 0, RIGHT);
  float x = 30 + text_width(0, 18, v.small) + 18; static const uint32_t C[] = {RD, Y}; for (int i = 0; i < 2; i++) if (v.extra[i][0]) { l.rect((int)x, 109, 12, 12, !strcmp(v.extra[i], "Log") ? RD : !strcmp(v.extra[i], "Share") ? Y : C[i]); l.text(x + 17, 104, 18, v.extra[i], WH, 0); x += 17 + text_width(0, 18, v.extra[i]) + 14; }
  p.h.add(0, 0, W, 96, HIT_TOOLS); p.h.add(230, 90, 138, 40, HIT_QUICK);
  static const int YS[] = {134, 242, 346}, HS[] = {102, 98, 96};
  for (int i = 0; i < v.n && i < 3; i++) {
    const Item& t = v.it[i]; float y = (float)YS[i], h = (float)HS[i], k = back_out(((float)v.age - i * 70) / 400), w = 338 * (.6f + .4f * k); uint32_t bg = tone_bg(t.tone), c = ink(bg);
    l.shift(-40 * (1 - k), 0); clips(l, y, h); bool lit = v.lit && v.sel == i;
    if (lit) { cloth(l, t.shape, 22, y - 5, w + 10, h + 10, WH); }
    cloth(l, t.shape, 26, y, w, h, bg); float tx;
    if (t.shape == PENNANT) { icon(l, t.icon, 34, y + h * .18f, h * .64f, false, c); tx = 112; }
    else { bool own = t.tone == AMBER || t.tone == RED; if (own) l.rect(26, (int)y, (int)h, (int)h, F1); icon(l, t.icon, 26, y, h, !own, own ? WH : 0); tx = 26 + h + 14; }
    float tw = 26 + 338 - tx - (t.shape == SWALLOW ? 40 : t.shape == PENNANT ? 10 : 12); l.fit(tx, y + h / 2 - 30, tw, 33, t.big, c, 1, LEFT, 36); l.fit(tx, y + h / 2 + 7, tw, 18, t.small, ink2(bg), 0, LEFT, 23); l.shift(0, 0); p.h.add(0, (int)y - 3, W, (int)h + 6, i);
  }
}
void dim(P& p) {
  const View& v = p.v; List& l = p.l; const uint32_t g = 0x9a9a94, r = 0x4a4a48; static const int DX[] = {0, 3, 3, 0}, DY[] = {0, 0, 4, 4}; int ox = DX[v.pick & 3], oy = DY[v.pick & 3];
  l.shift((float)ox, (float)oy); num(l, v.num, 30, 44, 104, g); rope(l, -8, H + 8, r);
  if (v.tone == 1) { cloth(l, SQUARE, 26, 196, 338, 150, F1); clips(l, 196, 150, r); l.text(44, 212, 32, "Locked", WH, 1, LEFT, 38); l.para(44, 254, 300, 20, "Slide the switch on the side to unlock. SOS still works.", SOFT, 0, 26, 3); }
  else if (v.tone == 2) { l.rect(26, 206, 338, 110, F1); l.rect(26, 206, (int)(338 * v.level), 110, 0x6a5019); clips(l, 206, 110, r); l.text(46, 226, 48, v.right, WH, 1, LEFT, 56); l.text(348, 244, 22, v.big, WH, 1, RIGHT); }
  else for (int i = 0; i < 3 && i < v.n; i++) { static const uint32_t D[] = {0x2f3337, 0x8a6a20, 0x1b3557, 0x7a1f27, 0x2f3337}; float y = (float)(206 + i * 56); cloth(l, v.it[i].shape, 26, y, 100, 44, D[v.it[i].tone]); clips(l, y - 4, 52, r, 5); l.fit(142, y + 8, 210, 22, v.it[i].val, g, 1); }
  l.text(30, 400, 20, v.small, g, 0); l.text(348, 400, 20, v.right, g, 0, RIGHT); l.shift(0, 0);
}

// ---------------------------------------------------------------- shared layouts
void say(P& p) {
  const View& v = p.v; List& l = p.l; uint32_t bg = v.tone == RED ? RD : F2; int kind = (int)v.level; rope(l, 60); clips(l, 74, 216, GR, 8); cloth(l, kind, 26, 74, 342, 216, bg); head(p, v.icon, v.title, v.right);
  float w = kind == SWALLOW ? 262 : 306; int n = l.para(44, 88, w, 32, v.big, WH, 1, 36, 2); l.para(44, 97 + (float)n * 36, w, 20, v.body, bg == RD ? WH : SOFT, 0, 25, n > 1 ? 4 : 5);
  if (v.blink) { int k = (int)(v.age / 350) % 3; for (int i = 0; i < 3; i++) l.rect(44 + i * 22, 262, 14, 8, i == k ? Y : 0x3a3e44); }
  if (v.n > 0) { bool on = v.sel == 0; l.rect(26, 304, 342, 66, on ? Y : F1); l.fit(44, 321, 306, 27, v.it[0].big, on ? K : WH, 1, LEFT, 32); p.h.add(0, 298, W, 74, 0); }
  if (v.n > 1) { bool on = v.sel == 1; l.rect(26, 378, 342, 58, on ? Y : F1); l.fit(44, 393, 306, 23, v.it[1].big, on ? K : WH, 1, LEFT, 28); p.h.add(0, 374, W, 74, 1); }
}
void stack(P& p) {
  const View& v = p.v; List& l = p.l; int b = v.body_items(), end = v.n > b ? 382 : 440, y0 = 72, vis = b < 4 ? b : 4; if (b && v.it[0].has_deg && vis > 3) vis = 3; if (vis < 1) vis = 1;
  int h = (end - y0 - (vis - 1) * 8) / vis; if (h > 98) h = 98; int first = window(b, vis, v.sel < b ? v.sel : b - 1); rope(l, 60, v.n > b ? 390 : H); head(p, v.icon, v.title, v.right);
  for (int i = 0; i < vis && first + i < b; i++) {
    const Item& t = v.it[first + i]; float y = (float)(y0 + i * (h + 8)); bool on = v.sel == first + i; uint32_t bg = on ? (t.tone == DIMMED ? F2 : Y) : t.tone == RED ? RD : F2, c = t.tone == DIMMED ? GR : ink(bg); clips(l, y, (float)h); cloth(l, t.shape, 26, y, 336, (float)h, bg);
    if (on && t.tone == DIMMED) cloth(l, SQUARE, 26, y, 6, (float)h, Y);
    float tx = 44, tw = t.shape == SWALLOW ? 270 : 300; if (t.has_deg) { arrow(l, 84, y + (float)h / 2, t.deg, .78f, c); tx = 144; tw = 205; }
    float bs = t.has_deg ? 36 : t.small[0] ? 26 : 25, tot = bs * 1.18f + (t.small[0] ? 24 : 0), ty = y + ((float)h - tot) / 2; l.fit(tx, ty, tw, bs, t.big, c, 1, LEFT, roundf(bs * 1.18f)); if (t.small[0]) l.fit(tx, ty + bs * 1.18f, tw, 19, t.small, t.tone == DIMMED ? GR : ink2(bg), 0, LEFT, 24);
    p.h.add(0, (int)y - 4, W, h + 8, first + i);
  }
  more(l, y0, y0 + vis * (h + 8) - 8, first, vis, b); foot(p);
}
void tiles(P& p) { for (int i = 0; i < p.v.n; i++) { int x = 8 + (i % 3) * 120, y = 8 + (i / 3) * 109; bool on = p.v.sel == i && p.v.lit; if (on) p.l.rect(x - 5, y - 5, 86, 86, WH); else p.l.rect(x - 1, y - 1, 78, 78, 0x33373c); icon(p.l, p.v.it[i].icon, (float)x, (float)y, 76); p.l.text((float)x, (float)y + 79, 18, p.v.it[i].big, on ? Y : WH, 1, LEFT, 22); p.h.add(x - 4, y - 4, 118, 108, i); } }
void quick(P& p) {
  const View& v = p.v; List& l = p.l;
  for (int i = 0; i < 8; i++) { const Item& t = v.it[i]; int x = (i % 4) * 93, y = (i / 4) * 116; uint32_t bg = !t.on ? 0x131517 : t.tone == AMBER ? Y : t.tone == BLUE ? B : 0x454a50; bool lit = v.sel == i; l.rect(x, y, 89, 112, lit ? WH : bg); if (lit) l.rect(x + 4, y + 4, 81, 104, bg); l.para((float)x + 8, (float)y + (strchr(t.big, ' ') ? 58 : 80), 81, 19, t.big, !t.on ? GR : bg == Y ? K : 0xf0efe8, 1, 22, 2); p.h.add(x, y, 93, 116, i); }
  bool on = v.sel == 8; l.rect(0, 236, W, 92, on ? WH : 0x131517); if (on) l.rect(4, 240, W - 8, 84, 0x131517); l.rect(on ? 4 : 0, on ? 240 : 236, (int)((on ? W - 8 : W) * v.it[8].level), on ? 84 : 92, 0x6a5019); l.text(16, 264, 30, v.it[8].big, 0xf0efe8, 1, LEFT, 36); l.text(352, 270, 20, v.small, WH, 1, RIGHT); p.h.add(0, 236, W, 92, 8);
  for (int i = 0; i < 4 && 9 + i < v.n; i++) { int x = (i % 2) * 186, y = 334 + (i / 2) * 58; bool s = v.sel == 9 + i; l.rect(x, y, 182, 54, s ? Y : F1); icon(l, v.it[9 + i].icon, (float)x, (float)y, 54); l.fit((float)x + 64, (float)y + 14, 114, 20, v.it[9 + i].big, s ? K : WH, 1, LEFT, 26); p.h.add(x, y, 184, 57, 9 + i); }
}
void rows(P& p) {
  const View& v = p.v; List& l = p.l; int step = v.n > 6 ? 48 : v.n > 5 ? 54 : 58; head(p, v.icon, v.title, v.right);
  for (int i = 0; i < v.n; i++) { const Item& t = v.it[i]; int y = 64 + i * step, h = step - 3; bool on = v.sel == i; uint32_t c = on ? K : WH; l.rect(0, y, W, h, on ? Y : F1); float ty = (float)y + ((float)h - 28) / 2, lw = text_width(1, 22, t.big);
    if (t.small[0]) { l.text(18, ty, 20, "Use", c, 1, LEFT, 28); l.fit(350, ty, 280, 19, t.small, on ? K : VAL, 0, RIGHT, 28); }
    else { l.text(18, ty, 22, t.big, c, 1, LEFT, 28); if (t.val[0]) { bool st = t.act == A_STEP; float vw = 368 - 18 - lw - 16 - 18 - (st && on ? 44 : 0); float right = st && on ? 326.f : 350.f; l.fit(right, ty, vw, st ? 21 : 20, t.val, on ? K : st ? Y : VAL, st ? 1 : 0, RIGHT, 28);
        if (st && on) { float cy = (float)y + (float)h / 2, tx = right - text_width(1, 21, t.val) - 14; const float a[] = {tx, cy - 8, tx, cy + 8, tx - 10, cy}, b[] = {338, cy - 8, 338, cy + 8, 348, cy}; l.poly(a, 3, K); l.poly(b, 3, K); } } }
    p.h.add(0, y, W, step, i); }
  int y = 64 + v.n * step + 8; if (v.body[0] && y < 400) l.para(18, (float)y, 334, 19, v.body, GR, 0, 24, (H - y) / 24);
}
void card(P& p) { // one thing with an arrow, or a tool with its shortcuts
  const View& v = p.v; List& l = p.l; int y0;
  if (v.pick) { icon(l, v.icon, 0, 0, 116); l.fit(134, 24, 220, 38, v.title, WH, 1, LEFT, 44); l.text(134, 70, 20, v.small, GR, 0); p.h.add(0, 0, W, 120, HIT_BACK); y0 = 132; }
  else { l.rect(0, 70, W, 132, v.tone == RED ? RD : F2); head(p, v.icon, v.title, v.right); if (v.aimed) arrow(l, 76, 136, v.deg, 1.05f, WH); float x = v.aimed ? 150 : 24; l.fit(x, 84, 358 - x, v.aimed ? 46 : 40, v.big, WH, 1, LEFT, 54); l.fit(x + 1, 140, 356 - x, 21, v.small, v.tone == RED ? WH : SOFT, 0, LEFT, 26); y0 = 212; }
  int step = v.pick ? 76 : v.hint[0] ? 50 : 60; if (v.pick && v.n > 4) step = 62; for (int i = 0; i < v.n; i++) { int y = y0 + i * step; bool on = v.sel == i; l.rect(0, y, W, step - 4, on ? Y : F1); l.fit(18, (float)y + (float)(step - 4 - 30) / 2, 332, v.pick ? 26 : 24, v.it[i].big, on ? K : WH, 1, LEFT, 30); p.h.add(0, y, W, step, i); }
  if (v.hint[0]) l.text(18, 418, 19, v.hint, GR, 0, LEFT, 24);
}

// ---------------------------------------------------------------- radio
void hist(List& l, const int8_t* s, int n, int cap, float x, float y, float w, float h, uint32_t c, uint32_t last) {
  float st = w / cap; for (int i = 0; i < n; i++) { float q = (s[i] + 95) / 65.f; q = q < .02f ? .02f : q > 1 ? 1 : q; int a = (int)roundf(x + (cap - n + i) * st), b = (int)roundf(x + (cap - n + i + 1) * st) - 3, t = (int)roundf(h * q); l.rect(a, (int)(y + h) - t, b - a, t, i == n - 1 ? last : c); }
}
void air(P& p) {
  const View& v = p.v; List& l = p.l; int b = v.body_items(), s = v.sel < b ? v.sel : 0; const Item& t = v.it[s]; bool on = v.sel < b; l.rect(0, 0, W, 238, BK); head(p, v.icon, v.title, v.right); uint32_t c = t.tone == DIMMED ? GR : Y;
  num(l, t.val, 18, 74, 84, c); float lv = t.level * 9; for (int i = 0; i < 9; i++) { int x = 18 + (int)(i * 37.4f), h = 22 + i * 7; l.rect(x, 238 - 2 - h, 31, h, YD); float f = lv - i; if (f > 0) { int q = f >= 1 ? h : (int)(h * f); l.rect(x, 238 - 2 - q, 31, q, c); } }
  float tx = 30 + num_w(t.val, 84); l.fit(tx, 76, 356 - tx, 24, t.big, WH); l.text(tx, 107, 19, t.tone == DIMMED ? "Gone quiet" : strength(atoi(t.val)), GR, 0); l.text(tx, 131, 19, t.small, GR, 0); p.h.add(0, 62, W, 176, s);
  if (on) l.rect(0, 236, W, 4, Y);
  for (int i = 0; i < 3; i++) { int k = s + 1 + i; if (k >= b) { if (!i) l.text(16, 254, 19, "That is all of them", GR, 0); break; } const Item& q = v.it[k]; int y = 242 + i * 49; float f = q.level < 0 ? 0 : q.level > 1 ? 1 : q.level; l.rect(0, y, W, 46, 0x121416); l.rect(0, y, (int)(W * f), 46, YD); l.fit(16, (float)y + 10, 270, 21, q.big, WH); l.text(352, (float)y + 10, 21, q.val, WH, 1, RIGHT); p.h.add(0, y, W, 49, k); }
  more(l, 242, 386, s, 4, b); foot(p);
}
void one(P& p) {
  const View& v = p.v; List& l = p.l; num(l, v.num, 18, 76, 70, Y); hist(l, v.series, v.ns, 15, 18, 166, 332, 96, YM, Y); l.rect(0, 262, W, 2, F2); l.rect(0, 272, W, 50, F1); l.rect(0, 326, W, 50, F1); head(p, v.icon, v.title);
  float x = 32 + num_w(v.num, 70); l.fit(x, 76, 356 - x, 23, v.big, WH, 1, LEFT, 27); l.fit(x, 106, 356 - x, 19, v.small, GR, 0, LEFT, 23);
  for (int i = 0; i < 2; i++) { float y = 284.f + i * 54; l.text(18, y - 1, 20, v.extra[i * 2], GR); l.fit(350, y - 1, 210, 20, v.extra[i * 2 + 1], WH, 1, RIGHT); } foot(p);
}
void chan(P& p) {
  const View& v = p.v; List& l = p.l; head(p, v.icon, v.title); for (int i = 0; i < 13; i++) { int h = 4 + v.bars[i] * 146 / 100, x = 14 + (int)(i * 26.4f); l.rect(x, 402 - h, 21, h, i + 1 == v.pick ? Y : 0x4b4f55); char t[4]; snprintf(t, sizeof t, "%d", i + 1); l.text((float)x + 10.5f, 408, 17, t, i + 1 == v.pick ? WH : GR, 1, CENTER); }
  if (v.pick) { float x = 14 + (v.pick - 1) * 26.4f; int top = 402 - 4 - v.bars[v.pick - 1] * 146 / 100 - 8; if (top > 190) l.rect((int)x + 8, 176, 5, top - 176, GR); char t[4]; snprintf(t, sizeof t, "%d", v.pick); if (v.pick == 1) { const float q[] = {x + 13, 176, x + 141, 190, x + 141, 232, x + 13, 246}; l.poly(q, 4, Y); num(l, t, x + 34, 192, 38, K); } else { const float q[] = {x + 8, 176, x - 120, 190, x - 120, 232, x + 8, 246}; l.poly(q, 4, Y); num(l, t, x - 100, 192, 38, K); } }
  l.fit(18, 74, 340, 30, v.big, WH); l.fit(18, 112, 340, 20, v.small, GR, 0); p.h.add(0, 66, W, 382, HIT_BACK);
}
void bars(P& p) {
  const View& v = p.v; List& l = p.l; head(p, v.icon, v.title, v.right); int vis = 5, f = window(v.n, vis, v.sel);
  for (int i = 0; i < vis && f + i < v.n; i++) { const Item& t = v.it[f + i]; bool on = v.sel == f + i; float lv = t.level < 0 ? 0 : t.level > 1 ? 1 : t.level, w = 190 + 168 * lv, y = 70.f + i * 76; uint32_t bg = on ? Y : F2, c = t.tone == DIMMED && !on ? GR : ink(bg); cloth(l, t.shape, 0, y, w, 70, bg); l.fit(16, y + 9, w - 50, 23, t.big, c, 1, LEFT, 28); l.fit(16, y + 38, w - 40, 18, t.small, on ? K : t.shape == SWALLOW ? WH : 0xa9acaf, 0, LEFT, 22); p.h.add(0, (int)y, W, 76, f + i); }
  more(l, 70, 444, f, vis, v.n);
}
void sweep(P& p) {
  const View& v = p.v; List& l = p.l; l.rect(0, 0, W, H, 0x0a0506); uint32_t c = v.tone == RED ? RD : v.tone == BLUE ? B : v.ok ? 0x3a3e44 : F2; num(l, v.num, 18, 82, 74, v.ok ? WH : GR);
  float k = v.ok ? (v.level < 0 ? 0 : v.level > 1 ? 1 : v.level) * 150 : 0; const float q[] = {92, 352, 92 + k * .42f, 352 - k, 304 - k * .42f, 352 - k, 304, 352}; if (k > 1) l.poly(q, 4, c); l.rect(0, 352, W, 32, c);
  head(p, v.icon, v.title); l.fit(188, 82, 172, 24, v.big, WH, 1, LEFT, 27); l.para(188, 113, 172, 19, v.body, SOFT, 0, 23, 3);
  if (v.ok) { l.rect(0, 312, W, 4, WH); l.text(14, 286, 18, "Expected", WH); l.text(354, 286, 18, v.small, WH, 1, RIGHT); } foot(p);
}
void find(P& p) {
  const View& v = p.v; List& l = p.l; uint32_t bg = v.ok ? Y : F2, c = ink(bg); l.rect(0, 0, W, 150, bg); num(l, v.num, 18, 22, 96, v.ok ? K : GR); float x = 34 + num_w(v.num, 96); l.fit(x, 22, 360 - x, 27, v.big, c); l.para(x, 56, 356 - x, 19, v.title, v.ok ? K : SOFT, 0, 23, 2); l.fit(18, 122, 340, 18, v.small, c, v.ok ? 1 : 0);
  hist(l, v.series, v.ns, 32, 0, 164, 371, 208, v.ok ? YM : 0x3a3224, v.ok ? Y : 0x3a3224); foot(p);
}

// ---------------------------------------------------------------- places
void where(P& p) {
  const View& v = p.v; List& l = p.l; l.rect(0, 70, W, 132, F2); l.rect(0, 206, 121, 86, F1); l.rect(124, 206, 120, 86, F1); l.rect(247, 206, 121, 86, F1); bool on = v.sel == 0; l.rect(0, 296, W, 86, on ? Y : F1); head(p, v.icon, v.title, v.right); l.text(18, 80, 41, v.big, WH, 1, LEFT, 54); l.text(18, 134, 41, v.body, WH, 1, LEFT, 54);
  static const char* N[] = {"Height", "Within", "Speed"}; for (int i = 0; i < 3; i++) { l.text(12.f + i * 124, 216, 18, N[i], GR); l.fit(12.f + i * 124, 243, 104, 23, v.extra[i], WH); } l.text(18, 312, 24, v.it[0].big, on ? K : WH); l.text(18, 343, 19, v.it[0].small, on ? K : GR, 0); p.h.add(0, 296, W, 88, 0); foot(p);
}
void names(P& p) { const View& v = p.v; List& l = p.l; head(p, v.icon, v.title); l.fit(18, 72, 336, 20, v.small, GR, 0); for (int i = 0; i < v.n; i++) { int x = (i % 2) * 186, y = 112 + (i / 2) * 68; bool on = v.sel == i; l.rect(x, y, 182, 64, on ? Y : F2); l.fit((float)x + 16, (float)y + 17, 156, 25, v.it[i].big, on ? K : WH, 1, LEFT, 30); p.h.add(x, y, 186, 68, i); } l.text(18, 398, 19, v.hint, GR, 0); }
void going(P& p) {
  const View& v = p.v; List& l = p.l; bool aim = v.aimed; if (v.num[0] != '-') { if (aim) arrow(l, 184, 150, v.deg, 2.35f, Y); else { hollow_arrow(l, 184, 146, v.deg, 2.2f, v.ok ? 0x6b7076 : 0x33373c, 0); if (v.ok) { l.rect(182, 6, 4, 22, GR); const float q[] = {184, 2, 193, 14, 175, 14}; l.poly(q, 3, GR); } } }
  num(l, v.num, 18, 300, 72, v.ok ? WH : GR); float x = 32 + num_w(v.num, 72); l.fit(x, 306, 360 - x, 24, v.big, WH, 1, LEFT, 27); l.fit(x, 338, 360 - x, 19, v.small, GR, 0, LEFT, 23); l.text(18, 16, 22, v.right, WH); if (v.hint[0]) l.text(352, 16, 19, v.hint, SOFT, 0, RIGHT, 26);
  l.rect(0, 388, W, 60, F1); l.fit(18, 403, 250, 24, v.title, WH); l.text(350, 404, 21, "Stop", Y, 1, RIGHT); p.h.add(0, 0, 140, 60, HIT_BACK); p.h.add(240, 380, 128, 68, 0);
}
void there(P& p) {
  const View& v = p.v; List& l = p.l; rope(l, 0, 300); clips(l, 24, 228, GR, 8); cloth(l, SWALLOW, 26, 18, 342, 240, Y); l.para(48, 42, 262, 54, v.big, K, 1, 58, 2); l.para(48, 178, 240, 21, v.body, K, 0, 26, 3);
  for (int i = 0; i < v.n && i < 2; i++) { int y = i ? 378 : 304, h = i ? 58 : 66; bool on = v.sel == i; l.rect(26, y, 342, h, on ? WH : F1); l.text(44, (float)y + (i ? 15 : 17), i ? 23 : 27, v.it[i].big, on ? K : WH, 1, LEFT, i ? 28 : 32); p.h.add(0, y - 5, W, h + 10, i); }
}

// ---------------------------------------------------------------- friends
void chat(P& p) { // newest at the bottom, older ones above as far as they fit
  const View& v = p.v; List& l = p.l; int b = v.body_items(); rope(l, 60, 390); int last = v.sel < b ? v.sel : b - 1, y = 382;
  for (int i = last; i >= 0 && y > 66; i--) {
    const Item& t = v.it[i]; bool newest = i == b - 1 && !t.on; uint32_t bg = t.on ? (t.tone == DIMMED ? F1 : B) : newest ? Y : F2, c = ink(bg); float sz = newest ? 26 : 21, lh = newest ? 31 : 25; float tw = 0;
    float mw = t.on ? 200.f : newest ? 284.f : 276.f; int lines = wraps(t.small, mw, sz, 1); if (lines > 3) lines = 3; tw = lines > 1 ? mw : text_width(1, sz, t.small);
    int h = (int)(lines * lh) + 20, total = h + 26; y -= total; if (y < 60 && i != last) break; if (y < 64) y = 64;
    if (t.on) { float w = fmaxf(tw + 58, 110), x = 368 - w; const float s[] = {368, (float)y, x, (float)y, x + 20, (float)y + (float)h / 2, x, (float)(y + h), 368, (float)(y + h)}; l.poly(s, 5, bg); l.para(x + 36, (float)y + 10, 200, sz, t.small, c, 1, lh, 3); l.text(360, (float)(y + h) + 2, 17, t.val, GR, 0, RIGHT, 22); }
    else { clips(l, (float)y, (float)h, GR, 6); cloth(l, newest ? SWALLOW : SQUARE, 26, (float)y, newest ? 330 : fmaxf(tw + 34, 120), (float)h, bg); l.para(42, (float)y + 10, newest ? 284 : 276, sz, t.small, c, 1, lh, 3); l.text(42, (float)(y + h) + 2, 17, t.val, GR, 0, LEFT, 22); }
  }
  l.rect(0, 0, W, 60, 0); head(p, v.icon, v.title, v.right); foot(p);
}
void reply(P& p) {
  const View& v = p.v; List& l = p.l; rope(l); l.fit(30, 14, 320, 24, v.title, WH); p.h.add(0, 0, W, 56, HIT_BACK); int f = window(v.n, 4, v.sel);
  for (int i = 0; i < 4 && f + i < v.n; i++) { const Item& t = v.it[f + i]; bool on = v.sel == f + i; float y = 62.f + i * 96; uint32_t bg = on ? Y : tone_bg(t.tone); cloth(l, t.shape, 26, y, on ? 334 : 300, 84, bg); l.fit(46, y + 22, on ? 290 : 250, t.big[14] ? 26 : 31, t.big, ink(bg), 1, LEFT, 40); p.h.add(0, (int)y - 5, W, 94, f + i); }
  more(l, 62, 438, f, 4, v.n);
}
void alert(P& p) {
  const View& v = p.v; List& l = p.l; float k = back_out((float)v.age / 400); l.shift(-40 * (1 - k), 0); rope(l); clips(l, 14, 272, GR, 8); cloth(l, SWALLOW, 26, 14, 342 * (.6f + .4f * k), 272, F2); icon(l, v.icon, 26, 14, 96);
  l.fit(136, 26, 200, 42, v.title, WH, 1, LEFT, 50); l.para(138, 80, 200, 19, v.small, GR, 0, 23, 2); size_t n = strlen(v.body); l.para(44, 130, n > 34 ? 262 : 250, n > 34 ? 28 : 36, v.body, WH, 1, n > 34 ? 34 : 42, n > 34 ? 4 : 3);
  for (int i = 0; i < 2 && i < v.n; i++) { bool on = v.sel == i; float y = i ? 378.f : 300.f, h = i ? 60.f : 70.f; if (i) cloth(l, SWALLOW, 26, y, 338, h, on ? Y : F1); else l.rect(26, 300, 220, 70, on ? Y : F1); l.text(46, y + (i ? 17 : 16), i ? 22 : 30, v.it[i].big, on ? K : WH); p.h.add(0, (int)y - 4, W, (int)h + 8, i); } l.shift(0, 0);
}

// ---------------------------------------------------------------- sky and tools
void sky(P& p) {
  const View& v = p.v; List& l = p.l; bool night = v.nh && (v.hours[0] >= 20 || v.hours[0] < 7), wet = v.nh && (v.conds[0] == wx::SNOW || v.conds[0] == wx::RAIN || v.conds[0] == wx::STORM); l.ring(188, 236, 92, 0, night ? 0x4a5058 : Y); l.rect(0, 236, W, 212, F1);
  if (wet) { static const int D[][2] = {{40, 120}, {76, 176}, {306, 110}, {334, 170}, {20, 206}, {120, 112}, {250, 128}}; for (auto& d : D) if (v.conds[0] == wx::SNOW) l.rect(d[0], d[1], 8, 8, GR); else l.rect(d[0], d[1], 4, 18, 0x4b6a92); }
  num(l, v.num, 18, 18, 82, WH); float x = 34 + num_w(v.num, 82); l.fit(x, 24, 360 - x, 24, v.big, WH); l.para(x, 56, 356 - x, 19, v.small, WH, 0, 23, 2);
  int lo = 127, hi = -127; for (int i = 0; i < v.nh; i++) { if (v.temps[i] < lo) lo = v.temps[i]; if (v.temps[i] > hi) hi = v.temps[i]; } float s = 60.f / (hi - lo > 6 ? hi - lo : 6);
  for (int i = 0; i < v.nh; i++) { int q = 12 + i * 70, h = 30 + (int)((v.temps[i] - lo) * s); bool w = v.conds[i] == wx::SNOW || v.conds[i] == wx::RAIN || v.conds[i] == wx::STORM; l.rect(q, 372 - h, 60, h, w ? B : 0x3a3e44); char t[8]; snprintf(t, sizeof t, "%d", v.hours[i]); l.text((float)q + 30, 377, 18, t, GR, 1, CENTER); snprintf(t, sizeof t, "%d\u00b0", v.temps[i]); l.text((float)q + 30, 376.f - h, 18, t, WH, 1, CENTER); }
  l.fit(16, 244, 336, 20, v.body, WH, 0); l.text(16, 412, 19, v.extra[0], WH); l.text(352, 412, 19, v.extra[1], WH, 1, RIGHT); p.h.add(0, 0, W, H, HIT_BACK);
}
void skyoff(P& p) {
  const View& v = p.v; List& l = p.l; num(l, v.num, 18, 76, 82, WH); l.rect(0, 186, W, 106, F2); if (v.level != 0) { bool dn = v.level < 0; float b = dn ? 268.f : 204.f; l.rect(296, 208, 8, 56, Y); const float q[] = {276, dn ? 246.f : 226.f, 324, dn ? 246.f : 226.f, 300, dn ? b + 4 : b - 4}; l.poly(q, 3, Y); } l.rect(0, 296, W, 86, F1); head(p, v.icon, v.title);
  float x = 188, z = fit_size(v.big, 172, 2, 22, 17, 1), lh = roundf(z * 1.14f); int k = l.para(x, 74, 172, z, v.big, WH, 1, lh, 3); l.para(x, 80 + k * lh, 172, 18, v.small, GR, 0, 21, 2); l.text(18, 200, 33, v.extra[0], WH, 1, LEFT, 40); l.text(18, 244, 20, v.extra[1], SOFT, 0); l.para(18, 308, 330, 20, v.body, SOFT, 0, 26, 2); foot(p);
}
void level(P& p) {
  const View& v = p.v; List& l = p.l; uint32_t c = v.ok ? K : WH, g = v.ok ? K : GR; if (v.ok) l.rect(0, 0, W, H, Y); else { float t = tanf(v.level * .01745f) * 184, y = 224; t = t > 400 ? 400 : t < -400 ? -400 : t; const float q[] = {0, y - t, 368, y + t, 368, 448, 0, 448}; l.poly(q, 4, B); }
  l.rect(182, 124, 4, 200, g); l.rect(84, 222, 200, 4, g); l.ring(184, 224, 67, 61, g); float bx = v.level * 10, by = v.level2 * 10, m = sqrtf(bx * bx + by * by); if (m > 96) { bx *= 96 / m; by *= 96 / m; } l.ring(184 + bx, 224 + by, v.ok ? 36 : 34, 0, v.ok ? K : Y);
  num(l, v.num, 18, 20, 62, c); l.text(30 + num_w(v.num, 62), 28, 23, v.big, c); num(l, v.extra[1], 18, 368, 62, c); l.text(30 + num_w(v.extra[1], 62), 380, 23, v.small, c); l.text(350, 388, 22, "Zero", v.ok ? K : Y, 1, RIGHT); p.h.add(0, 0, W, 330, HIT_BACK); p.h.add(240, 366, 128, 82, 0);
}
void torch(P& p) { const View& v = p.v; List& l = p.l; uint32_t bg = v.ok ? 0xf01800 : 0xfffaf0, c = v.ok ? 0x1c0200 : 0x4a4538; l.rect(0, 0, W, H, bg); l.text(18, 14, 46, v.big, c, 1, LEFT, 52); l.text(18, 66, 20, v.small, c); for (int i = 0; i < 2; i++) { float w = text_width(1, 22, v.it[i].big), x = i ? 350 - w : 18; l.text(x, 404, 22, v.it[i].big, c, 1, LEFT, 28); if (v.sel == i) l.rect((int)x, 434, (int)w, 4, c); } p.h.add(0, 380, 230, 68, 0); p.h.add(230, 380, 138, 68, 1); }
void qr(P& p) { const View& v = p.v; List& l = p.l; l.rect(0, 0, W, 268, F1); l.rect(64, 14, 240, 240, 0xffffff); uint32_t r[QR_N]; if (qr_make(v.body, r)) l.bits(82, 32, 7, r, QR_N, 0x000000); l.text(18, 273, 26, "Scan to join", WH); l.text(18, 306, 20, v.extra[0], WH); l.text(18, 332, 20, v.extra[1], Y); l.text(18, 359, 19, "then open 192.168.4.1", WH, 0); foot(p); p.h.add(0, 0, W, 268, HIT_BACK); }
void joined(P& p) { const View& v = p.v; List& l = p.l; l.rect(0, 70, W, 150, B); l.rect(0, 224, W, 76, F1); l.rect(0, 304, W, 76, F1); head(p, v.icon, v.title); l.text(18, 84, 24, v.big, WH); l.text(18, 118, 46, "192.168.4.1", WH, 1, LEFT, 56); l.text(18, 180, 19, "in its browser", WH, 0); l.text(18, 236, 20, v.extra[0], WH); l.text(18, 264, 20, v.extra[1], GR, 0); l.para(18, 316, 336, 19, "Only phones on this Wi-Fi can open it.", SOFT, 0, 25, 2); foot(p); }
void download(P& p) { const View& v = p.v; List& l = p.l; float d = 6 * sinf((float)v.age / 260); const float q[] = {184, 242 + d, 70, 128 + d, 298, 128 + d}; l.rect(132, (int)(14 + d), 104, 116, Y); l.poly(q, 3, Y); l.rect(0, 252, W, 14, F2); l.rect(0, 252, (int)(W * v.level), 14, Y); l.fit(18, 276, 336, 34, v.big, WH); l.text(18, 318, 20, v.small, GR, 0); l.text(18, 346, 20, v.body, GR, 0); foot(p); }
void flags3(P& p) { const View& v = p.v; List& l = p.l; rope(l, 60, 390); head(p, v.icon, v.title); for (int i = 0; i < 3; i++) { int y = 70 + i * 106; bool on = v.sel == i; clips(l, (float)y, 98); l.rect(26, y, 342, 98, on ? Y : F2); icon(l, v.it[i].icon, 26, (float)y, 98); l.fit(140, (float)y + 20, 180, 29, v.it[i].big, on ? K : WH, 1, LEFT, 34); l.fit(140, (float)y + 54, 216, 19, v.it[i].small, on ? K : SOFT, 0, LEFT, 24); if (on) { const float a[] = {334, y + 26.f, 334, y + 42.f, 324, y + 34.f}, b[] = {344, y + 26.f, 344, y + 42.f, 354, y + 34.f}; l.poly(a, 3, K); l.poly(b, 3, K); } p.h.add(0, y - 4, W, 106, i); } l.text(18, 400, 19, v.hint, GR, 0); }

// ---------------------------------------------------------------- start-up, choosing, SOS
const uint32_t SR = 0xc8101d;
void boot(P& p) { // the S goes up the rope flag by flag, and comes down again when it switches off
  const View& v = p.v; List& l = p.l; bool bye = v.layout == L_BYE; float t = bye ? 900 - (float)v.age : (float)v.age; rope(l);
  static const struct { int a, b, c, d; uint32_t col; } M[] = {{0, 0, 104, 26, Y}, {0, 28, 30, 24, 0x5d6267}, {0, 54, 104, 26, WH}, {74, 82, 30, 24, 0x3f6ea6}, {0, 108, 104, 26, RD}};
  for (int i = 0; i < 5; i++) { float k = ease_out((t - i * 110) / 320); if (k <= 0) continue; l.rect(26 + (int)(M[i].a * 2.1f), (int)(24 + M[i].b * 2.1f + 90 * (1 - k)), (int)(M[i].c * 2.1f), (int)(M[i].d * 2.1f), M[i].col); if (M[i].a == 0) clips(l, 24 + M[i].b * 2.1f + 90 * (1 - k), M[i].d * 2.1f, GR, 5); }
  float z = fit_size(v.big, 326, 1, 52, 30, 1); l.text(30, 326, z, v.big, WH, 1, LEFT, 60); l.para(31, 388, 322, 20, v.small, SOFT, 0, 26, 2);
}
void pick(P& p) {
  const View& v = p.v; List& l = p.l; l.text(18, 8, 31, v.big, WH, 1, LEFT, 38); l.para(18, 48, 336, 19, v.body, SOFT, 0, 24, 2); rope(l, 104, H);
  for (int i = 0; i < v.n; i++) { float y = 110.f + i * 84, k = back_out(((float)v.age - i * 60) / 350); bool on = v.sel == i; uint32_t c = on ? K : WH; l.shift(-40 * (1 - k), 0); clips(l, y, 78); cloth(l, PENNANT, 26, y, 338, 78, on ? Y : F2); icon(l, v.it[i].icon, 32, y + 15, 48, false, c); l.fit(92, y + 13, 246, 27, v.it[i].big, c, 1, LEFT, 32); squeeze(l, 92, y + 45, 254, 19, 17, v.it[i].small, on ? K : SOFT, 0, LEFT, 23); l.shift(0, 0); p.h.add(0, (int)y - 3, W, 84, i); }
}
void faces(P& p) {
  const View& v = p.v; List& l = p.l; preview(p, F2, WH, 7); l.text(18, 306, 30, NAME[v.pick], WH, 1, LEFT, 36); l.fit(18, 343, 336, 19, v.body[0] ? v.body : ABOUT[v.pick], SOFT, 0, LEFT, 24);
  for (int i = 0; i < v.n && i < 2; i++) { int x = i ? 212 : 0, w = i ? 156 : 208; bool on = v.sel == i; l.rect(x, 384, w, 64, on ? Y : F2); l.fit((float)x + 14, 402, (float)w - 22, 22, v.it[i].big, on ? K : WH, 1, LEFT, 28); p.h.add(x, 378, w, 70, i); }
}
void soshold(P& p) { // the red flag goes up as long as you hold
  const View& v = p.v; List& l = p.l; float h = H * v.level; rope(l); if (h > 40) cloth(l, SWALLOW, 26, H - h, 342, h, SR); else l.rect(26, H - (int)h, 342, (int)h, SR); l.text(40, 14, 118, "SOS", 0xffffff, 1, LEFT, 116); l.para(42, 200, 278, 33, v.big, 0xffffff, 1, 40, 3); l.text(42, 400, 22, v.small, 0xffffff);
}
void sos(P& p) {
  const View& v = p.v; List& l = p.l; rope(l, 0, 376); clips(l, 0, 376, WH, 9); cloth(l, SWALLOW, 26, 0, 342, 376, SR); bool r = v.pick; l.text(40, 8, r ? 74.f : 112.f, "SOS", 0xffffff, 1, LEFT, r ? 78.f : 112.f);
  float y = r ? 96 : 130, z = fit_size(v.big, 284, r ? 2 : 3, r ? 39 : 32, 26, 1), lh = roundf(z * 1.17f); int n = l.para(42, y, 284, z, v.big, 0xffffff, 1, lh, 3); y += n * lh + 8; float b = fit_size(v.body, 280, (int)(((r ? 338 : 368) - y) / 27), r ? 24 : 21, 19, r); l.para(42, y, 284, b, v.body, 0xffffff, r, roundf(b * 1.28f), (int)(((r ? 340 : 372) - y) / (b * 1.28f))); if (r) l.fit(42, 342, 310, 19, v.small, 0xffffff, 0, LEFT, 26);
  l.fit(20, 396, 240, 22, v.hint, WH, 1, LEFT, 36); l.text(352, 398, 19, v.right, SOFT, 0, RIGHT, 32);
}
void two(P& p, uint32_t lit, uint32_t lit_ink) { for (int i = 0; i < p.v.n && i < 2; i++) { int y = p.v.n == 1 || i ? 374 : 296; bool on = p.v.sel == i; p.l.rect(0, y, W, 74, on ? lit : F2); squeeze(p.l, 20, (float)y + 18, 332, 28, 20, p.v.it[i].big, on ? lit_ink : WH, 1, LEFT, 38); p.h.add(0, y - 2, W, 76, i); } }
void sosover(P& p) { const View& v = p.v; List& l = p.l; rope(l, 0, 286); clips(l, 14, 262); l.rect(26, 14, 342, 262, F1); icon(l, IC_SOS, 26, 14, 84); l.text(126, 34, 38, v.big, WH, 1, LEFT, 46); l.para(44, 122, 306, 26, v.body, WH, 1, 34, 4); two(p, Y, K); }
void sosfriend(P& p) {
  const View& v = p.v; List& l = p.l; int bottom = v.n > 1 ? 286 : 364; rope(l, 0, bottom); clips(l, 0, (float)bottom, WH, 9); cloth(l, SWALLOW, 26, 0, 342, (float)bottom, SR); l.para(42, 8, 300, 40, v.big, 0xffffff, 1, 44, 2); if (v.aimed) arrow(l, 92, 178, v.deg, .95f, 0xffffff); float x = v.aimed ? 156 : 42, w = 328 - x;
  squeeze(l, x, 122, w, 42, 26, v.num, 0xffffff, 1, LEFT, 52); l.para(x + 1, 178, w, 20, v.small, 0xffffff, 0, 25, 2); l.fit(x + 1, 232, w + 10, 19, v.hint, 0xffffff, 0, LEFT, 25); if (v.body[0]) l.text(20, 390, 28, v.body, WH, 1, LEFT, 38); two(p, 0xffffff, SR);
}

void banner(P& p) {
  const View& v = p.v; List& l = p.l; p.h.n = 0; l.shade(0, 118, W, H - 118, 115); l.shift(0, -120 * (1 - back_out(v.ban.slide))); l.rect(0, 0, W, 118, 0); uint32_t bg = v.ban.tone == AMBER ? Y : F2; cloth(l, SWALLOW, 0, 8, 368, 102, bg);
  bool own = bg == Y && v.ban.icon == IC_AIR; if (own) l.rect(0, 8, 102, 102, F1); icon(l, v.ban.icon, 0, 8, 102, !own); l.fit(118, 22, 208, 28, v.ban.big, ink(bg), 1, LEFT, 34); l.para(118, 59, 210, 19, v.ban.small, ink2(bg), 0, 23, 2); l.shift(0, 0); p.h.add(0, 124, W, H - 124, HIT_LEAVE); p.h.add(0, 0, W, 118, HIT_BANNER);
}
} // namespace

void draw_hoist(P& p) {
  switch (p.v.layout) {
    case L_HOME: home(p); break; case L_DIM: dim(p); break; case L_SAY: say(p); break; case L_STACK: stack(p); break; case L_TILES: tiles(p); break; case L_QUICK: quick(p); break; case L_AIR: air(p); break; case L_ONE: one(p); break; case L_CHAN: chan(p); break; case L_BARS: bars(p); break;
    case L_SWEEP: sweep(p); break; case L_FIND: find(p); break; case L_ROWS: rows(p); break; case L_CARD: card(p); break; case L_WHERE: where(p); break; case L_NAMES: names(p); break; case L_GO: going(p); break; case L_THERE: there(p); break; case L_CHAT: chat(p); break; case L_REPLY: reply(p); break; case L_ALERT: alert(p); break;
    case L_SKY: sky(p); break; case L_SKYOFF: skyoff(p); break; case L_LEVEL: level(p); break; case L_TORCH: torch(p); break; case L_QR: qr(p); break; case L_JOINED: joined(p); break; case L_DOWNLOAD: download(p); break; case L_FLAGS: flags3(p); break;
    case L_BOOT: case L_BYE: boot(p); break; case L_PICK: pick(p); break; case L_FACES: faces(p); break; case L_SOSHOLD: soshold(p); break; case L_SOS: sos(p); break; case L_SOSOVER: sosover(p); break; case L_SOSFRIEND: sosfriend(p); break;
    default: break;
  }
  if (p.v.ban.on) banner(p);
}
}}
