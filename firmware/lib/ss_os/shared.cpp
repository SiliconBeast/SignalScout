// What the faces share: words that fit, silhouettes, and the small Home shown while choosing a face.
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
// the face you are looking at, on your own Home, and the two arrows beside it
void preview(P& p, uint32_t frame, uint32_t arrows, float width) {
  static const uint32_t BG[] = {0x000000, 0x08070c, 0x000000, 0x000000}; List& l = p.l; int f = p.v.pick; l.rect(63, 8, 242, 294, frame); l.rect(65, 10, 238, 290, BG[f]);
  if (p.home) { static Hits none; none.n = 0; P q{l, none, *p.home, p.m, nullptr}; l.place(65, 10, 238.0f / W); draw_face((uint8_t)f, q); l.place(0, 0, 1); }
  for (int s = 0; s < 2; s++) { float x = s ? 337.f : 31.f, d = s ? 9.f : -9.f; const float q[] = {x - d, 134, x + d, 155, x - d, 176}; l.line(q, 3, width, arrows); p.h.add(s ? 304 : 0, 10, 64, 290, s ? HIT_NEXT : HIT_PREV); }
}
}
void draw_face(uint8_t which, face::P& p) {
  if (p.v.layout == L_FACES) which = p.v.pick; // choosing a face: the whole screen wears the one you are looking at
  if (p.v.layout == L_BLANK) return;
  switch (which) { case FACE_SENTENCE: draw_sentence(p); break; case FACE_TRACES: draw_traces(p); break; case FACE_EMBER: draw_ember(p); break; default: draw_hoist(p); break; }
}
}}
