// Ember: red and dim, for the dark. Solid shapes, no outlines. Brighter means closer, stronger or lit.
#include "face.h"
#include "qr.h"
#include <math.h>
#include <stdlib.h>
namespace ss { namespace os {
using namespace gfx; using namespace face;
namespace {
// five steps of the same red, and the ink used on the brightest one
const uint32_t C1 = 0xff5a30, C2 = 0xdd4322, C3 = 0xa02c17, C4 = 0x5a180b, C5 = 0x2c0a04, PILL = 0xd8442a, INK = 0x140300;
uint32_t heat(float t) { // C4 to C1
  t = t < 0 ? 0 : t > 1 ? 1 : t; auto m = [&](int sh) { int a = (C4 >> sh) & 255, b = (C1 >> sh) & 255; return (uint32_t)(a + (b - a) * t) << sh; }; return m(16) | m(8) | m(0);
}
void sil(List& l, uint8_t k, float x, float y, float s, uint32_t c) { if (k < SIL_COUNT) l.path(SOLIDS[k], x, y, s / 100, c); }
void ptr(List& l, float cx, float cy, float s, float deg, uint32_t c) { float r = deg * .01745329f, k = s / 100, x = -50 * k, y = -52 * k; l.path(SOLIDS[IC_GO], cx + x * cosf(r) - y * sinf(r), cy + x * sinf(r) + y * cosf(r), k, c, deg); }
// solid round digits, `h` high in total, `t` = pen width against the height
float pens(List* l, const char* s, float x, float top, float h, uint32_t c, float t = .17f, float wide = 1) {
  float k = h / (1 + t), x0 = x;
  for (; *s; s++) { char ch = *s; if ((unsigned char)ch == 0xC2) continue; if ((unsigned char)ch == 0xB0) ch = 'o'; const char* q = strchr(STROKE_CHARS, ch); if (!q) continue; const Stroke& d = PEN_DIGITS[q - STROKE_CHARS];
if (l) l->stroke(d.p, x + t * k / 2, top + h - t * k / 2, k / 1000 * wide, k / 1000, (ch == 'o' ? .1f : t) * k, c);
    x += (d.adv / 1000.f * wide + t + .13f) * k; }
  return x - x0 - .13f * k;
}
void num(List& l, const char* s, float x, float top, float h, uint32_t c) { pens(&l, s, x, top, h, c); }
float num_w(const char* s, float h) { return pens(nullptr, s, 0, 0, h, 0); }
void bar(List& l, float x, float y, float w, float h, uint32_t c) { l.round((int)x, (int)y, (int)fmaxf(w, h), (int)h, (int)h / 2, c); }

void head(P& p, const char* t, const char* r = "") {
  float rw = r[0] ? text_width(F_ROUND, 20, r) : 0; p.l.fit(18, 12, 332 - (rw ? rw + 14 : 0), 25, t, C1, F_ROUNDB, LEFT, 30); if (r[0]) p.l.text(350, 14, 20, r, C2, F_ROUND, RIGHT, 26);
  if (p.v.back) p.h.add(0, 0, 230, 54, HIT_BACK);
}
void pill(P& p, int i, int x, int y, int w, int h, float size, bool lit) { p.l.round(x, y, w, h, 18, lit ? PILL : C5); squeeze(p.l, (float)x + (w < 190 ? 15 : 18), (float)y + ((float)h - size * 1.2f) / 2, (float)w - (w < 190 ? 26 : 30), size, 18, p.v.it[i].big, lit ? INK : C1, lit ? F_ROUNDB : F_ROUND); }
void foot(P& p, int b = -1) { // widths follow the words
if (b < 0) b = p.v.body_items();
  int n = p.v.n - b; if (n < 1) return; if (n > 2) n = 2;
  if (n == 1) { pill(p, b, 12, 386, 344, 56, 25, p.v.sel == b); p.h.add(0, 380, W, 68, b); return; }
  float a = text_width(F_ROUNDB, 22, p.v.it[b].big) + 36, c = text_width(F_ROUNDB, 22, p.v.it[b + 1].big) + 36, k = 336 / (a + c); int w = (int)(a * k); if (w < 104) w = 104; if (w > 232) w = 232;
  pill(p, b, 12, 386, w, 56, 22, p.v.sel == b); pill(p, b + 1, 20 + w, 386, 336 - w, 56, 22, p.v.sel == b + 1); p.h.add(0, 380, 16 + w, 68, b); p.h.add(16 + w, 380, W - 16 - w, 68, b + 1);
}
void more(List& l, int y0, int y1, int first, int vis, int n) { if (n <= vis) return; float h = (float)(y1 - y0); l.round(361, y0, 5, (int)h, 2, C5); l.round(361, y0 + (int)(h * first / n), 5, (int)(h * vis / n), 2, C3); }
void dots(P& p, float x, float y) { if (!p.v.blink) return; int k = (int)(p.v.age / 350) % 3; for (int i = 0; i < 3; i++) p.l.ring(x + i * 26, y, 7, 0, i == k ? C1 : C4); }
// how strong it was, as one solid hill
void hill(List& l, const int8_t* s, int n, int cap, float x, float y, float w, float h, uint32_t c) {
if (n < 1) return;
  float q[2 * 36], st = w / (cap - 1); int m = 0; if (n > 32) n = 32; float x0 = x + (cap - n) * st; q[m++] = x0 - 18; q[m++] = y + h; 
  for (int i = 0; i < n; i++) { float v = (s[i] + 95) / 65.f; v = v < .04f ? .04f : v > 1 ? 1 : v; q[m++] = x0 + i * st; q[m++] = y + h - h * v; } if (n == 1) { q[m++] = x0 + st; q[m++] = q[3]; }
  q[m] = q[m - 2]; m++; q[m++] = y + h; l.area(q, m / 2, c); l.line(q, m / 2 - 1, 8, c);
}

// ---------------------------------------------------------------- Home and the dim clock
void clock(List& l, const char* s, float y, float h, float gap, float t, uint32_t c, uint32_t d) { // hours over minutes
  for (int i = 0; i < 5; i++) if (i != 2 && s[i]) { char q[2] = {s[i], 0}; int r = i > 2, k = r ? i - 3 : i; pens(&l, q, (k ? 268.f : 96.f) - pens(nullptr, q, 0, 0, h, 0, t, 1.12f) / 2, y + r * (h + gap), h, r ? d : c, t, 1.12f); }
}
void home(P& p) {
  const View& v = p.v; List& l = p.l; clock(l, v.num, 16, 124, 14, .21f, 0x8f2815, 0xe04a28); p.h.add(0, 0, W, 284, HIT_TOOLS); if (v.n < 1) return;
  const Item& t = v.it[v.sel < v.n ? v.sel : 0]; bool need = t.tone == AMBER || t.tone == RED; l.round(8, 290, 352, 80, 20, need ? C4 : v.lit ? C5 : 0x180502); sil(l, silhouette(t.icon, t.small), 22, 306, 46, need ? C1 : C3);
  l.fit(88, 297, 238, 29, t.big, C1, F_ROUNDB, LEFT, 34); l.fit(88, 333, 238, 20, t.small, need ? C1 : C2, F_ROUND, LEFT, 26); for (int i = 0; i < v.n && i < 3; i++) l.ring(343, 312.f + i * 18, 5, 0, i == v.sel ? C1 : need ? C3 : C4);
  float x = 20 + text_width(F_ROUND, 20, v.small) + 18; l.text(20, 402, 20, v.small, C2, F_ROUND, LEFT, 26); for (int i = 0; i < 2; i++) if (v.extra[i][0]) { l.text(x, 402, 20, v.extra[i], C1, F_ROUNDB, LEFT, 26); x += text_width(F_ROUNDB, 20, v.extra[i]) + 14; } l.text(348, 402, 20, v.right, C2, F_ROUND, RIGHT, 26);
  p.h.add(0, 286, 304, 88, v.sel); p.h.add(304, 286, 64, 88, HIT_NEXT); p.h.add(230, 380, 138, 68, HIT_QUICK);
}
void dim(P& p) {
  const View& v = p.v; List& l = p.l; static const int DX[] = {0, 3, 3, 0}, DY[] = {0, 0, 4, 4}; l.shift((float)DX[v.pick & 3], (float)DY[v.pick & 3]); clock(l, v.num, 24, 118, 16, .13f, 0x7a2010, 0xa83019);
  if (v.tone == 1) { l.shift(0, 0); l.round(10, 292, 348, 146, 20, C5); l.text(28, 302, 32, "Locked", C1, F_ROUNDB, LEFT, 38); l.para(28, 344, 318, 21, "Slide the switch on the side to unlock. SOS still works.", C2, F_ROUND, 27, 3); return; }
  if (v.tone == 2) { bar(l, 20, 318, 324, 40, C5); bar(l, 20, 318, 324 * v.level, 40, 0x7a2010); l.text(22, 372, 26, v.right, C2, F_ROUNDB); l.text(344, 372, 24, v.big, C2, F_ROUND, RIGHT); l.shift(0, 0); return; }
  float x = 20; for (int i = 0; i < 3 && i < v.n; i++) { const Item& t = v.it[i]; bool need = t.tone == AMBER || t.tone == RED; float w = text_width(F_ROUND, 21, t.val); if (i == 0 || x + w < 348) { l.fit(x, 316, 328, need ? 26 : 21, t.val, need ? C2 : C3, need ? F_ROUNDB : F_ROUND, LEFT, 32); x += (need ? text_width(F_ROUNDB, 26, t.val) : w) + 26; } }
  l.text(20, 400, 20, v.small, C3, F_ROUND); l.text(344, 400, 20, v.right, C3, F_ROUND, RIGHT); l.shift(0, 0);
}

// ---------------------------------------------------------------- shared layouts
void say(P& p) {
  const View& v = p.v; List& l = p.l; bool warn = v.tone == RED; head(p, v.title, v.right); sil(l, silhouette(v.icon, v.title), 20, 62, 82, warn ? C1 : C3); dots(p, 292, 104);
  float z = fit_size(v.big, 330, 1, 42, 33, F_ROUNDB); if (wraps(v.big, 330, z, F_ROUNDB) > 1) z = fit_size(v.big, 330, 2, 42, 30, F_ROUNDB); int n = l.para(18, 158, 332, z, v.big, C1, F_ROUNDB, roundf(z * 1.12f), 2); float y = 158 + n * roundf(z * 1.12f) + 8; l.para(18, y, 332, 22, v.body, C2, F_ROUND, 27, (int)((380 - y) / 27)); foot(p, 0);
}
void stack(P& p) {
  const View& v = p.v; List& l = p.l; int b = v.body_items(), end = v.n > b ? 380 : 444, y0 = 54, vis = b < 4 ? b : 4; if (b && v.it[0].has_deg && vis > 3) vis = 3; if (b > 4 && v.n == b) vis = 5; if (vis < 1) vis = 1;
  int h = (end - y0) / vis - 4; if (h > 100) h = 100; int first = window(b, vis, v.sel < b ? v.sel : b - 1); head(p, v.title, v.right);
  for (int i = 0; i < vis && first + i < b; i++) {
    const Item& t = v.it[first + i]; int y = y0 + i * (h + 4); bool on = v.sel == first + i, off = t.tone == DIMMED, need = t.shape == SWALLOW || t.tone == RED; uint32_t c = on || need ? C1 : off ? C3 : C2; if (on) l.round(8, y, 350, h, 20, C4);
    float s = fminf(56, h - 18.f), tx = 24 + (t.has_deg ? 92 : 80); if (t.has_deg) ptr(l, 62, (float)y + h / 2.f, 76, t.deg, on ? C1 : C3); else sil(l, silhouette(t.icon, t.big), 24, (float)y + (h - s) / 2, s, on || need ? C1 : C3);
    float bs = t.has_deg ? 38 : t.small[0] ? 27 : 26, tot = bs * 1.18f + (t.small[0] ? 25 : 0), ty = y + (h - tot) / 2, w = 346 - tx; if (!t.small[0]) { int k = l.para(tx, y + (h - (wraps(t.big, w, 26, F_ROUNDB) > 1 ? 58.f : 29.f)) / 2, w, 26, t.big, c, F_ROUNDB, 29, 2); (void)k; }
    else { l.fit(tx, ty, w, bs, t.big, c, F_ROUNDB, LEFT, roundf(bs * 1.18f)); squeeze(l, tx, ty + bs * 1.18f, w, 20, 17, t.small, on ? C1 : off ? C3 : C2, F_ROUND, LEFT, 25); }
    p.h.add(0, y - 2, W, h + 4, first + i);
  }
  more(l, y0, end - 4, first, vis, b); foot(p);
}
void tiles(P& p) {
  for (int i = 0; i < p.v.n; i++) { int x = (i % 3) * 122, y = 6 + (i / 3) * 110; bool on = p.v.sel == i && p.v.lit; if (on) p.l.round(x + 5, y, 114, 106, 20, C4); p.l.path(SOLIDS[p.v.it[i].icon], (float)x + 30, (float)y + 8, .6f, on ? C1 : C3); p.l.text((float)x + 62, (float)y + 74, 19, p.v.it[i].big, on ? C1 : C2, F_ROUND, CENTER, 25); p.h.add(x, y, 122, 108, i); }
}
void quick(P& p) {
  const View& v = p.v; List& l = p.l; auto cell = [&](int i, int x, int y, int w, int h, bool on) { bool lit = v.sel == i; l.round(x, y, w, h, 16, lit ? C1 : on ? C4 : C5); if (lit && !on) l.round(x + 4, y + 4, w - 8, h - 8, 13, C5); };
  for (int i = 0; i < 8; i++) { int x = 12 + (i % 2) * 176, y = 10 + (i / 2) * 62; bool on = v.it[i].on, lit = v.sel == i; cell(i, x, y, 168, 56, on); l.text((float)x + 18, (float)y + 14, 23, v.it[i].big, lit && on ? INK : on ? C1 : C3, on ? F_ROUNDB : F_ROUND, LEFT, 28); l.ring((float)x + 146, (float)y + 28, 7, on ? 0 : 4, lit && on ? INK : on ? C1 : C3); p.h.add(x - 6, y - 3, 180, 62, i); }
  bool on = v.sel == 8; l.round(12, 260, 344, 56, 18, on ? C1 : C5); if (on) l.round(16, 264, 336, 48, 15, C5); l.round(16, 264, (int)(336 * v.it[8].level), 48, 15, 0x8f2815); l.text(30, 273, 23, v.it[8].big, C1, F_ROUNDB, LEFT, 28); l.text(340, 275, 19, v.small, C1, F_ROUND, RIGHT, 24); p.h.add(0, 257, W, 62, 8);
  for (int i = 0; i < 4 && 9 + i < v.n; i++) { int x = 12 + (i % 2) * 176, y = 324 + (i / 2) * 60; cell(9 + i, x, y, 168, 54, v.sel == 9 + i); l.fit((float)x + 18, (float)y + 14, 140, 21, v.it[9 + i].big, v.sel == 9 + i ? INK : C2, F_ROUND, LEFT, 26); p.h.add(x - 6, y - 3, 180, 60, 9 + i); }
}
void rows(P& p) {
  const View& v = p.v; List& l = p.l; int step = v.n > 7 ? 48 : v.n > 6 ? 52 : v.n > 5 ? 54 : 56; head(p, v.title, v.right);
  for (int i = 0; i < v.n; i++) { const Item& t = v.it[i]; int y = 54 + i * step, h = step - 4; bool on = v.sel == i, st = t.act == A_STEP; if (on) l.round(8, y, 352, h, 16, C4); uint32_t c = on ? C1 : C2; float ty = (float)y + (h - 28) / 2.f, lw = text_width(F_ROUNDB, 23, t.big);
    if (t.small[0]) { l.text(20, ty, 21, "Use", c, F_ROUNDB, LEFT, 28); l.fit(346, ty, 270, 19, t.small, c, F_ROUND, RIGHT, 28); }
    else { l.text(20, ty, 23, t.big, c, F_ROUNDB, LEFT, 28); if (t.val[0]) { float right = st && on ? 322.f : 346.f; l.fit(right, ty, right - 20 - lw - (st && on ? 34 : 14), 22, t.val, C1, F_ROUND, RIGHT, 28);
        if (st && on) { float cy = (float)y + h / 2.f, tx = right - text_width(F_ROUND, 22, t.val) - 12; const float a[] = {tx, cy - 8, tx, cy + 8, tx - 10, cy}, b[] = {336, cy - 8, 336, cy + 8, 346, cy}; l.poly(a, 3, C1); l.poly(b, 3, C1); } } }
    p.h.add(0, y, W, step, i); }
  int y = 54 + v.n * step + 8; if (v.body[0] && y < 400) l.para(20, (float)y, 330, 20, v.body, C2, F_ROUND, 25, (H - 4 - y) / 25);
}
void card(P& p) {
  const View& v = p.v; List& l = p.l; int y0;
  if (v.pick) { sil(l, v.icon, 20, 24, 84, C3); l.fit(128, 24, 226, 40, v.title, C1, F_ROUNDB, LEFT, 48); l.text(130, 74, 21, v.small, C2, F_ROUND); p.h.add(0, 0, W, 116, HIT_BACK); y0 = 124; }
  else { head(p, v.title, v.right); if (v.aimed) ptr(l, 76, 124, 108, v.deg, v.tone == RED ? C1 : PILL); else sil(l, silhouette(v.icon, v.title), 26, 74, 88, C3); squeeze(l, 142, 76, 214, 46, 28, v.big, C1, F_ROUNDB, LEFT, 54); l.fit(143, 132, 214, 21, v.small, C2, F_ROUND, LEFT, 26); y0 = 194; }
  int step = v.pick ? (v.n > 4 ? 62 : 72) : v.hint[0] ? 54 : 60; for (int i = 0; i < v.n; i++) { pill(p, i, 10, y0 + i * step, 348, step - 6, v.pick ? 27 : 25, v.sel == i); p.h.add(0, y0 + i * step - 3, W, step, i); }
  if (v.hint[0]) l.text(20, 416, 20, v.hint, C2, F_ROUND, LEFT, 26);
}

// ---------------------------------------------------------------- radio
void air(P& p) { // strength is length and heat
  const View& v = p.v; List& l = p.l; int b = v.body_items(), vis = 5, f = window(b, vis, v.sel < b ? v.sel : 0); head(p, v.title, v.right);
  for (int i = 0; i < vis && f + i < b; i++) { const Item& t = v.it[f + i]; int y = 54 + i * 65; bool on = v.sel == f + i, off = t.tone == DIMMED; float lv = t.level < .03f ? .03f : t.level > 1 ? 1 : t.level; uint32_t c = on ? C1 : off ? C3 : C2; if (on) l.round(8, y, 350, 62, 18, C4);
    l.fit(20, (float)y + 5, on ? 176 : 262, 23, t.big, c, F_ROUNDB, LEFT, 28); if (on) l.text(292, (float)y + 7, 19, off ? "Quiet" : t.small + (strncmp(t.small, "Channel ", 8) ? 0 : 0), C1, F_ROUND, RIGHT, 26); l.text(346, (float)y + 5, 22, t.val, c, F_ROUND, RIGHT, 28);
    bar(l, 20, (float)y + 39, 326, 14, on ? C5 : 0x1f0602); bar(l, 20, (float)y + 39, 326 * lv, 14, off ? C4 : heat(on ? 1 : .15f + lv * .6f)); p.h.add(0, y, W, 65, f + i); }
  more(l, 56, 376, f, vis, b); foot(p);
}
void one(P& p) {
  const View& v = p.v; List& l = p.l; head(p, v.title); num(l, v.num, 20, 58, 78, C1); float x = 40 + num_w(v.num, 78); l.fit(x, 60, 354 - x, 27, v.big, C1, F_ROUNDB, LEFT, 34); l.fit(x, 98, 354 - x, 21, v.small, C2, F_ROUND, LEFT, 27); hill(l, v.series, v.ns, 15, 0, 154, 368, 112, C3);
  for (int i = 0; i < 2; i++) { float y = 284.f + i * 48; l.round(8, (int)y, 352, 44, 16, C5); l.text(22, y + 8, 21, v.extra[i * 2], C2, F_ROUND, LEFT, 28); l.fit(346, y + 8, 216, 21, v.extra[i * 2 + 1], C1, F_ROUND, RIGHT, 28); } foot(p);
}
void chan(P& p) {
  const View& v = p.v; List& l = p.l; head(p, v.title); l.fit(18, 54, 334, 42, v.big, C1, F_ROUNDB, LEFT, 50); l.fit(19, 108, 332, 21, v.small, C2, F_ROUND, LEFT, 27);
  for (int i = 0; i < 13; i++) { int h = 10 + v.bars[i] * 210 / 100, x = 12 + (int)(i * 26.6f); bool b = i + 1 == v.pick; l.round(x, 396 - h, 23, h, 8, b ? C1 : 0x8f2815); char t[4]; snprintf(t, sizeof t, "%d", i + 1); l.text((float)x + 11.5f, 404, 18, t, b ? C1 : C2, b ? F_ROUNDB : F_ROUND, CENTER, 24); } p.h.add(0, 54, W, 394, HIT_BACK);
}
void bars(P& p) {
  const View& v = p.v; List& l = p.l; head(p, v.title, v.right); int vis = 5, f = window(v.n, vis, v.sel);
  for (int i = 0; i < vis && f + i < v.n; i++) { const Item& t = v.it[f + i]; bool on = v.sel == f + i, fresh = t.shape == SWALLOW, off = t.tone == DIMMED; float lv = t.level < .06f ? .06f : t.level > 1 ? 1 : t.level; int y = 54 + i * 78; uint32_t c = on || fresh ? C1 : off ? C3 : C2; if (on) l.round(8, y, 350, 74, 20, C4);
    l.fit(20, (float)y + 5, 326, 25, t.big, c, F_ROUNDB, LEFT, 30); l.fit(20, (float)y + 33, 326, 19, t.small, c, F_ROUND, LEFT, 24); bar(l, 20, (float)y + 58, 326 * lv, 11, off ? C4 : heat(on || fresh ? 1 : .15f + lv * .6f)); p.h.add(0, y, W, 78, f + i); }
  more(l, 56, 440, f, vis, v.n);
}
void sweep(P& p) { // a hill of heat against the level the known radios explain
  const View& v = p.v; List& l = p.l; head(p, v.title); num(l, v.num, 20, 60, 74, v.ok ? C1 : C3); float x = 200; l.fit(x, 58, 160, 26, v.big, v.ok ? C1 : C2, F_ROUNDB, LEFT, 32); l.para(x, 92, 160, 20, v.body, C2, F_ROUND, 24, 4);
  float k = v.ok ? (v.level < .05f ? .05f : v.level > 1 ? 1 : v.level) * 150 : 6; uint32_t c = v.tone == RED ? PILL : v.tone == BLUE ? 0x8f2815 : C4; const float q[] = {-10, 372, 112, 368, 152, 366 - k, 238, 366 - k, 278, 368, 378, 372, 378, 380, -10, 380}; l.area(q, 8, c); l.line(q, 6, 14, c);
  if (v.ok) { for (int i = 0; i < 16; i++) l.round(6 + i * 23, 324, 12, 5, 2, 0xffb199); l.text(16, 296, 19, "Expected", C1, F_ROUND, LEFT, 24); l.text(352, 296, 19, v.small, C1, F_ROUND, RIGHT, 24); } foot(p);
}
void find(P& p) { // the closer, the bigger and brighter
  const View& v = p.v; List& l = p.l; int r = v.ns ? v.series[v.ns - 1] : -95; float k = v.ok ? (r + 95) / 60.f : 0; k = k < 0 ? 0 : k > 1 ? 1 : k; l.ring(184, 244, 34 + 96 * k, 0, v.ok ? heat(k) : C5); 
  float h = 58, w = num_w(v.num, h); num(l, v.num, 184 - w / 2, 215, h, v.ok && k > .45f ? INK : v.ok ? C1 : C3); l.fit(18, 10, 334, 40, v.big, v.ok ? C1 : C2, F_ROUNDB, LEFT, 48); l.fit(19, 58, 332, 21, v.title, C2, F_ROUND, LEFT, 27); l.fit(184, 352, 340, 20, v.small, C2, F_ROUND, CENTER, 26); foot(p);
}

// ---------------------------------------------------------------- places
void where(P& p) {
  const View& v = p.v; List& l = p.l; head(p, v.title, v.right); l.text(18, 54, 47, v.big, C1, F_ROUNDB, LEFT, 56); l.text(18, 110, 47, v.body, C1, F_ROUNDB, LEFT, 56); static const char* N[] = {"Height", "Within", "Speed"};
  for (int i = 0; i < 3; i++) { l.round(8 + i * 118, 178, 114, 80, 18, C5); l.text(65.f + i * 118, 188, 19, N[i], C2, F_ROUND, CENTER, 24); l.fit(65.f + i * 118, 216, 104, 25, v.extra[i], C1, F_ROUNDB, CENTER, 30); }
  bool on = v.sel == 0; l.round(8, 268, 352, 104, 20, on ? PILL : C5); l.text(26, 286, 27, v.it[0].big, on ? INK : C1, F_ROUNDB, LEFT, 34); l.text(26, 324, 20, v.it[0].small, on ? INK : C2, F_ROUND, LEFT, 26); p.h.add(0, 264, W, 112, 0); foot(p);
}
void names(P& p) { const View& v = p.v; List& l = p.l; head(p, v.title); l.fit(19, 50, 332, 20, v.small, C2, F_ROUND, LEFT, 26); for (int i = 0; i < v.n; i++) { int x = 10 + (i % 2) * 176, y = 88 + (i / 2) * 76; pill(p, i, x, y, 170, 70, 25, v.sel == i); p.h.add(x - 4, y - 3, 176, 76, i); } l.fit(18, 408, 334, 19, v.hint, C2, F_ROUND, LEFT, 26); }
void going(P& p) {
  const View& v = p.v; List& l = p.l; bool have = v.num[0] != '-'; if (have) ptr(l, 184, 158, 208, v.deg, v.aimed ? PILL : v.ok ? C4 : C5); if (have && !v.aimed && v.ok) { const float q[] = {184, 34, 194, 50, 174, 50}; l.poly(q, 3, C2); }
  l.text(18, 12, 24, v.right, C1, F_ROUNDB, LEFT, 30); if (v.hint[0]) l.text(350, 14, 20, v.hint, C2, F_ROUND, RIGHT, 26); num(l, v.num, 20, 302, 66, v.ok ? C1 : C3); float x = 40 + num_w(v.num, 66); squeeze(l, x, 300, 356 - x, 27, 20, v.big, C1, F_ROUNDB, LEFT, 34); squeeze(l, x, 336, 358 - x, 21, 18, v.small, C2, F_ROUND, LEFT, 27);
  l.fit(20, 402, 206, 26, v.title, C1, F_ROUNDB, LEFT, 32); l.round(236, 390, 120, 50, 18, PILL); l.text(296, 401, 23, "Stop", INK, F_ROUNDB, CENTER, 28); p.h.add(0, 0, 140, 60, HIT_BACK); p.h.add(228, 380, 140, 68, 0);
}
void there(P& p) {
  const View& v = p.v; List& l = p.l; sil(l, silhouette(IC_GO, v.big), 118, 18, 126, C3); float z = fit_size(v.big, 332, 2, 48, 34, F_ROUNDB); int n = l.para(18, 160, 332, z, v.big, C1, F_ROUNDB, roundf(z * 1.1f), 2); l.para(19, 168 + n * roundf(z * 1.1f), 332, 22, v.body, C2, F_ROUND, 27, 2);
  for (int i = 0; i < v.n && i < 2; i++) { pill(p, i, 12, 318 + i * 64, 344, 58, 26, v.sel == i); p.h.add(0, 315 + i * 64, W, 64, i); }
}

// ---------------------------------------------------------------- friends
void chat(P& p) { // older messages cool down
  const View& v = p.v; List& l = p.l; int b = v.body_items(), last = v.sel < b ? v.sel : b - 1, y = 378, age = 0;
  for (int i = last; i >= 0 && y > 56; i--, age++) {
    const Item& t = v.it[i]; bool newest = i == b - 1 && !t.on; float w = newest ? 308 : 244; int f = newest ? F_ROUNDB : F_ROUND; float sz = newest ? 31 : 23; if (newest) { int k = wraps(t.small, w, 27, f); while (sz > 27 && wraps(t.small, w, sz, f) > k) sz--; } float lh = roundf(sz * 1.2f); int n = wraps(t.small, w, sz, f); if (n > 3) n = 3;
    float tw = n == 1 ? text_width(f, sz, t.small) : w; int h = (int)(n * lh) + 18, bw = newest ? 344 : (int)fmaxf(tw + 36, 80), x = t.on ? 356 - bw : 12; y -= h + 28; if (y < 52 && i != last) break; if (y < 54) y = 54;
    uint32_t c = newest ? C1 : age < 2 ? C2 : C3; if (newest) l.round(x, y, bw, h, 18, C4); else if (t.on) l.round(x, y, bw, h, 18, C5); l.para((float)x + 18, (float)y + 9, w + 2, sz, t.small, t.on && t.tone == DIMMED ? C3 : c, f, lh, 3); l.text(t.on ? 346.f : 30.f, (float)(y + h) + 1, 18, t.val, age < 2 ? C2 : C3, F_ROUND, t.on ? RIGHT : LEFT, 23);
  }
  l.rect(0, 0, W, 50, 0); head(p, v.title, v.right); foot(p);
}
void reply(P& p) {
  const View& v = p.v; List& l = p.l; l.fit(18, 12, 332, 25, v.title, C1, F_ROUNDB, LEFT, 30); p.h.add(0, 0, W, 50, HIT_BACK); int f = window(v.n, 5, v.sel);
  for (int i = 0; i < 5 && f + i < v.n; i++) { int y = 52 + i * 79; bool on = v.sel == f + i, need = v.it[f + i].tone == RED; l.round(10, y, 346, 73, 20, on ? PILL : need ? C4 : C5); l.fit(30, (float)y + 17, 316, v.it[f + i].big[14] ? 27 : 31, v.it[f + i].big, on ? INK : need ? C1 : C2, F_ROUNDB, LEFT, 39); p.h.add(0, y - 3, W, 79, f + i); }
  more(l, 54, 440, f, 5, v.n);
}
void alert(P& p) {
  const View& v = p.v; List& l = p.l; float k = ease_out((float)v.age / 500); sil(l, silhouette(v.icon, ""), 232, 20 + 20 * (1 - k), 118, k > .6f ? C3 : C4); l.fit(18, 20, 204, 48, v.title, C1, F_ROUNDB, LEFT, 58); l.para(19, 82, 204, 21, v.small, C2, F_ROUND, 27, 2);
  float z = fit_size(v.body, 334, 4, 46, 28, F_ROUNDB); l.para(18, 156, 336, z, v.body, C1, F_ROUNDB, roundf(z * 1.14f), 5); for (int i = 0; i < 2 && i < v.n; i++) { int x = i ? 176 : 12, w = i ? 180 : 156; pill(p, i, x, 386, w, 56, i ? 22 : 27, v.sel == i); p.h.add(i ? 172 : 0, 380, i ? 196 : 172, 68, i); }
}

// ---------------------------------------------------------------- sky and tools
void sky(P& p) {
  const View& v = p.v; List& l = p.l; bool w = v.nh && wet(v.conds[0]), n = night(v), clear = v.nh && v.conds[0] <= 1; sil(l, (uint8_t)(clear ? (n ? (int)SIL_MOON : (int)SIL_SUN) : (int)IC_SKY), 222, 18, 112, C3); if (w) for (int i = 0; i < 6; i++) l.ring(236.f + i * 20, 144.f + (i & 1) * 14, 5, 0, C2);
  num(l, v.num, 20, 20, 82, C1); l.fit(18, 116, 200, 26, v.big, C1, F_ROUNDB, LEFT, 32); l.fit(18, 150, 336, 21, v.small, C2, F_ROUND, LEFT, 27); int lo = 127, hi = -127; for (int i = 0; i < v.nh; i++) { if (v.temps[i] < lo) lo = v.temps[i]; if (v.temps[i] > hi) hi = v.temps[i]; } float s = 170.f / (hi - lo > 6 ? hi - lo : 6);
  for (int i = 0; i < v.nh; i++) { float y = 188.f + i * 34, w2 = 60 + (v.temps[i] - lo) * s; char t[8]; snprintf(t, sizeof t, "%d", v.hours[i]); l.text(20, y, 21, t, C2, F_ROUND, LEFT, 26); bar(l, 62, y + 5, w2, 17, heat(.15f + (v.temps[i] - lo) * .75f / (hi - lo > 1 ? hi - lo : 1))); snprintf(t, sizeof t, "%d\u00b0", v.temps[i]); l.text(74 + w2, y, 21, t, C1, F_ROUND, LEFT, 26); if (wet(v.conds[i])) l.ring(340, y + 13, 6, 0, C2); }
  l.fit(18, 366, 334, 19, v.body, C2, F_ROUND, LEFT, 25); l.text(18, 408, 20, v.extra[0], C1, F_ROUND, LEFT, 26); l.text(350, 408, 20, v.extra[1], C1, F_ROUND, RIGHT, 26); p.h.add(0, 0, W, H, HIT_BACK);
}
void skyoff(P& p) {
  const View& v = p.v; List& l = p.l; head(p, v.title); num(l, v.num, 20, 58, 82, C1); float x = 200; { float z = fit_size(v.big, 160, 2, 25, 19, F_ROUNDB); int k = l.para(x, 54, 160, z, v.big, C1, F_ROUNDB, roundf(z * 1.15f), 3); l.para(x, 60 + k * roundf(z * 1.15f), 160, 19, v.small, C2, F_ROUND, 23, 2); } l.round(8, 178, 352, 108, 20, C5); l.text(26, 192, 36, v.extra[0], C1, F_ROUNDB, LEFT, 44); l.text(27, 242, 21, v.extra[1], C2, F_ROUND, LEFT, 27);
  if (v.level != 0) ptr(l, 310, 232, 64, v.level < 0 ? 180 : 0, C1); else bar(l, 284, 224, 52, 14, C3); l.para(18, 300, 332, 22, v.body, C2, F_ROUND, 28, 2); foot(p);
}
void level(P& p) { // the ground tilts; it lights up when level
  const View& v = p.v; List& l = p.l; if (v.ok) l.rect(0, 0, W, H, PILL); else { float t = tanf(v.level * .01745f) * 184; t = t > 400 ? 400 : t < -400 ? -400 : t; const float q[] = {0, 224 - t, 368, 224 + t, 368, 448, 0, 448}; l.poly(q, 4, C4); }
  uint32_t c = v.ok ? INK : C1; float bx = v.level * 10, by = v.level2 * 10, m = sqrtf(bx * bx + by * by); if (m > 90) { bx *= 90 / m; by *= 90 / m; } l.ring(184, 224, 66, v.ok ? 60 : 0, v.ok ? INK : 0x000000); l.ring(184 + bx, 224 + by, 46, 0, c);
  num(l, v.num, 20, 20, 62, c); l.text(40 + num_w(v.num, 62), 34, 25, v.big, c, F_ROUND, LEFT, 32); num(l, v.extra[1], 20, 366, 62, c); l.text(40 + num_w(v.extra[1], 62), 380, 25, v.small, c, F_ROUND, LEFT, 32); l.round(260, 380, 96, 54, 18, v.ok ? INK : PILL); l.text(308, 393, 23, "Zero", v.ok ? C1 : INK, F_ROUNDB, CENTER, 28); p.h.add(0, 0, W, 330, HIT_BACK); p.h.add(240, 366, 128, 82, 0);
}
void torch(P& p) { const View& v = p.v; List& l = p.l; uint32_t bg = v.ok ? 0xf01800 : 0xfffaf0, c = v.ok ? 0x1c0200 : 0x4a4538; l.rect(0, 0, W, H, bg); l.text(184, 150, 66, v.big, c, F_ROUNDB, CENTER, 76); l.text(184, 228, 22, v.small, c, F_ROUND, CENTER, 28); for (int i = 0; i < 2; i++) { bool on = v.sel == i; int x = i ? 252 : 12, w = i ? 104 : 232; if (on) l.round(x, 386, w, 56, 18, c); l.text((float)x + (float)w / 2, 399, 24, v.it[i].big, on ? bg : c, F_ROUNDB, CENTER, 30); } p.h.add(0, 380, 248, 68, 0); p.h.add(248, 380, 120, 68, 1); }
void qr(P& p) { const View& v = p.v; List& l = p.l; l.round(62, 10, 244, 244, 18, 0xff8a62); uint32_t r[QR_N]; if (qr_make(v.body, r)) l.bits(82, 30, 7, r, QR_N, 0x000000); l.text(18, 262, 28, "Scan to join", C1, F_ROUNDB, LEFT, 34); l.text(18, 298, 22, v.extra[0], C1, F_ROUND, LEFT, 27); l.text(18, 325, 22, v.extra[1], C1, F_ROUND, LEFT, 27); l.text(18, 352, 20, "then open 192.168.4.1", C2, F_ROUND, LEFT, 26); foot(p); p.h.add(0, 0, W, 256, HIT_BACK); }
void joined(P& p) { const View& v = p.v; List& l = p.l; head(p, v.title); l.round(8, 56, 352, 148, 20, C4); l.text(26, 70, 23, v.big, C1, F_ROUND, LEFT, 28); l.text(26, 102, 49, "192.168.4.1", C1, F_ROUNDB, LEFT, 58); l.text(26, 164, 21, "in its browser", C1, F_ROUND, LEFT, 26); l.text(20, 218, 23, v.extra[0], C1, F_ROUND, LEFT, 28); l.text(20, 248, 23, v.extra[1], C2, F_ROUND, LEFT, 28); l.para(20, 292, 330, 21, "Only phones on this Wi-Fi can open it.", C2, F_ROUND, 27, 2); foot(p); }
void download(P& p) { const View& v = p.v; List& l = p.l; sil(l, IC_UPDATE, 122, 22 + 6 * sinf((float)v.age / 260), 124, C3); bar(l, 18, 186, 332, 34, C5); bar(l, 18, 186, 332 * fmaxf(v.level, .1f), 34, PILL); l.fit(18, 236, 334, 40, v.big, C1, F_ROUNDB, LEFT, 48); l.text(19, 292, 22, v.small, C1, F_ROUND, LEFT, 28); l.para(19, 324, 332, 21, v.body, C2, F_ROUND, 27, 2); foot(p); }
void flags3(P& p) { const View& v = p.v; List& l = p.l; head(p, v.title); for (int i = 0; i < 3; i++) { int y = 56 + i * 110; bool on = v.sel == i; l.round(8, y, 352, 104, 20, on ? C4 : C5); sil(l, v.it[i].icon, 28, (float)y + 22, 60, on ? C1 : C3); l.fit(112, (float)y + 20, on ? 190 : 236, 30, v.it[i].big, on ? C1 : C2, F_ROUNDB, LEFT, 36); l.fit(113, (float)y + 58, on ? 190 : 236, 20, v.it[i].small, C2, F_ROUND, LEFT, 26); if (on) { const float a[] = {322, y + 40.f, 322, y + 64.f, 308, y + 52.f}, b[] = {332, y + 40.f, 332, y + 64.f, 346, y + 52.f}; l.poly(a, 3, C1); l.poly(b, 3, C1); } p.h.add(0, y - 3, W, 110, i); } l.text(20, 398, 21, v.hint, C2, F_ROUND, LEFT, 28); }

// ---------------------------------------------------------------- start-up, choosing, SOS
const uint32_t HOT = 0xf0360f; // your own SOS and a friend's: the only time this face is bright
void boot(P& p) { // one solid S that heats up, and cools down again when it switches off
  const View& v = p.v; List& l = p.l; bool bye = v.layout == L_BYE; float t = bye ? 1 - (float)v.age / 900 : ((float)v.age - 80) / 900; t = t < 0 ? 0 : t > 1 ? 1 : t; const float q[] = {252, 62, 148, 62, 116, 92, 116, 122, 148, 150, 220, 150, 252, 180, 252, 210, 220, 240, 116, 240}; l.line(q, 10, 46, bye && t <= 0 ? C5 : heat(t * .82f));
  float z = fit_size(v.big, 336, 1, 46, 30, F_ROUNDB); l.text(184, 296, z, v.big, C1, F_ROUNDB, CENTER, 56); l.para(184, 358, 330, 21, v.small, C2, F_ROUND, 27, 2, CENTER);
}
void pick(P& p) {
  const View& v = p.v; List& l = p.l; l.text(18, 8, 31, v.big, C1, F_ROUNDB, LEFT, 38); l.para(18, 48, 334, 19, v.body, C2, F_ROUND, 24, 2);
  for (int i = 0; i < v.n; i++) { int y = 106 + i * 85; bool on = v.sel == i; if (on) l.round(8, y, 352, 80, 20, C4); sil(l, v.it[i].icon, 24, (float)y + 15, 50, on ? C1 : C3); l.fit(94, (float)y + 10, 252, 28, v.it[i].big, on ? C1 : C2, F_ROUNDB, LEFT, 34); squeeze(l, 94, (float)y + 45, 256, 20, 17, v.it[i].small, on ? C1 : C2, F_ROUND, LEFT, 25); p.h.add(0, y - 2, W, 85, i); }
}
void faces(P& p) { const View& v = p.v; List& l = p.l; preview(p, C5, C2, 9); l.text(184, 302, 31, NAME[v.pick], C1, F_ROUNDB, CENTER, 38); { const char* t = v.body[0] ? v.body : ABOUT[v.pick]; l.text(184, 341, fminf(20, 20 * 338 / text_width(F_ROUND, 20, t)), t, C2, F_ROUND, CENTER, 26); } foot(p, 0); }
void soshold(P& p) { const View& v = p.v; List& l = p.l; const uint32_t c = 0xffe6dc; l.ring(184, 104, 30 + 330 * v.level * v.level, 0, 0xc42a0c); l.text(184, 36, 112, "SOS", c, F_ROUNDB, CENTER, 130); l.para(184, 206, 320, 36, v.big, c, F_ROUNDB, 43, 3, CENTER); l.text(184, 396, 23, v.small, c, F_ROUND, CENTER, 30); }
void sos(P& p) {
  const View& v = p.v; List& l = p.l; bool r = v.pick; l.rect(0, 0, W, H, HOT); l.text(18, r ? 4.f : 0.f, r ? 72.f : 112.f, "SOS", INK, F_ROUNDB, LEFT, r ? 82.f : 122.f); float y = r ? 92 : 126, z = fit_size(v.big, 330, r ? 2 : 3, r ? 41 : 35, 28, F_ROUNDB), lh = roundf(z * 1.14f); int n = l.para(18, y, 334, z, v.big, INK, F_ROUNDB, lh, 3); y += n * lh + 8;
  float end = r ? 344 : 374, b = fit_size(v.body, 328, (int)((end - y) / 28), 25, 20, F_ROUND); l.para(18, y, 334, b, v.body, INK, F_ROUND, roundf(b * 1.24f), (int)((end - y) / (b * 1.24f))); l.fit(18, 346, 334, 21, v.small, INK, F_ROUNDB, LEFT, 27); l.round(8, 384, 352, 56, 18, INK); l.fit(26, 398, 226, 23, v.hint, C1, F_ROUNDB, LEFT, 28); l.text(342, 400, 20, v.right, C2, F_ROUND, RIGHT, 26);
}
void sosover(P& p) { const View& v = p.v; List& l = p.l; sil(l, SIL_PERSON, 20, 40, 92, C3); l.text(128, 40, 28, "SOS", C2, F_ROUNDB, LEFT, 36); l.text(128, 76, 44, v.big, C1, F_ROUNDB, LEFT, 52); l.para(18, 168, 334, 28, v.body, C1, F_ROUND, 36, 4); foot(p, 0); }
void sosfriend(P& p) {
  const View& v = p.v; List& l = p.l; l.rect(0, 0, W, H, HOT); float z = fit_size(v.big, 334, 2, 42, 30, F_ROUNDB); l.para(18, 6, 338, z, v.big, INK, F_ROUNDB, 48, 2); if (v.aimed) ptr(l, 78, 186, 124, v.deg, INK); float x = v.aimed ? 160 : 18, w = 352 - x;
  squeeze(l, x, 118, w, 48, 28, v.num, INK, F_ROUNDB, LEFT, 58); l.para(x + 1, 178, w, 21, v.small, INK, F_ROUND, 26, 2); l.fit(x + 1, 234, w, 20, v.hint, INK, F_ROUND, LEFT, 26); if (v.body[0]) { l.round(8, 372, 352, 68, 20, INK); l.text(28, 386, 29, v.body, C1, F_ROUNDB, LEFT, 38); }
  for (int i = 0; i < v.n && i < 2; i++) { int y = v.n == 1 || i ? 372 : 294; bool on = v.sel == i; l.round(8, y, 352, 70, 20, on ? INK : 0xff7650); squeeze(l, 28, (float)y + 16, 316, 28, 20, v.it[i].big, on ? C1 : INK, F_ROUNDB, LEFT, 38); p.h.add(0, y - 3, W, 76, i); }
}

void banner(P& p) {
  const View& v = p.v; List& l = p.l; p.h.n = 0; l.shade(0, 118, W, H - 118, 100); l.shift(0, -124 * (1 - ease_out(v.ban.slide))); l.rect(0, 0, W, 118, 0); bool hot = v.ban.tone == AMBER; l.round(6, 6, 356, 106, 22, hot ? PILL : C4); uint32_t c = hot ? INK : C1; sil(l, silhouette(v.ban.icon, ""), 24, 28, 60, c);
  l.fit(104, 16, 246, 29, v.ban.big, c, F_ROUNDB, LEFT, 36); l.para(104, 54, 246, 20, v.ban.small, c, F_ROUND, 25, 2); l.shift(0, 0); p.h.add(0, 124, W, H - 124, HIT_LEAVE); p.h.add(0, 0, W, 118, HIT_BANNER);
}
} // namespace

void draw_ember(P& p) {
  switch (p.v.layout) {
    case L_HOME: home(p); break; case L_DIM: dim(p); return; case L_SAY: say(p); break; case L_STACK: stack(p); break; case L_TILES: tiles(p); break; case L_QUICK: quick(p); break; case L_AIR: air(p); break; case L_ONE: one(p); break; case L_CHAN: chan(p); break; case L_BARS: bars(p); break;
    case L_SWEEP: sweep(p); break; case L_FIND: find(p); break; case L_ROWS: rows(p); break; case L_CARD: card(p); break; case L_WHERE: where(p); break; case L_NAMES: names(p); break; case L_GO: going(p); break; case L_THERE: there(p); break; case L_CHAT: chat(p); break; case L_REPLY: reply(p); break; case L_ALERT: alert(p); break;
    case L_SKY: sky(p); break; case L_SKYOFF: skyoff(p); break; case L_LEVEL: level(p); break; case L_TORCH: torch(p); break; case L_QR: qr(p); break; case L_JOINED: joined(p); break; case L_DOWNLOAD: download(p); break; case L_FLAGS: flags3(p); break;
    case L_BOOT: case L_BYE: boot(p); break; case L_PICK: pick(p); break; case L_FACES: faces(p); break; case L_SOSHOLD: soshold(p); break; case L_SOS: sos(p); break; case L_SOSOVER: sosover(p); break; case L_SOSFRIEND: sosfriend(p); break; default: break;
  }
  if (p.v.ban.on) banner(p);
}
}}
