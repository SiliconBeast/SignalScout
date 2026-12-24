// Sentence: it just tells you. Bright words are the facts, quiet words hold them together,
// and the word in the block is what the A button does. Every bright item can be tapped.
#include "face.h"
#include "qr.h"
#include <math.h>
#include <stdlib.h>
namespace ss { namespace os {
using namespace gfx; using namespace face;
namespace {
struct Hue { uint32_t bg, ink, dim; };
const Hue LILAC = {0x08070c, 0xcfc6e8, 0x81789f}, BLUE_ = {0x05090d, 0xbcd3e6, 0x6b8397}, CORAL = {0x0d0706, 0xe8b3a2, 0xa76a59}, LIME = {0x080a04, 0xcfdba0, 0x7b8656}, PINK = {0x0c0709, 0xe3b9c8, 0x9d7080}, GOLD = {0x0b0904, 0xe0cb96, 0x92814f}, MINT = {0x050a08, 0xb3d9c6, 0x628a78}, NIGHT = {0x000000, 0xa097bb, 0x6a6288}, DARK = {0x0b0a10, 0xcfc6e8, 0x81789f};
const uint32_t PL = 0x17171b;
const Hue& hue(const View& v) { if (v.tone == RED && v.layout != L_SWEEP) return CORAL; switch (v.icon) { case IC_AIR: case IC_BT: return MINT; case IC_SWEEP: return CORAL; case IC_GO: return LIME; case IC_MESH: return PINK; case IC_SKY: return BLUE_; case IC_ASK: case IC_LEVEL: case IC_POWER: return GOLD; case IC_SETUP: return DARK; default: return LILAC; } }

// A sentence is a string with marks: 1 quiet, 2 bright, 3+n item n, 5+shape+angle a small picture, 6 small bright. 0x1F is a space that never breaks.
struct Say {
  char b[1500]; int n = 0; Say() { b[0] = 0; }
  void ch(char c) { if (n < (int)sizeof b - 1) { b[n++] = c; b[n] = 0; } }
  void text(const char* s, bool hold = false) { hold = hold && strlen(s) < 14; for (; *s; s++) if ((unsigned char)*s >= 0x20) ch(hold && *s == ' ' ? 0x1F : *s); else ch(' '); }
  Say& q(const char* s) { ch(1); text(s); return *this; }                                   // quiet
  Say& l(const char* s) { ch(2); text(s, true); return *this; }                             // bright
  Say& i(int k, const char* s) { ch(3); ch((char)(k + 0x20)); text(s, true); return *this; }   // an item
  Say& s(const char* t) { ch(6); text(t, true); return *this; }
  Say& quote(const char* t, bool bright = true) { ch(bright ? 2 : 1); text("\u201c"); text(t); text("\u201d"); return *this; }
  Say& g(uint8_t sil, float deg = 0) { int d = (int)lroundf(deg / 3) % 120; if (d < 0) d += 120; ch(5); ch((char)(sil + 0x20)); ch((char)(uint8_t)(d + 0x20)); return *this; }
};
const char* low(const char* s, char (&b)[200]) { // starts in lower case, unless it is a name
  snprintf(b, sizeof b, "%s", s); static const char* keep[] = {"Wi-Fi", "Bluetooth", "GPS", "SOS", "SignalOS", "I ", "I'"}; for (auto k : keep) if (!strncmp(s, k, strlen(k))) return b; if (b[0] >= 'A' && b[0] <= 'Z') b[0] = (char)(b[0] + 32); return b;
}
const char* dbm(const char* s, char (&b)[200]) { snprintf(b, sizeof b, "%s", s); b[strcspn(b, " ")] = 0; return b; } // "-61 dBm, new here" -> "-61"
#define LOW(s) low(s, tmp)
bool ends(const char* s) { size_t n = strlen(s); return n && (s[n - 1] == '.' || s[n - 1] == '?' || s[n - 1] == '!'); }

struct Run { uint8_t mark, item, sil; float deg, x, w; char t[120]; };
struct Flow { float size, lh, w; bool over; int seen; float y; }; // seen: highest item placed
void flush(P* p, const Hue& h, Run* r, int n, float X, float Y, const Flow& f) {
if (!p) return;
  List& l = p->l; float up = (f.lh - f.size * 1.05f) / 2;
  for (int k = 0; k < n; k++) {
    Run& q = r[k]; bool lit = q.mark == 3 && q.item == p->v.sel; uint32_t c = q.mark == 1 ? h.dim : lit ? h.bg : h.ink; float x = X + q.x, w = q.w;
    if (q.mark == 5) { float s = f.size * (q.sil == IC_SKY ? .62f : .74f), m = s / 100, a = q.deg * .01745329f, cx = x + s / 2, cy = Y + f.lh / 2 + f.size * .02f, u = -50 * m, v = -52 * m; l.path(SOLIDS[q.sil], cx + u * cosf(a) - v * sinf(a), cy + u * sinf(a) + v * cosf(a), m, h.ink, q.deg); continue; }
    bool glued = k + 1 < n && r[k + 1].x - (q.x + q.w) < 2 && r[k + 1].mark != 3; if (lit) l.rect((int)(x - f.size * .12f), (int)(Y + up), (int)(w + f.size * (glued ? .19f : .26f)), (int)(f.size * 1.08f), h.ink);
    if (lit && glued) r[k + 1].x += f.size * .07f;
    if (q.mark == 6) l.text(x, Y + f.lh * .06f, fmaxf(17, f.size * .5f), q.t, c, F_SAY); else l.text(x, Y, f.size, q.t, c, F_SAY, LEFT, f.lh);
    if (q.mark == 3) { int hx = (int)x - 6, hw = (int)w + 12; if (hw < 48) { hx -= (48 - hw) / 2; hw = 48; } int hh = (int)fmaxf(f.lh, 46); p->h.add(hx < 0 ? 0 : hx, (int)(Y + (f.lh - hh) / 2), hw, hh, q.item); }
  }
}
// lays the words out; draws them when p is given. Returns the height used.
float flow(P* p, const Hue& h, const Say& s, float X, float Y, Flow& f) {
  static Run r[26]; int n = 0; float x = 0, y = 0, sp = text_width(F_SAY, f.size, " "); f.over = false; f.seen = -1; uint8_t mark = 1, item = 0; const char* c = s.b; bool gap = false;
  while (*c) {
    // one word: pieces of different marks without a space between them
    struct { uint8_t mark, item, sil; float deg; char t[100]; } w[8]; int m = 0; float ww = 0; bool done = false; size_t k = 0; auto open = [&] { if (m < 8) { w[m].mark = mark; w[m].item = item; w[m].t[0] = 0; m++; k = 0; } };
    while (*c && !done) {
      unsigned char u = (unsigned char)*c;
      if (u == 1 || u == 2 || u == 6) { mark = u; c++; k = 99; } else if (u == 3) { mark = 3; item = (uint8_t)(c[1] - 0x20); c += 2; k = 99; }
      else if (u == 5) { if (m < 8) { w[m].mark = 5; w[m].sil = (uint8_t)(c[1] - 0x20); w[m].deg = (float)((uint8_t)c[2] - 0x20) * 3; w[m].t[0] = 0; m++; } c += 3; k = 99; }
      else if (u == ' ') { c++; if (m) done = true; else gap = true; }
      else { if (!m || k == 99 || w[m - 1].mark == 5) open(); if (k < sizeof w[0].t - 1) { w[m - 1].t[k++] = u == 0x1F ? ' ' : (char)u; w[m - 1].t[k] = 0; } c++; }
    }
    if (!m) break;
    auto width = [&](uint8_t mk, const char* t) { return mk == 5 ? f.size * .92f : text_width(F_SAY, mk == 6 ? fmaxf(17, f.size * .5f) : f.size, t) + (mk == 6 ? 2 : 0); };
    for (int i = 0; i < m; i++) ww += width(w[i].mark, w[i].t);
    if (x > 0 && x + (gap ? sp : 0) + ww > f.w) { flush(p, h, r, n, X, Y + y, f); n = 0; x = 0; y += f.lh; gap = false; }
    if (ww > f.w) f.over = true;
    for (int i = 0; i < m; i++) {
      Run* last = n ? &r[n - 1] : nullptr; bool same = last && last->mark == w[i].mark && last->item == w[i].item && w[i].mark != 5 && w[i].mark != 6 && strlen(last->t) + strlen(w[i].t) + 2 < sizeof last->t; if (w[i].mark != 3 && last && last->mark != 3 && last->mark == w[i].mark && w[i].mark != 5 && w[i].mark != 6) same = strlen(last->t) + strlen(w[i].t) + 2 < sizeof last->t;
      if (same) { if (!i && gap) strcat(last->t, " "); strcat(last->t, w[i].t); last->w = width(last->mark, last->t); x = last->x + last->w; }
      else if (n < 26) { if (!i && gap && x > 0) x += sp; Run& q = r[n++]; q.mark = w[i].mark; q.item = w[i].item; q.sil = w[i].sil; q.deg = w[i].deg; snprintf(q.t, sizeof q.t, "%s", w[i].t); q.x = x; q.w = width(q.mark, q.t); x += q.w; }
      if (w[i].mark == 3 && w[i].item > f.seen) f.seen = w[i].item;
      if (ww > f.w && p) { char* t = r[n - 1].t; size_t z = strlen(t); while (z > 2 && r[n - 1].x + text_width(F_SAY, f.size, t) > f.w - f.size * .5f) { while (z > 1 && ((unsigned char)t[z - 1] & 0xC0) == 0x80) z--; t[--z] = 0; } strcat(t, "\u2026"); r[n - 1].w = text_width(F_SAY, f.size, t); }
    }
    gap = true;
  }
  flush(p, h, r, n, X, Y + y, f); return y + f.lh;
}
// the largest type that fits the space, then draws it. Returns the bottom.
float tell(P& p, const Hue& h, const Say& s, float y, float room, float most, float least, float x = 20, float w = 332) {
  static uint32_t key = 0; static float size = 0; uint32_t k = 2166136261u; for (const char* c = s.b; *c; c++) k = (k ^ (uint8_t)*c) * 16777619u; k ^= (uint32_t)(room * 64 + most) * 2654435761u;
  Flow f; f.w = w; if (k != key || size <= 0) { for (f.size = most; f.size > least; f.size -= f.size > 34 ? 2 : 1) { f.lh = roundf(f.size * 1.17f); float a = flow(nullptr, h, s, x, y, f); if (a <= room && !f.over) break; } if (f.size < least) f.size = least; key = k; size = f.size; }
  f.size = size; f.lh = roundf(size * 1.17f); float up = 14 * (1 - ease_out((float)p.v.age / 350)); p.l.shift(0, up); float a = flow(&p, h, s, x, y, f); p.l.shift(0, 0); return y + a;
}
bool fits(const Hue& h, const Say& s, float room, float size) { Flow f; f.w = 332; f.size = size; f.lh = roundf(size * 1.17f); return flow(nullptr, h, s, 0, 0, f) <= room; }

void paper(P& p, const Hue& h) { p.l.rect(0, 0, W, H, h.bg); }
void word(P& p, const Hue& h, int i, float x, float size, Align al, int hx, int hw) { bool lit = p.v.sel == i; float w = text_width(F_SAY, size, p.v.it[i].big), a = al == RIGHT ? x - w : x; if (lit) p.l.rect((int)a - 8, 398, (int)w + 16, 38, h.ink); p.l.text(a, 399, size, p.v.it[i].big, lit ? h.bg : h.ink, F_SAY, LEFT, 36); p.h.add(hx, 380, hw, 68, i); }
void foot(P& p, const Hue& h, int b = -1) {
if (b < 0) b = p.v.body_items();
  int n = p.v.n - b; if (n < 1) return; if (n > 2) n = 2; p.l.rect(0, 386, W, 62, PL); float z = 27; if (n > 1) while (z > 19 && text_width(F_SAY, z, p.v.it[b].big) + text_width(F_SAY, z, p.v.it[b + 1].big) > 300) z--;
  float w = text_width(F_SAY, z, p.v.it[b].big); int cut = n > 1 ? (int)fminf(268, fmaxf(100, 20 + w + (328 - w - text_width(F_SAY, z, p.v.it[b + 1].big)) / 2)) : W; word(p, h, b, 20, z, LEFT, 0, cut); if (n > 1) word(p, h, b + 1, 348, z, RIGHT, cut, W - cut);
}
void aside(P& p, const Hue& h, const char* a, const char* b = "", float y = 402) { if (a[0]) p.l.fit(20, y, b[0] ? 220 : 332, 20, a, h.dim, F_SAY, LEFT, 26); if (b[0]) p.l.text(348, y, 20, b, h.ink, F_SAY, RIGHT, 26); }

// ---------------------------------------------------------------- the three flags, as words
void flag(Say& s, const View& v, int i) {
  const Item& t = v.it[i]; char a[64], tmp[200]; snprintf(a, sizeof a, "%s", t.small); char* comma = strstr(a, ", "); bool look = !strcmp(t.small, "Looking");
  switch (t.icon) {
    case IC_MESH:
      if (t.tone == AMBER) { int k = 0; char* m = strstr(a, " new: "); if (m) k = atoi(a); s.i(i, t.big); if (k > 1) { char b[24]; snprintf(b, sizeof b, "%d messages", k); s.q(" sent ").l(b).q(", the last says "); m += 6; } else { s.q(" says "); m = a; } s.quote(m).q(". "); return; }
      if (!strcmp(t.big, "Mesh is off")) { s.q("The ").i(i, "mesh is off").q(". "); return; } if (!strcmp(t.big, "Nobody yet")) { s.i(i, "Nobody").q(" is near yet. "); return; }
      if (!strncmp(a, "Heard ", 6)) { s.q("I heard ").i(i, t.big).q(" ").q(a + 6).q(". "); return; } if (!strncmp(a, "Place known", 11)) { s.q("I know where ").i(i, t.big).q(" was. "); return; }
      if (!strncmp(a, "No position, ", 13)) { s.q("I heard ").i(i, t.big).q(" ").q(a + 13).q(", without a position. "); return; }
      if (comma) { *comma = 0; bool now = !strcmp(comma + 2, "now"); s.i(i, t.big).q(now ? " is " : " was ").l(a).q(now ? "" : " ").q(now ? "" : comma + 2).q(". "); return; } break;
    case IC_SKY: if (strchr(t.big, '\xB0') || strstr(t.big, "\u00b0")) { s.q("It's ").g(IC_SKY).i(i, t.big).q(", ").q(LOW(t.small)).q(". "); return; } s.q("The ").i(i, "sky").q(" is waiting for its sensor. "); return;
    case IC_GO:
      if (t.act == A_SAVE) { s.i(i, "Save a place").q(" so you can get back to it. "); return; } if (!strcmp(a, "You are here")) { s.q("You're at ").i(i, t.big).q(". "); return; } if (!strcmp(a, "Waiting for GPS")) { s.i(i, t.big).q(" is waiting for GPS. "); return; }
      if (!strncmp(a, "To ", 3) && comma) { *comma = 0; s.l(a + 3).q(" is "); if (t.has_deg) s.g(IC_GO, t.deg); s.i(i, t.big).q(" ").q(comma + 2).q(". "); return; }
      if (!strncmp(a, "Walking to ", 11)) { s.i(i, t.big).q(" left to ").l(a + 11).q(". "); return; } if (!strncmp(a, "GPS lost. To ", 13)) { s.q("GPS is lost, ").i(i, t.big).q(" before ").l(a + 13).q(". "); return; } break;
    case IC_AIR: if (look) { s.q("Looking for ").i(i, "Wi-Fi").q(". "); return; } if (!strcmp(a, "No networks here")) { s.q("There is no ").i(i, "Wi-Fi").q(" here. "); return; } { char* dot = strstr(a, ". "); if (dot) { *dot = 0; s.i(i, t.big).q(" ").q(a).q(", with ").q(dot + 2).q(". "); return; } } break;
    case IC_BT: if (look) { s.q("Looking for ").i(i, "Bluetooth").q(". "); return; } if (strstr(t.big, " near")) { char b[34]; snprintf(b, sizeof b, "%d Bluetooth", atoi(t.big)); s.i(i, b).q(atoi(t.big) == 1 ? " device near, nothing new. " : " devices near, nothing new. "); return; } if (strstr(t.big, " new")) { s.q("New on Bluetooth: ").i(i, comma ? (*comma = 0, a) : a).q(". "); return; } break;
    case IC_SWEEP: if (t.big[0] == '-') { s.q("Sweep heard ").i(i, t.big).q(", ").q(LOW(t.small)).q(". "); return; } s.i(i, "Sweep").q(!strcmp(a, "Needs the sled") ? " needs the sled. " : " can look for hidden signals. "); return;
    case IC_POWER: s.q("Only ").i(i, t.big).q(". ").q(t.small).q(". "); return;
    case IC_UPDATE: if (strstr(t.big, "%")) { s.q("The update is ").i(i, t.big).q(" here. "); return; } s.q("The ").i(i, "update is ready").q(". "); return;
    case IC_SOS: s.i(i, t.big).q(" ").l(comma ? (*comma = 0, LOW(a)) : LOW(a)); if (comma) s.q(", ").q(comma + 2).q(" away"); s.q(". "); return;
    case IC_TORCH: s.q("The ").i(i, "torch").q(" is one press away. "); return; case IC_ASK: s.i(i, "Ask").q(" me something. "); return;
    case IC_SHARE: s.q(v.it[i].big[3] == ' ' ? "The " : "").i(i, v.it[i].big[3] == ' ' ? "log is off" : "Logging").q(!strcmp(a, "No card") ? ", but there is no card. " : v.it[i].big[3] == ' ' ? ". " : ", ").q(v.it[i].big[3] == ' ' || !strcmp(a, "No card") ? "" : a).q(v.it[i].big[3] == ' ' || !strcmp(a, "No card") ? "" : ". "); return;
    case IC_SETUP: s.i(i, t.big).q(" ").q(LOW(t.small)).q(". "); return;
    default: break;
  }
  s.i(i, t.big).q(", ").q(LOW(t.small)).q(". ");
}
void home(P& p) {
  const View& v = p.v; const Hue& h = LILAC; paper(p, h); Say s; if (v.num[0] == '-') s.q("I don't know the time yet. "); else s.q("It's ").l(v.num).q(". "); for (int i = 0; i < v.n && i < 3; i++) flag(s, v, i); p.h.add(0, 0, W, 380, HIT_TOOLS); tell(p, h, s, 14, 366, 50, 27);
  float x = 20 + text_width(F_SAY, 20, v.small) + 16; p.l.text(20, 404, 20, v.small, h.dim, F_SAY, LEFT, 26); for (int i = 0; i < 2; i++) if (v.extra[i][0]) { p.l.text(x, 404, 20, v.extra[i], CORAL.ink, F_SAY, LEFT, 26); x += text_width(F_SAY, 20, v.extra[i]) + 14; } p.l.text(348, 404, 20, v.right, h.ink, F_SAY, RIGHT, 26); p.h.add(230, 384, 138, 64, HIT_QUICK);
}
void dim(P& p) {
  const View& v = p.v; const Hue& h = NIGHT; Say s; static const int DX[] = {0, 3, 3, 0}, DY[] = {0, 0, 4, 4}; float ox = DX[v.pick & 3], oy = DY[v.pick & 3];
  if (v.tone == 1) s.l("Locked").q(". Slide the switch on the side to unlock. SOS still works."); else if (v.tone == 2) { s.l(v.num).q(". "); if (!strcmp(v.big, "Full")) s.l("Full").q(". You can unplug me."); else s.l(v.big).q(", ").l(v.right).q(" so far."); }
  else { s.l(v.num[0] == '-' ? "No time yet" : v.num); for (int i = 0; i < 3 && i < v.n; i++) { s.q(i == 2 || i == v.n - 1 ? " and " : ", "); if (v.it[i].icon == IC_SKY) s.g(IC_SKY); if (v.it[i].icon == IC_GO && v.it[i].has_deg) s.g(IC_GO, v.it[i].deg); bool need = v.it[i].tone == AMBER || v.it[i].tone == RED; if (need) s.l(v.it[i].val); else { char tmp[200]; s.q(LOW(v.it[i].val)); } } s.q("."); }
  tell(p, h, s, 30 + oy, 330, 58, 32, 20 + ox, 326); p.l.text(20 + ox, 400, 20, v.small, h.dim, F_SAY, LEFT, 26); p.l.text(345, 400, 20, v.right, h.dim, F_SAY, RIGHT, 26);
}

// ---------------------------------------------------------------- shared layouts
void say(P& p) {
  const View& v = p.v; const Hue& h = hue(v); paper(p, h); Say s; if (v.icon < IC_COUNT) s.g(silhouette(v.icon, v.title)); s.ch(2); s.text(v.big); if (v.blink) { int k = (int)(v.age / 350) % 3; s.text(k == 0 ? "." : k == 1 ? ".." : "..."); } else if (!ends(v.big)) s.q("."); s.q(" ").q(v.body); if (v.body[0] && !ends(v.body)) s.q("."); tell(p, h, s, 16, 360, 48, 25); foot(p, h, 0);
}
const char* asked(const char* q, char (&b)[200]) { // "Where is Truck?" becomes "where Truck is"
  char n[40]; if (sscanf(q, "Where is %39[^?]?", n) == 1) { snprintf(b, sizeof b, "where %s is", n); return b; }
  static const char* const A[][2] = {{"Where am I?", "where I am"}, {"When does snow stop?", "when snow stops"}, {"When does rain stop?", "when rain stops"}, {"Will it stay dry?", "if it stays dry"}, {"Any odd signals here?", "if a signal is odd"}, {"Anything new near me?", "what is new here"}, {"Who is near me?", "who is near me"}, {"Which Wi-Fi channel?", "which channel is free"}}; for (auto& a : A) if (!strcmp(q, a[0])) return a[1];
  return low(q, b);
}
// Lists that can be long: starts where the lit item is still on the screen.
template <class F> void listed(P& p, const Hue& h, int b, float room, float most, float least, F add) {
  int sel = p.v.sel < b ? p.v.sel : b - 1, first = 0; if (sel < 0) sel = 0;
  for (first = 0; first <= sel; first++) { Say s; if (first) s.q("\u2026 "); for (int i = first; i <= sel; i++) add(s, i); if (fits(h, s, room, least + 3)) break; }
  int last = sel; for (int k = sel + 1; k < b; k++) { Say s; if (first) s.q("\u2026 "); for (int i = first; i <= k; i++) add(s, i); if (k < b - 1) s.q("And more"); if (!fits(h, s, room, least + 3)) break; last = k; }
  Say s; if (first) s.q("\u2026 "); for (int i = first; i <= last; i++) add(s, i); if (last < b - 1) { char t[24]; snprintf(t, sizeof t, "And %d more.", b - 1 - last); s.q(t); } tell(p, h, s, 14, room, most, least);
}
void places(P& p, const Hue& h, int b) {
  const View& v = p.v; List& l = p.l; int first = window(b, 3, v.sel < b ? v.sel : b - 1);
  for (int i = 0; i < 3 && first + i < b; i++) { const Item& t = v.it[first + i]; int y = 8 + i * 124; bool on = v.sel == first + i; uint32_t c = on ? h.bg : h.ink, d = on ? h.bg : h.dim; if (on) l.rect(8, y, 352, 116, h.ink); float r = t.deg * .01745329f, m = .84f, u = -50 * m, w = -52 * m; l.path(SOLIDS[IC_GO], 64 + u * cosf(r) - w * sinf(r), y + 58 + u * sinf(r) + w * cosf(r), m, c, t.deg); squeeze(l, 124, (float)y + 10, 228, 48, 30, t.big, c, F_SAY, LEFT, 54); squeeze(l, 125, (float)y + 64, 228, 27, 19, t.small, d, F_SAY, LEFT, 34); p.h.add(0, y - 4, W, 124, first + i); }
  if (b > 3) { l.rect(364, 8, 4, 364, PL); l.rect(364, 8 + 364 * first / b, 4, 364 * 3 / b, h.dim); } foot(p, h);
}
void stack(P& p) {
  const View& v = p.v; const Hue& h = hue(v); paper(p, h); int b = v.body_items(); float room = v.n > b ? 360 : 420; char tmp[200];
  if (b && v.it[0].has_deg) { places(p, h, b); return; }
  if (v.icon == IC_ASK) { Say s; s.q("Ask me "); for (int i = 0; i < b; i++) { s.i(i, asked(v.it[i].big, tmp)); s.q(i < b - 2 ? ", " : i == b - 2 ? " or " : "."); } tell(p, h, s, 14, 414, 48, 30); return; }
  if (v.page == P_PEOPLE) { listed(p, h, b, room, 46, 25, [&](Say& s, int i) { flag(s, v, i); }); foot(p, h); return; }
  if (v.icon == IC_GO) { listed(p, h, b, room, 46, 25, [&](Say& s, int i) { if (i == 0) s.q("Waiting for GPS. You saved "); s.i(i, v.it[i].big).q(i == b - 1 ? "." : i == b - 2 ? " and " : ", "); }); foot(p, h); return; }
  listed(p, h, b, room, 44, 25, [&](Say& s, int i) { const Item& t = v.it[i]; char a[64], q[200]; snprintf(a, sizeof a, "%s", t.small); char* c = strrchr(a, ','); bool at = c && strlen(c) == 7 && c[4] == ':'; if (at) *c = 0; if (i == 0 && v.icon == IC_AIR) s.q(v.body_items() > 1 ? "I know these networks. " : "I know this network. "); else if (i == 0) s.q("You missed ").q(t.shape == SWALLOW ? "a message. " : "this. "); s.i(i, t.big); if (t.shape == SWALLOW) s.q(" said ").quote(a, i == v.sel); else s.q(": ").q(low(a, q)); if (at) s.q(" at ").q(c + 2); s.q(". "); }); foot(p, h);
}
void tiles(P& p) {
  const Hue& h = LILAC; paper(p, h); Say s; s.q("Show me ").i(0, "Wi-Fi").q(", ").i(1, "Bluetooth").q(", ").i(2, "odd signals").q(", ").i(3, "my places").q(", ").i(4, "messages").q(" or ").i(5, "the sky").q(". Let me ").i(6, "ask").q(". Be a ").i(7, "level").q(" or a ").i(8, "torch").q(". ").i(9, "Share").q(", ").i(10, "update").q(" or ").i(11, "set up").q("."); tell(p, h, s, 14, 420, 44, 30);
}
void quick(P& p) {
  const View& v = p.v; const Hue& h = DARK; paper(p, h); auto on = [&](int i) { return v.it[i].on; }; char b[34]; snprintf(b, sizeof b, "%s bright", v.it[8].big); char* k = strstr(b, " bright bright"); if (k) k[7] = 0; Say s;
  s.q("Wi-Fi is ").i(0, on(0) ? "on" : "off").q(", the hotspot ").i(1, on(1) ? "on" : "off").q(", the torch ").i(2, on(2) ? "on" : "off").q(" and the log ").i(3, on(3) ? "on" : "off").q(". I ").i(4, on(4) ? "buzz" : "don't buzz").q(". The siren is ").i(5, on(5) ? "on" : "off").q(", GPS runs ").i(6, on(6) ? "now and then" : "all the time").q(" and the mesh is ").i(7, on(7) ? "on" : "off").q(". The screen is ").i(8, b).q(". ");
  s.i(9, "Save this place").q(", see ").i(10, v.it[10].big).q(", ").i(11, "set up").q(" or ").i(12, "turn off").q("."); tell(p, h, s, 12, 382, 36, 26); aside(p, h, v.sel == 8 ? "Left and right change it" : "Tap a word to change it", v.small, 408);
}
// settings, as statements about itself
void rows(P& p) {
  static const struct { const char *label, *before, *after; bool lower; } S[] = {{"Face", "I look like ", ".", false}, {"Your three flags", "Home shows ", ".", false}, {"Screen and sound", "The screen is at ", ".", false}, {"Radio and GPS", "My radio is on ", ".", true}, {"Units and time", "I count in ", ".", true}, {"Card", "The card is ", ".", true}, {"About", "I'm ", ".", false},
    {"Brightness", "The screen is at ", "", false}, {"Dims after", "and dims after ", ".", false}, {"Time when dimmed", "Showing the time when dimmed is ", ".", true}, {"Buzz", "Buzzing is ", ".", true}, {"SOS siren", "The SOS siren is ", ".", true}, {"Wi-Fi", "Wi-Fi is ", ".", true}, {"Joined", "I joined ", ",", false}, {"Strength", "at ", ".", false}, {"Known networks", "I know ", ".", false}, {"Look for updates", "I look for updates ", ".", true},
    {"Mesh", "The mesh is ", ".", true}, {"Channel", "I talk on channel ", "", false}, {"Reach", "and reach ", ".", true}, {"GPS", "GPS runs ", ".", true}, {"Radio use", "So far: ", ".", false}, {"Units", "I count in ", ".", true}, {"Time zone", "The time zone is ", "", false}, {"Time from", "and the time comes from ", ".", false}, {"Logging", "Logging is ", ".", true}, {"Sweeps", "I kept ", "", false}, {"Route", "of sweeps, ", "", false}, {"Messages", "of your route and ", ".", false}, {"Get the files", "", ".", false},
    {"SignalOS", "I'm SignalOS ", ".", false}, {"This device", "My code is ", "", false}, {"Friends see", "and friends see ", ".", false}, {"Parts", "My parts are ", ".", true}, {"Turn off", "", ".", false}, {"Switch by itself", "Switching by itself is ", ".", true}, {"Most of the day", "Most of the day I'm ", ",", false}, {"On known Wi-Fi", "on known Wi-Fi ", ",", false}, {"Walking, no Wi-Fi", "out walking ", "", false}, {"After dark", "and after dark ", ".", false}};
  const View& v = p.v; const Hue& h = hue(v); paper(p, h); Say s;
  for (int i = 0; i < v.n; i++) { const Item& t = v.it[i]; const char *pre = "", *post = "."; bool lo = false; for (auto& q : S) if (!strcmp(q.label, t.big)) { pre = q.before; post = q.after; lo = q.lower; } char w[80], tmp[200]; snprintf(w, sizeof w, "%s", t.small[0] ? t.small : t.val[0] ? t.val : t.big);
if (!strcmp(t.big, "Your three flags")) snprintf(w, sizeof w, "your three flags");
    if (!strcmp(t.big, "About")) snprintf(w, sizeof w, "SignalOS %s", t.val);
    if (!strcmp(t.big, "Turn off")) snprintf(w, sizeof w, "Turn me off");
    if (!strcmp(t.big, "Known networks")) snprintf(w, sizeof w, "%s network%s", t.val, atoi(t.val) == 1 ? "" : "s");
    if (!strcmp(t.big, "Messages")) snprintf(w, sizeof w, "%s message%s", t.val, atoi(t.val) == 1 ? "" : "s");
if (!strcmp(t.big, "GPS")) snprintf(w, sizeof w, "%s", !strcmp(t.val, "Always") ? "all the time" : "now and then");
    if (!strcmp(t.big, "Joined") && !strcmp(t.val, "Looking")) { pre = "I am "; post = "."; lo = true; snprintf(w, sizeof w, "looking for one"); }
    if (!strcmp(t.big, "Time from") && !strcmp(t.val, "Not yet")) { pre = "and I have "; snprintf(w, sizeof w, "no time yet"); }
    if (!strcmp(t.big, "Wi-Fi") && !strcmp(t.val, "Not joined")) snprintf(w, sizeof w, "not joined");
    if (!strcmp(t.big, "Wi-Fi") && v.page == P_SETUP && strcmp(t.val, "Off") && strcmp(t.val, "Not joined")) { pre = "I'm on "; lo = false; }
if (!strcmp(t.big, "Card") && !strcmp(t.val, "No card")) snprintf(w, sizeof w, "missing");
    s.q(pre).i(i, lo && t.small[0] == 0 ? low(w, tmp) : w).q(post).q(" "); }
  float b = tell(p, h, s, 14, v.body[0] ? 330 : 420, 42, 26); if (v.body[0]) { bool ch = v.sel < v.n && v.it[v.sel].act == A_STEP; const char* t = ch && v.page != P_SCREEN ? "Left and right change the lit word." : v.page == P_SCREEN && ch ? "Left and right change the lit word." : v.body; int n = wraps(t, 332, 20, F_SAY); if (n > 3) n = 3; float y = 440.f - n * 26; if (y > b + 4) p.l.para(20, y, 332, 20, t, h.dim, F_SAY, 26, n); }
}
void card(P& p) {
  const View& v = p.v; const Hue& h = v.tone == RED ? CORAL : hue(v); paper(p, h); Say s; char tmp[200], a[74]; snprintf(a, sizeof a, "%s", v.small); char* comma = strstr(a, ", ");
  if (v.pick) { s.g(v.icon).l(v.title).q(". You can "); } else if (v.page == P_PERSON) { if (v.tone == RED) s.l(v.title).q(" needs help. "); if (v.aimed && comma) { *comma = 0; bool now = !strcmp(comma + 2, "now"); s.l(v.tone == RED ? "They" : v.title).q(v.tone == RED ? (now ? " are " : " were ") : now ? " is " : " was ").g(IC_GO, v.deg).l(v.big).q(" ").q(low(a, tmp)).q(now ? "" : ", ").q(now ? "" : comma + 2).q(". "); } else s.q("I don't know where ").l(v.title).q(" is. ").q(v.small).q(". "); s.q("You can "); }
  else { if (v.aimed && comma) { *comma = 0; s.l(v.title).q(" is ").g(IC_GO, v.deg).l(v.big).q(" ").q(low(a, tmp)).q(", at ").l(comma + 2).q(". "); } else s.l(v.title).q(" is at ").l(v.big).q(", ").q(v.small).q(". "); s.q("You can "); }
  for (int i = 0; i < v.n; i++) { const char* t = v.it[i].big; if (!strcmp(t, "Take me there")) t = "go there"; else if (!strcmp(t, "Open")) t = "open it"; else if (!strncmp(t, "Take me to ", 11)) t = "go there"; else if (!strcmp(t, "Change the name")) t = "rename it"; else if (!strcmp(t, "Delete")) t = "delete it"; else if (!strcmp(t, "Show places on Home")) t = "show it on Home"; else if (!strcmp(t, "Units")) t = "change units"; else if (!strcmp(t, "Red light")) t = "make it red"; else if (!strcmp(t, "Card")) t = "check the card"; else if (!strcmp(t, "Your three flags")) t = "pick three flags"; else if (!strcmp(t, "Screen and sound")) t = "set the screen"; else if (!strcmp(t, "Channels")) t = "see channels"; else if (!strcmp(t, "Wi-Fi settings")) t = "set Wi-Fi"; else if (!strcmp(t, "Radio settings")) t = "set the radio"; else if (!strcmp(t, "Who is near")) t = "see who is near"; else t = low(t, tmp); s.i(i, t); s.q(i < v.n - 2 ? ", " : i == v.n - 2 ? " or " : "."); }
  tell(p, h, s, 14, v.hint[0] ? 374 : 420, 46, 28); if (v.hint[0]) aside(p, h, v.hint, "", 408);
}

// ---------------------------------------------------------------- radio
void air(P& p) {
  const View& v = p.v; const Hue& h = MINT; paper(p, h); int b = v.body_items();
  listed(p, h, b, 362, 42, 26, [&](Say& s, int i) { const Item& t = v.it[i]; char tmp[200]; s.i(i, t.big).s(t.val); if (t.tone == DIMMED) s.q(" has gone quiet. "); else s.q(" is ").q(low(strength(atoi(t.val)), tmp)).q(i == v.sel ? " on " : ". "); if (i == v.sel && t.tone != DIMMED) s.l(low(t.small, tmp)).q(". "); }); foot(p, h);
}
void spark(List& l, const int8_t* s, int n, int cap, float y, float h, uint32_t c) { if (n < 2) return; float q[2 * 40], st = 332.f / (cap - 1); if (n > 40) n = 40; for (int i = 0; i < n; i++) { float v = (s[i] + 95) / 65.f; q[2 * i] = 352 - (n - 1 - i) * st; q[2 * i + 1] = y - h * (v < 0 ? 0 : v > 1 ? 1 : v); } l.line(q, n, 5, c); l.ring(q[2 * n - 2], q[2 * n - 1], 7, 0, c); }
void one(P& p) {
  const View& v = p.v; const Hue& h = MINT; paper(p, h); Say s; char tmp[200]; bool ble = v.page == P_BLE; s.l(v.title).q(ble && !strcmp(v.big, "New here") ? " is " : " is ").l(low(v.big, tmp)).q(" at ").l(v.num).q(". ");
  if (!ble) { s.q(!strcmp(v.small, "Jumps around") ? "It jumps around" : !strcmp(v.small, "Just found") ? "I just found it" : "It is steady").q(" on channel ").l(v.extra[1]).q(". Security: ").l(low(v.extra[3], tmp)).q("."); }
  else { s.q("Here ").q(low(v.small, tmp)).q(". "); if (!strcmp(v.extra[3], "Never")) s.q("You have ").l("never met it").q(". "); else if (!strcmp(v.extra[3], "Yes")) s.q("You have ").l("met it before").q(". "); else s.q("It changes its address, so I ").l("can't tell").q(" if you met. "); s.q("Address ").l(v.extra[1]).q("."); }
  tell(p, h, s, 14, 286, 44, 24); spark(p.l, v.series, v.ns, 15, 372, 58, h.dim); foot(p, h);
}
void chan(P& p) {
  const View& v = p.v; const Hue& h = MINT; List& l = p.l; paper(p, h); Say s; char tmp[200]; if (v.pick) { char t[4]; snprintf(t, sizeof t, "%d", v.pick); s.q("Use channel ").l(t).q(". ").q(v.small).q("."); } else s.l(v.big).q(". ").q(v.small).q("."); (void)tmp; tell(p, h, s, 14, 214, 50, 32);
  for (int i = 0; i < 13; i++) { int k = 6 + v.bars[i] * 150 / 100, x = 20 + (int)(i * 25.6f); bool b = i + 1 == v.pick; l.rect(x, 404 - k, 20, k, b ? h.ink : 0x3a5548); char t[4]; snprintf(t, sizeof t, "%d", i + 1); l.text((float)x + 10, 410, 18, t, b ? h.ink : h.dim, F_SAY, CENTER, 24); } p.h.add(0, 0, W, H, HIT_BACK);
}
void bars(P& p) {
  const View& v = p.v; const Hue& h = MINT; paper(p, h);
  listed(p, h, v.n, 420, 44, 28, [&](Say& s, int i) { const Item& t = v.it[i]; char tmp[200]; if (t.shape == SWALLOW) { s.q("Something new: ").i(i, t.big).s(dbm(t.small, tmp)).q(". "); return; } s.i(i, t.big).q(t.tone == DIMMED ? " has gone quiet. " : t.level > .75f ? " is right here. " : t.level > .5f ? " is close. " : " is further off. "); });
}
void gauge(List& l, const Hue& h, float y, float k, float mark, uint32_t c) { k = k < .03f ? .03f : k > 1 ? 1 : k; l.rect(20, (int)y, 328, 18, PL); l.rect(20, (int)y, (int)(328 * k), 18, c); if (mark >= 0) l.rect(20 + (int)(328 * mark), (int)y - 7, 4, 32, h.ink); }
void sweep(P& p) {
  const View& v = p.v; const Hue& h = CORAL; paper(p, h); Say s; if (!v.ok) { s.l(v.big).q(". ").q(v.body).q("."); tell(p, h, s, 14, 300, 50, 28); foot(p, h); return; }
  if (v.tone == RED) s.q("This is ").l("not Wi-Fi").q(". I hear ").l(v.num).q(", which is ").q(v.body).q("."); else if (v.tone == BLUE) s.q("Nothing odd. I hear ").l(v.num).q(", and it ").l("fits the Wi-Fi").q(" and Bluetooth here."); else s.l("Quiet").q(". I hear ").l(v.num).q(", nothing but background."); float y = tell(p, h, s, 14, 280, 48, 30); (void)y;
  gauge(p.l, h, 338, v.level, 40 / 150.f, v.tone == RED ? h.ink : 0x6d463b); p.l.text(20 + 328 * 40 / 150.f - 6, 304, 19, "Expected", h.dim, F_SAY, LEFT, 24); p.l.text(348, 304, 19, v.small, h.dim, F_SAY, RIGHT, 24); foot(p, h);
}
void find(P& p) {
  const View& v = p.v; const Hue& h = CORAL; paper(p, h); Say s; char tmp[200]; s.l(v.big).q(". "); if (v.ok) s.l(v.title).q(" is at ").l(v.num).q(". "); else s.q("I can't hear ").l(v.title).q(". "); s.q(v.small); (void)tmp; tell(p, h, s, 14, 268, 50, 30); spark(p.l, v.series, v.ns, 32, 366, 74, v.ok ? h.ink : h.dim); foot(p, h);
}

// ---------------------------------------------------------------- places
void where(P& p) {
  const View& v = p.v; const Hue& h = LIME; paper(p, h); Say s; bool still = atoi(v.extra[2]) < 1; s.q("You're at ").l(v.big).q(", ").l(v.body).q(", within ").l(v.extra[1]).q(". It's ").l(v.extra[0]).q(" up, and you're "); if (still) s.l("standing still"); else s.q("moving at ").l(v.extra[2]); s.q(". ").i(0, "Send this").q(strstr(v.it[0].small, "off") ? " to friends, once the mesh is on." : " to your friends."); tell(p, h, s, 14, 360, 46, 27); foot(p, h);
}
void names(P& p) { const View& v = p.v; const Hue& h = LIME; paper(p, h); Say s; s.q(strstr(v.title, "Saved") ? "Saved. Call it " : "Call it "); for (int i = 0; i < v.n; i++) s.i(i, v.it[i].big).q(i < v.n - 2 ? ", " : i == v.n - 2 ? " or " : "."); tell(p, h, s, 14, 330, 50, 30); p.l.para(20, 366, 332, 19, v.small, h.dim, F_SAY, 24, 1); p.l.para(20, 394, 332, 19, v.hint, h.dim, F_SAY, 24, 2); }
void going(P& p) {
  const View& v = p.v; const Hue& h = LIME; List& l = p.l; paper(p, h); bool have = v.num[0] != '-'; if (have) { float r = v.deg * .01745329f, m = 1.86f, a = -50 * m, b = -52 * m; l.path(SOLIDS[IC_GO], 184 + a * cosf(r) - b * sinf(r), 118 + a * sinf(r) + b * cosf(r), m, v.aimed ? h.ink : 0x4a5134, v.deg); }
  Say s; char d[40], tmp[200]; snprintf(d, sizeof d, "%s %s", v.num, v.extra[0]); if (!have) s.q("I need GPS to take you to ").l(v.title).q(". ").q(v.hint).q("."); else if (!v.ok) s.l("GPS is lost").q(". ").l(v.title).q(" was ").l(d).q(" away. ").q(v.hint).q("."); else if (!v.aimed) s.l(d).q(" to ").l(v.title).q(". ").l("Start walking").q(", then the arrow aims. North is up for now."); else s.l(d).q(" to ").l(v.title).q(", ").q(low(v.small, tmp)).q("."); tell(p, h, s, 226, 150, 42, 25);
  l.rect(0, 386, W, 62, PL); l.rect(260, 398, 96, 38, h.ink); l.text(308, 399, 27, "Stop", h.bg, F_SAY, CENTER, 36); l.text(20, 402, 23, v.right, h.dim, F_SAY, LEFT, 30); p.h.add(240, 380, 128, 68, 0); p.h.add(0, 0, W, 210, HIT_BACK);
}
void there(P& p) { const View& v = p.v; const Hue& h = LIME; paper(p, h); Say s; char tmp[200]; char n[56]; snprintf(n, sizeof n, "%s", !strncmp(v.big, "You're at ", 10) ? v.big + 10 : v.big); s.g(silhouette(IC_GO, n)).q("You're at ").l(n).q(". ").q(v.body); (void)tmp; tell(p, h, s, 16, 356, 56, 32); foot(p, h, 0); }

// ---------------------------------------------------------------- friends
void chat(P& p) { // the conversation, told; the newest is the bright one
  const View& v = p.v; const Hue& h = PINK; paper(p, h); int b = v.body_items(), last = v.sel < b ? v.sel : b - 1; Say best;
  for (int first = last; first >= 0 && last - first < 6; first--) {
    Say s; if (first) s.q("\u2026 "); char prev[24] = ""; for (int i = first; i <= last; i++) { const Item& t = v.it[i]; bool bright = i == last; char who[24]; snprintf(who, sizeof who, "%s", t.val); char* c = strstr(who, ", "); if (c && !t.on) *c = 0; if (t.on) snprintf(who, sizeof who, "You"); bool same = !strcmp(who, prev); snprintf(prev, sizeof prev, "%s", who);
      s.q(i > first ? (same ? "Then " : "") : "").q(same ? (t.on ? "you" : who) : who).q(" said "); s.quote(t.small, bright); if (t.on && strstr(t.val, "no answer")) s.q(", but nobody answered"); else if (t.on && strstr(t.val, "sending")) s.q(", still sending"); if (bright && !t.on && c) s.q(" at ").q(c + 2); s.q(". "); }
if (first < last && !fits(h, s, 360, 29)) break;
    best = s;
  }
  tell(p, h, best, 14, 360, 46, 27); foot(p, h);
}
void reply(P& p) {
  const View& v = p.v; const Hue& h = PINK; paper(p, h); List& l = p.l; l.fit(20, 6, 332, 34, v.title, h.dim, F_SAY, LEFT, 42); p.h.add(0, 0, W, 48, HIT_BACK); int f = window(v.n, 5, v.sel);
  for (int i = 0; i < 5 && f + i < v.n; i++) { int y = 52 + i * 79; bool on = v.sel == f + i; const char* t = v.it[f + i].big; float z = fminf(43, 43 * 316 / fmaxf(316, text_width(F_SAY, 43, t))); if (on) l.rect(10, y + 6, (int)text_width(F_SAY, z, t) + 22, 62, h.ink); l.text(20, (float)y + 6, z, t, on ? h.bg : v.it[f + i].tone == RED ? CORAL.ink : h.dim, F_SAY, LEFT, 60); p.h.add(0, y, W, 79, f + i); }
  if (v.n > 5) { l.rect(364, 54, 4, 388, PL); l.rect(364, 54 + 388 * f / v.n, 4, 388 * 5 / v.n, h.dim); }
}
void alert(P& p) { const View& v = p.v; const Hue& h = PINK; paper(p, h); Say s; char a[74], tmp[200]; snprintf(a, sizeof a, "%s", v.small); char* c = strstr(a, ", "); s.quote(v.body).q(" says ").l(v.title); if (c) { *c = 0; s.q(", ").l(c + 2); } s.q(strcmp(a, "now") ? ", " : "").q(strcmp(a, "now") ? low(a, tmp) : "").q("."); tell(p, h, s, 16, 356, 54, 28); foot(p, h, 0); }

// ---------------------------------------------------------------- sky and tools
void sky(P& p) {
  const View& v = p.v; const Hue& h = BLUE_; List& l = p.l; paper(p, h); Say s; char tmp[200]; bool clear = v.nh && v.conds[0] <= 1; s.q("It's ").g((uint8_t)(clear ? (night(v) ? (int)SIL_MOON : (int)SIL_SUN) : (int)IC_SKY)).l(v.num).q(" and ").q(low(v.big, tmp)).q(". ").l(v.small).q(". ").q(v.body).q("."); tell(p, h, s, 14, 280, 46, 27);
  for (int i = 0; i < v.nh; i++) { float x = 20.f + i * 69; char t[8]; snprintf(t, sizeof t, "%d", v.hours[i]); l.text(x, 308, 20, t, h.dim, F_SAY, LEFT, 24); snprintf(t, sizeof t, "%d\u00b0", v.temps[i]); l.text(x, 332, 28, t, h.ink, F_SAY, LEFT, 34); if (wet(v.conds[i])) l.rect((int)x, 370, 40, 5, h.ink); } l.text(20, 406, 20, v.extra[0], h.ink, F_SAY, LEFT, 26); l.text(348, 406, 20, v.extra[1], h.ink, F_SAY, RIGHT, 26); p.h.add(0, 0, W, H, HIT_BACK);
}
void skyoff(P& p) { const View& v = p.v; const Hue& h = BLUE_; paper(p, h); Say s; char tmp[200]; s.q("It's ").l(v.num).q(". ").l(v.big).q(", going by the pressure: ").l(v.extra[0]).q(", ").q(low(v.extra[1], tmp)).q(". ").q(v.body); tell(p, h, s, 14, 360, 46, 26); foot(p, h); }
void level(P& p) {
  const View& v = p.v; Hue h = GOLD; List& l = p.l; if (v.ok) h = {GOLD.ink, GOLD.bg, 0x4d431f}; paper(p, h); if (!v.ok) { float t = tanf(v.level * .01745f) * 184, y = 224 + (v.level2 > 14 ? 14 : v.level2 < -14 ? -14 : v.level2) * 10; t = t > 400 ? 400 : t < -400 ? -400 : t; const float q[] = {0, y - t, 368, y + t, 368, 448, 0, 448}; l.poly(q, 4, 0x2a220d); }
  Say s; char a[14], b[14]; snprintf(a, sizeof a, "%.1f\u00b0", fabs(atof(v.num))); snprintf(b, sizeof b, "%.1f\u00b0", fabs(atof(v.extra[1]))); if (v.ok) s.l("Level").q(". Both ways."); else s.q("Leaning ").l(a).q(" ").q(v.big).q(" and ").l(b).q(" ").q(v.small).q("."); tell(p, h, s, 70, 260, 62, 40); p.h.add(0, 0, W, 370, HIT_BACK); l.rect(10, 398, (int)text_width(F_SAY, 25, "Call this level") + 20, 38, h.ink); l.text(20, 399, 25, "Call this level", h.bg, F_SAY, LEFT, 36); p.h.add(0, 380, 260, 68, 0);
}
void torch(P& p) { const View& v = p.v; Hue h = v.ok ? Hue{0xf01800, 0x1c0200, 0x6d0a00} : Hue{0xfffaf0, 0x35311f, 0x8d8777}; paper(p, h); Say s; char t[30]; snprintf(t, sizeof t, "%s", v.it[0].big[0] == 'W' ? "white" : "red"); s.q("On at ").l(v.big).q(". Make it ").i(0, t).q(" or turn it ").i(1, "off").q("."); tell(p, h, s, 20, 330, 60, 40); p.l.text(20, 402, 21, v.small, h.dim, F_SAY, LEFT, 28); }
void qr(P& p) { const View& v = p.v; const Hue& h = LILAC; List& l = p.l; paper(p, h); l.rect(62, 10, 244, 244, 0xe6e0f6); uint32_t r[QR_N]; if (qr_make(v.body, r)) l.bits(82, 30, 7, r, QR_N, 0x000000); Say s; s.q("Scan that, or join ").l(v.extra[0]).q(" with ").l(v.extra[1]).q(". Then open ").l("192.168.4.1").q("."); tell(p, h, s, 262, 118, 28, 21); foot(p, h); p.h.add(0, 0, W, 256, HIT_BACK); }
void joined(P& p) { const View& v = p.v; const Hue& h = LILAC; paper(p, h); Say s; char a[56]; snprintf(a, sizeof a, "%s", v.big); char* d = strstr(a, " joined"); if (d) *d = 0; s.l(a).q(" joined. Open ").l("192.168.4.1").q(" in its browser. Only phones on ").l(v.extra[0]).q(" can, with ").l(v.extra[1]).q("."); tell(p, h, s, 14, 360, 46, 28); foot(p, h); }
void download(P& p) { const View& v = p.v; const Hue& h = LILAC; paper(p, h); p.l.rect(0, 0, (int)(W * v.level), 386, 0x231e33); Say s; char t[8]; snprintf(t, sizeof t, "%d%%", (int)lroundf(v.level * 100)); if (strstr(v.small, "Checking")) s.q("Checking ").l(v.big).q(". "); else s.l(v.big).q(" is ").l(t).q(" here. "); s.q("You can keep using me, and SOS still works."); tell(p, h, s, 16, 356, 50, 32); foot(p, h); }
void flags3(P& p) { const View& v = p.v; const Hue& h = DARK; paper(p, h); Say s; char tmp[200]; s.q("Home shows "); for (int i = 0; i < 3; i++) s.i(i, low(v.it[i].big, tmp)).q(i == 0 ? ", " : i == 1 ? " and " : ". "); s.q("The lit one shows ").q(low(v.it[v.sel < 3 ? v.sel : 0].small, tmp)).q("."); tell(p, h, s, 16, 370, 52, 34); aside(p, h, v.hint); }

// ---------------------------------------------------------------- start-up, choosing, SOS
const Hue RED_P = {0xb80f1b, 0xffffff, 0xffc9c4};
void boot(P& p) {
  const View& v = p.v; paper(p, LILAC); if (v.layout == L_BYE) { Hue h = LILAC; if (v.age > 500) h = {LILAC.bg, 0x81789f, 0x4a4560}; paper(p, h); Say s; s.l(v.big).q(". ").q(v.small).q("."); tell(p, h, s, 96, 300, 56, 34); return; }
  Say s; s.q("Hello."); if (v.age > 260) s.q(" I'm ").l(v.big); if (v.age > 620) s.q(", ").q(v.small).q("."); Flow f; f.w = 332; f.size = 58; f.lh = 68; flow(&p, LILAC, s, 20, 92, f);
}
void pick(P& p) {
  const View& v = p.v; const Hue& h = LILAC; paper(p, h); Say s; char tmp[200]; s.q(v.big).q(" "); for (int i = 0; i < v.n; i++) s.i(i, i ? low(v.it[i].big, tmp) : v.it[i].big).q(i == v.n - 1 ? "." : i == v.n - 2 ? " or " : ", ");
  tell(p, h, s, 14, 316, 54, 36); p.l.text(20, 344, 21, v.it[v.sel < v.n ? v.sel : 0].small, h.ink, F_SAY, LEFT, 28); p.l.para(20, 378, 332, 19, v.body, h.dim, F_SAY, 25, 2);
}
void faces(P& p) {
  const View& v = p.v; const Hue& h = LILAC; paper(p, h); preview(p, 0x2a2736, h.ink, 6); Say s; s.q("This is ").l(NAME[v.pick]).q("."); Flow f; f.w = 340; f.size = 30; f.lh = 36; flow(&p, h, s, 20, 304, f); p.l.fit(20, 344, 334, 20, v.body[0] ? v.body : ABOUT[v.pick], h.dim, F_SAY, LEFT, 26); foot(p, h, 0);
}
void soshold(P& p) { const View& v = p.v; Hue h = {0x140305, 0xffffff, 0xffc9c4}; paper(p, h); int y = (int)(H * (1 - v.level)); p.l.rect(0, y, W, H - y, RED_P.bg); Say s; s.l("SOS.").q(" ").l(v.big).q(". ").q(v.small).q("."); tell(p, h, s, 14, 400, 66, 40); }
void sos(P& p) {
  const View& v = p.v; const Hue& h = RED_P; paper(p, h); Say s; char a[180]; snprintf(a, sizeof a, "%s", v.body); char* b = strchr(a, '\n'); if (b) *b++ = 0; s.l("SOS.").q(" ").l(v.big).q(". ").q(a).q(ends(a) ? " " : ". "); if (b) s.l(b).q(". "); if (v.small[0]) s.q(v.small).q(".");
  tell(p, h, s, 12, 364, 54, 28); p.l.rect(0, 386, W, 62, 0x12090b); p.l.fit(20, 400, 240, 24, v.hint, 0xffffff, F_SAY, LEFT, 34); p.l.text(348, 402, 20, v.right, h.dim, F_SAY, RIGHT, 32);
}
void sosover(P& p) { const View& v = p.v; const Hue& h = LILAC; char tmp[200]; paper(p, h); Say s; s.q("SOS has ").l(low(v.big, tmp)).q(". ").q(v.body); tell(p, h, s, 14, 356, 56, 34); foot(p, h, 0); }
void sosfriend(P& p) {
  const View& v = p.v; const Hue& h = RED_P; List& l = p.l; paper(p, h); int top = v.n > 1 ? 292 : 368; Say s; s.l(v.big).q(". "); if (v.aimed) s.q("Go ").g(IC_GO, v.deg).l(v.num).q(" ").q(v.small).q("."); else if (v.num[0] == 'N') s.l(v.num).q(". ").q(v.small).q("."); else s.q("They are at ").l(v.num).q(", ").l(v.small).q("."); if (v.hint[0]) s.q(" ").q(v.hint).q(".");
  tell(p, h, s, 10, (float)top - 18, 54, 28); l.rect(0, top, W, H - top, 0x12090b); if (v.body[0]) l.text(20, 390, 30, v.body, h.ink, F_SAY, LEFT, 40);
  for (int i = 0; i < v.n && i < 2; i++) { int y = top + 6 + i * 74; bool on = v.sel == i; const char* t = v.it[i].big; float z = fminf(33, 33 * 322 / fmaxf(322, text_width(F_SAY, 33, t))); if (on) l.rect(10, y + 8, (int)text_width(F_SAY, z, t) + 22, 54, 0xffffff); l.text(20, (float)y + 10, z, t, on ? h.bg : 0xffffff, F_SAY, LEFT, 48); p.h.add(0, y, W, 72, i); }
}

void banner(P& p) {
  const View& v = p.v; List& l = p.l; p.h.n = 0; Hue c = v.ban.icon == IC_MESH ? PINK : v.ban.icon == IC_GO ? LIME : v.ban.icon == IC_SWEEP ? CORAL : v.ban.icon == IC_POWER ? GOLD : v.ban.icon == IC_BT ? MINT : LILAC, h = {c.ink, c.bg, 0x4a4452}; l.shade(0, 118, W, H - 118, 100); l.shift(0, 0); int y = (int)(-124 * (1 - ease_out(v.ban.slide))); l.rect(0, y, W, 118, h.bg);
  Say s; bool msg = v.ban.icon == IC_MESH && v.ban.tone == AMBER; if (msg && !strstr(v.ban.big, " asks") && !strstr(v.ban.big, " is OK")) { s.l(v.ban.big).q(" says "); s.quote(v.ban.small); } else s.l(v.ban.big).q(ends(v.ban.big) ? " " : ". ").q(v.ban.small);
  Flow f; f.w = 336; for (f.size = 38; f.size > 21; f.size--) { f.lh = roundf(f.size * 1.17f); if (flow(nullptr, h, s, 0, 0, f) <= 106 && !f.over) break; } f.lh = roundf(f.size * 1.17f); flow(&p, h, s, 16, (float)y + 6, f); p.h.n = 0; p.h.add(0, 124, W, H - 124, HIT_LEAVE); p.h.add(0, 0, W, 118, HIT_BANNER);
}
} // namespace

void draw_sentence(P& p) {
  switch (p.v.layout) {
    case L_HOME: home(p); break; case L_DIM: dim(p); return; case L_SAY: say(p); break; case L_STACK: stack(p); break; case L_TILES: tiles(p); break; case L_QUICK: quick(p); break; case L_AIR: air(p); break; case L_ONE: one(p); break; case L_CHAN: chan(p); break; case L_BARS: bars(p); break;
    case L_SWEEP: sweep(p); break; case L_FIND: find(p); break; case L_ROWS: rows(p); break; case L_CARD: card(p); break; case L_WHERE: where(p); break; case L_NAMES: names(p); break; case L_GO: going(p); break; case L_THERE: there(p); break; case L_CHAT: chat(p); break; case L_REPLY: reply(p); break; case L_ALERT: alert(p); break;
    case L_SKY: sky(p); break; case L_SKYOFF: skyoff(p); break; case L_LEVEL: level(p); break; case L_TORCH: torch(p); break; case L_QR: qr(p); break; case L_JOINED: joined(p); break; case L_DOWNLOAD: download(p); break; case L_FLAGS: flags3(p); break;
    case L_BOOT: case L_BYE: boot(p); break; case L_PICK: pick(p); break; case L_FACES: faces(p); break; case L_SOSHOLD: soshold(p); break; case L_SOS: sos(p); break; case L_SOSOVER: sosover(p); break; case L_SOSFRIEND: sosfriend(p); break; default: break;
  }
  if (p.v.ban.on) banner(p);
}
}}
