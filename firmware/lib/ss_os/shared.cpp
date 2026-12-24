// The screens that look the same in every face: start-up, first question, choosing a face, SOS.
#include "face.h"
#include "weather.h"
#include <math.h>
namespace ss { namespace os { namespace face {
using namespace gfx;
const char* const NAME[FACE_COUNT] = {"Hoist", "Sentence", "Traces", "Ember"};
const char* const ABOUT[FACE_COUNT] = {"Bold flags. Reads from far away", "Just tells you. Easiest to learn", "Live signals, one thing at a time", "Red and dim, for after dark"};
int window(int n, int vis, int sel) { int f = sel - vis / 2; if (f > n - vis) f = n - vis; return f < 0 ? 0 : f; }
float back_out(float t) { if (t >= 1) return 1; if (t <= 0) return 0; float u = t - 1; return 1 + 2.2f * u * u * u + 1.2f * u * u; }
float ease_out(float t) { return t >= 1 ? 1 : t <= 0 ? 0 : 1 - (1 - t) * (1 - t) * (1 - t); }
int wraps(const char* s, float w, float size, int font) { return lines_needed(s, w, size, font); }
float fit_size(const char* s, float w, int lines, float most, float least, int font) { float z = most; while (z > least && (wraps(s, w, z, font) > lines || text_width(font, z, s) > w * lines)) z -= 1; return z; }
void squeeze(List& l, float x, float y, float w, float z, float least, const char* s, uint32_t c, int font, Align al, float lh) { if (lh <= 0) lh = roundf(z * 1.2f); float t = text_width(font, 1, s); if (t * z > w) z = fmaxf(least, floorf(w / t)); l.fit(x, y, w, z, s, c, font, al, lh); }
uint8_t silhouette(uint8_t icon, const char* n) {
  if (icon == IC_SHARE && (strstr(n, "ard") || strstr(n, "start"))) return SIL_CARD;
  if (icon != IC_GO) return icon < IC_COUNT ? icon : (uint8_t)SIL_PERSON;
  static const struct { const char* n; uint8_t s; } S[] = {{"Truck", SIL_TRUCK}, {"Camp", SIL_TENT}, {"Home", SIL_HOUSE}, {"Water", SIL_DROP}};
  for (auto& q : S) if (strstr(n, q.n)) return q.s;
  return IC_GO;
}
bool wet(uint8_t c) { return c == wx::SNOW || c == wx::RAIN || c == wx::STORM; }
bool night(const View& v) { return v.nh && (v.hours[0] >= 20 || v.hours[0] < 7); }
namespace {
const uint32_t F1 = 0x17191c, VAL = 0xb9babb, K = 0x0a0a0b, SOSR = 0xc8101d;
void arrow(List& l, float x, float y, float deg, float s, uint32_t c) { l.path(ARROW, x, y, s, c, deg); }
// ---------------------------------------------------------------- the same in every face
void mark(List& l, float x, float y, float s, uint32_t age) { static const struct { int a, b, c, d; uint32_t col; } M[] = {{0, 0, 100, 24, 0xc9982b}, {0, 30, 26, 18, 0x6b7076}, {0, 54, 100, 24, 0xcfc6e8}, {74, 84, 26, 18, 0x5fb3c8}, {0, 108, 100, 24, 0xe04a28}}; for (int i = 0; i < 5; i++) { float k = ((float)age - i * 120) / 300; if (k <= 0) continue; if (k > 1) k = 1; k = 1 - (1 - k) * (1 - k); l.rect((int)(x + M[i].a * s), (int)(y + M[i].b * s - 40 * (1 - k)), (int)(M[i].c * s), (int)(M[i].d * s), M[i].col); } }
void boot(P& p) { mark(p.l, 119, 84, 1.3f, p.v.age); p.l.text(184, 296, 50, "SignalOS", 0xffffff, 1, CENTER, 58); p.l.text(184, 358, 20, "for Signal Scout", 0xc9c9ce, 0, CENTER); }
void pick(P& p) { static const uint32_t C[] = {0xc9982b, 0xcfc6e8, 0x5fb3c8, 0xe04a28}; p.l.text(20, 12, 30, p.v.big, 0xffffff, 1, LEFT, 36); p.l.para(20, 50, 330, 19, p.v.body, 0xc9c9ce, 0, 24, 2); for (int i = 0; i < p.v.n; i++) { int y = 112 + i * 84; bool on = p.v.sel == i; p.l.rect(0, y, W, 80, on ? 0xc9982b : F1); p.l.rect(0, y, 8, 80, on ? K : C[i & 3]); p.l.text(26, (float)y + 13, 27, p.v.it[i].big, on ? K : 0xffffff, 1, LEFT, 32); p.l.text(26, (float)y + 46, 19, p.v.it[i].small, on ? K : VAL, 0, LEFT, 24); p.h.add(0, y, W, 84, i); } }
void soshold(P& p) { int h = (int)(H * p.v.level); p.l.rect(0, H - h, W, h, SOSR); p.l.text(20, 18, 124, "SOS", 0xffffff, 1, LEFT, 116); p.l.para(20, 204, 320, 34, p.v.big, 0xffffff, 1, 41, 3); p.l.text(20, 398, 22, p.v.small, 0xffffff); }
void sos(P& p) {
  const View& v = p.v; List& l = p.l; l.rect(0, 0, W, H, SOSR); if (v.pick) { l.text(20, 18, 80, "SOS", 0xffffff, 1, LEFT, 76); int n = l.para(20, 112, 330, 41, v.big, 0xffffff, 1, 48, 2); l.para(20, 122 + n * 48.f, 330, n > 1 ? 23 : 26, v.body, 0xffffff, 1, n > 1 ? 29 : 33, 4); l.text(20, 348, 20, v.small, 0xffffff, 0); }
  else { l.text(20, 18, 124, "SOS", 0xffffff, 1, LEFT, 116); int n = l.para(20, 156, 330, 33, v.big, 0xffffff, 1, 39, 3); l.para(20, 166 + n * 39.f, 330, 22, v.body, 0xffffff, 0, 28, 5); }
  l.rect(0, 380, W, 68, 0); l.text(20, 396, 23, v.hint, 0xffffff, 1, LEFT, 36); l.text(350, 398, 19, v.right, 0xc9c9ce, 0, RIGHT, 32);
}
void pair(P& p, uint32_t main_ink) { for (int i = 0; i < p.v.n && i < 2; i++) { int y = p.v.n == 1 ? 372 : i ? 372 : 292; bool on = p.v.sel == i; p.l.rect(0, y, W, 76, on ? 0xffffff : p.v.layout == L_SOSFRIEND ? 0x000000 : 0x2b2e32); p.l.fit(20, (float)y + 19, 330, 28, p.v.it[i].big, on ? main_ink : 0xffffff, 1, LEFT, 38); p.h.add(0, y, W, 80, i); } }
void sosover(P& p) { List& l = p.l; l.text(20, 18, 80, "SOS", 0xffffff, 1, LEFT, 76); l.text(20, 112, 41, p.v.big, 0xffffff, 1, LEFT, 50); l.para(20, 170, 326, 25, p.v.body, 0xffffff, 0, 32, 3); pair(p, 0x000000); }
void sosfriend(P& p) { const View& v = p.v; List& l = p.l; l.rect(0, 0, W, H, SOSR); l.para(20, 14, 330, 46, v.big, 0xffffff, 1, 50, 2); if (v.aimed) arrow(l, 76, 206, v.deg, 1.05f, 0xffffff); float x = v.aimed ? 148 : 20; l.fit(x, 156, 356 - x, 44, v.num, 0xffffff, 1, LEFT, 54); l.fit(x + 1, 212, 354 - x, 21, v.small, 0xffffff, 0, LEFT, 26); l.fit(x + 1, 240, 354 - x, 19, v.hint, 0xffffff, 0, LEFT, 24); if (v.body[0]) { l.rect(0, 372, W, 76, 0); l.text(20, 391, 28, v.body, 0xffffff, 1, LEFT, 38); } pair(p, SOSR); }

void faces(P& p) { // the face as it would look right now, on your own Home
  const View& v = p.v; List& l = p.l; int f = v.pick; static const uint32_t BG[] = {0x000000, 0x08070c, 0x000000, 0x000000}, FG[] = {0xc9982b, 0xcfc6e8, 0x5fb3c8, 0xe04a28}, BAR[] = {0x17191c, 0x17171b, 0x121416, 0x240703};
  l.rect(63, 8, 242, 294, 0x2b2e32); l.rect(65, 10, 238, 290, BG[f]);
  if (p.home) { static Hits none; none.n = 0; P q{l, none, *p.home, p.m, nullptr}; l.place(65, 10, 238.0f / W); draw_face((uint8_t)f, q); l.place(0, 0, 1); }
  for (int s = 0; s < 2; s++) { float x = s ? 337.f : 31.f, d = s ? 9.f : -9.f; const float q[] = {x - d, 134, x + d, 155, x - d, 176}; l.line(q, 3, 7, 0xffffff); p.h.add(s ? 304 : 0, 10, 64, 290, s ? HIT_NEXT : HIT_PREV); }
  l.text(184, 304, 28, NAME[f], 0xffffff, 1, CENTER, 34); l.text(184, 338, 18, v.body[0] ? v.body : ABOUT[f], 0xc9c9ce, 0, CENTER, 24);
  for (int i = 0; i < v.n && i < 2; i++) { int w = i ? 158 : 208, x = i ? 210 : 0; bool on = v.sel == i; if (v.n == 1) w = W; l.rect(x, 384, w, 64, on ? BAR[f] : F1); if (on) l.rect(x, 380, w, 5, FG[f]); l.fit((float)x + (float)w / 2, 401, (float)w - 16, 22, v.it[i].big, on ? FG[f] : 0xffffff, 1, CENTER, 30); p.h.add(x, 378, w, 70, i); }
}
} // namespace
bool shared(P& p) {
  switch (p.v.layout) {
    case L_BOOT: boot(p); return true; case L_PICK: pick(p); return true; case L_FACES: faces(p); return true;
    case L_SOSHOLD: soshold(p); return true; case L_SOS: sos(p); return true; case L_SOSOVER: sosover(p); return true; case L_SOSFRIEND: sosfriend(p); return true; case L_BLANK: return true; default: return false;
  }
}
}
void draw_face(uint8_t which, face::P& p) {
  if (face::shared(p)) return;
  switch (which) { case FACE_SENTENCE: draw_sentence(p); break; case FACE_TRACES: draw_traces(p); break; case FACE_EMBER: draw_ember(p); break; default: draw_hoist(p); break; }
}
}}
