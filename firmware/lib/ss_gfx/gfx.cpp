#include "gfx.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
namespace ss { namespace gfx {

// ---------------------------------------------------------------- drawing into one band
struct Band { uint16_t* px; int x, y, w, h; };

static inline uint16_t mix(uint16_t bg, uint16_t fg, int a) { // a 0..32
  uint32_t b = (bg | ((uint32_t)bg << 16)) & 0x07E0F81Fu, f = (fg | ((uint32_t)fg << 16)) & 0x07E0F81Fu;
  uint32_t r = (b + (((f - b) * (uint32_t)a) >> 5)) & 0x07E0F81Fu; return (uint16_t)(r | (r >> 16));
}
static void fill(const Band& b, int x, int y, int w, int h, uint16_t c) {
  int x0 = x > b.x ? x : b.x, y0 = y > b.y ? y : b.y, x1 = x + w < b.x + b.w ? x + w : b.x + b.w, y1 = y + h < b.y + b.h ? y + h : b.y + b.h;
  for (int j = y0; j < y1; j++) { uint16_t* p = b.px + (j - b.y) * b.w + (x0 - b.x); for (int i = x0; i < x1; i++) *p++ = c; }
}

// Exact-area polygon fill: every edge adds its signed coverage to the pixels it
// crosses, a running sum along the row gives the coverage of each pixel.
struct Edge { float x0, y0, x1, y1; int8_t dir; };
static Edge edges[560]; static int n_edges;
static const int ROW = 760; static float acc[ROW + 3];

static void line(float x0, float y0, float x1, float y1) {
  if (y0 == y1 || n_edges >= (int)(sizeof edges / sizeof edges[0])) return;
  Edge& e = edges[n_edges++];
  if (y0 < y1) e = {x0, y0, x1, y1, 1}; else e = {x1, y1, x0, y0, -1};
}
// one edge piece inside a single row; x from the left of the shape
static inline void cover(float x0, float x1, float dy, int w) {
  if (x0 > x1) { float t = x0; x0 = x1; x1 = t; }
  int i0 = (int)x0, i1 = (int)x1;
  if (i0 >= w) return;
  if (i0 == i1) { float m = (x0 + x1) * 0.5f - (float)i0; acc[i0] += dy * (1 - m); acc[i0 + 1] += dy * m; return; }
  float s = dy / (x1 - x0), a = (float)(i0 + 1) - x0, prev = 0.5f * s * a * a, sum = prev; // area left in the first pixel
  acc[i0] += prev;
  for (int i = i0 + 1; i < i1; i++) { float v = s * ((float)i + 0.5f - x0); if (i <= w) acc[i] += v - sum; sum = v; }
  float b = x1 - (float)i1, last = dy - 0.5f * s * b * b; // coverage of the last pixel
  if (i1 <= w) acc[i1] += last - sum;
  if (i1 + 1 <= w) acc[i1 + 1] += dy - last;
}
// Worked out from the shape's own left edge, never the band's, so a partial redraw gives identical pixels.
static void flush(const Band& b, uint16_t c, float left, float right) {
  int sx = (int)floorf(left), w = (int)ceilf(right) - sx + 1; if (w > ROW) w = ROW;
  int c1 = b.x + b.w - sx; if (c1 > w) c1 = w;
  if (c1 > 0 && sx + w > b.x) {
    float ox = (float)sx;
    for (int j = 0; j < b.h; j++) {
      float ya = (float)(b.y + j), yb = ya + 1; bool any = false;
      for (int k = 0; k < n_edges; k++) {
        const Edge& e = edges[k];
        if (e.y1 <= ya || e.y0 >= yb) continue;
        if (!any) { any = true; memset(acc, 0, sizeof(float) * (size_t)(w + 2)); }
        float t0 = e.y0 > ya ? e.y0 : ya, t1 = e.y1 < yb ? e.y1 : yb, m = (e.x1 - e.x0) / (e.y1 - e.y0);
        float xa = e.x0 + (t0 - e.y0) * m - ox, xb = e.x0 + (t1 - e.y0) * m - ox;
        cover(xa < 0 ? 0 : xa, xb < 0 ? 0 : xb, (t1 - t0) * e.dir, w);
      }
      if (!any) continue;
      uint16_t* row = b.px + j * b.w - b.x + sx; float sum = 0;
      for (int i = 0; i < c1; i++) {
        sum += acc[i]; if (sx + i < b.x) continue;
        float v = sum < 0 ? -sum : sum; int a = v >= 1 ? 32 : (int)(v * 32 + 0.5f);
        if (a >= 32) row[i] = c; else if (a > 0) row[i] = mix(row[i], c, a);
      }
    }
  }
  n_edges = 0;
}
// adds a stored outline; returns its horizontal extent
static void outline(const int16_t* p, int contours, float tx, float ty, float s, float cs, float sn, float& lo, float& hi) {
  while (contours--) {
    int n = *p++; float fx = 0, fy = 0, lx = 0, ly = 0;
    for (int i = 0; i < n; i++, p += 2) {
      float ax = p[0] * s, ay = p[1] * s, x = tx + ax * cs - ay * sn, y = ty + ax * sn + ay * cs;
      if (x < lo) lo = x;
      if (x > hi) hi = x;
      if (i) line(lx, ly, x, y); else { fx = x; fy = y; }
      lx = x; ly = y;
    }
    line(lx, ly, fx, fy);
  }
}

// A thick line: each pixel takes its distance to the nearest piece, so joints are smooth and nothing is drawn twice.
static void draw_line(const Band& b, const Op& o, const char* data) {
  static uint8_t cov[W + 4]; int np = o.line.np; float r = o.line.half, in = (r - .5f) * (r - .5f), out = (r + .5f) * (r + .5f); if (r < .5f) in = 0;
  int y0 = o.y > b.y ? o.y : b.y, y1 = o.y + o.h < b.y + b.h ? o.y + o.h : b.y + b.h, X0 = o.x > b.x ? o.x : b.x, X1 = o.x + o.w < b.x + b.w ? o.x + o.w : b.x + b.w; if (X0 >= X1) return;
  auto at = [&](int i, float& x, float& y) { int16_t q[2]; memcpy(q, data + 4 * i, 4); x = q[0] / 16.0f; y = q[1] / 16.0f; };
  for (int j = y0; j < y1; j++) {
    float cy = (float)j + .5f, ax, ay, bx, by; int lo = X1, hi = X0; memset(cov, 0, (size_t)(X1 - X0)); at(0, ax, ay);
    for (int i = np > 1 ? 1 : 0; i < np; i++, ax = bx, ay = by) {
      at(i, bx, by); float t = ay < by ? ay : by, d = ay < by ? by : ay; if (cy < t - r - .5f || cy > d + r + .5f) continue;
      float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy, xa = ax < bx ? ax : bx, xb = ax < bx ? bx : ax;
      if (dy > 1 || dy < -1) { float g = dx / dy, u = ax + (cy - r - .5f - ay) * g, v = ax + (cy + r + .5f - ay) * g; if (u > v) { float w = u; u = v; v = w; } if (u > xa) xa = u < xb ? u : xb; if (v < xb) xb = v > xa ? v : xa; } // only the part near this row
      int c0 = (int)floorf(xa - r - .5f), c1 = (int)ceilf(xb + r + .5f); if (c0 < X0) c0 = X0; if (c1 > X1) c1 = X1;
      if (c0 < lo) lo = c0;
      if (c1 > hi) hi = c1;
      for (int x = c0; x < c1; x++) {
        uint8_t& q = cov[x - X0]; if (q == 32) continue;
        float px = (float)x + .5f - ax, py = cy - ay, s = l2 > 0 ? (px * dx + py * dy) / l2 : 0; s = s < 0 ? 0 : s > 1 ? 1 : s; float ex = px - s * dx, ey = py - s * dy, e2 = ex * ex + ey * ey;
        if (e2 >= out) continue;
        int a = e2 <= in ? 32 : (int)((r + .5f - sqrtf(e2)) * 32 + .5f); if (a > 32) a = 32; if (a > q) q = (uint8_t)a;
      }
    }
    uint16_t* row = b.px + (j - b.y) * b.w - b.x; for (int x = lo; x < hi; x++) { int a = cov[x - X0]; if (a == 32) row[x] = o.color; else if (a) row[x] = mix(row[x], o.color, a); }
  }
}

// ---------------------------------------------------------------- letters
int next_char(const char*& s) {
  unsigned char c = (unsigned char)*s; if (!c) return 0;
  s++;
  if (c < 0x80) return c;
  int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0, v = n == 3 ? c & 7 : n == 2 ? c & 15 : c & 31;
  if (!n) return '?';
  for (int i = 0; i < n; i++) { if (((unsigned char)*s & 0xC0) != 0x80) return '?'; v = (v << 6) | (*s++ & 0x3F); }
  return v;
}
static const Glyph& glyph(const Font& f, int c) {
  if (c >= 0x20 && c < 0x7F) return f.g[c - 0x20];
  int lo = 95, hi = f.n - 1;
  while (lo <= hi) { int m = (lo + hi) / 2; if (f.g[m].code == c) return f.g[m]; if (f.g[m].code < c) lo = m + 1; else hi = m - 1; }
  return f.g['?' - 0x20];
}
static int kern(const Font& f, int a, int b) {
  if (a > 126 || b > 126) return 0;
  uint16_t key = (uint16_t)((a << 8) | b); int lo = 0, hi = f.nk - 1;
  while (lo <= hi) { int m = (lo + hi) / 2; if (f.k[m].pair == key) return f.k[m].k; if (f.k[m].pair < key) lo = m + 1; else hi = m - 1; }
  return 0;
}
float text_width(int font, float size, const char* s) {
  const Font& f = FONTS[font]; int w = 0, prev = 0, c;
  while ((c = next_char(s))) { if (prev) w += kern(f, prev, c); w += glyph(f, c).adv; prev = c; }
  return (float)w * size / 1000.0f;
}
static void draw_text(const Band& b, const Op& o, const char* s) {
  const Font& f = FONTS[o.text.font]; float k = o.text.size / 1000.0f, x = o.text.x; int prev = 0, c;
  float right = (float)(b.x + b.w), left = (float)b.x;
  while ((c = next_char(s))) {
    if (prev) x += (float)kern(f, prev, c) * k;
    const Glyph& g = glyph(f, c); float adv = g.adv * k;
    if (x > right + o.text.size) break;
    if (g.contours && x + adv + o.text.size * 0.2f >= left) { float lo = 1e9f, hi = -1e9f; outline(f.pts + g.off, g.contours, x, o.text.base, k, 1, 0, lo, hi); flush(b, o.color, lo, hi); }
    x += adv; prev = c;
  }
}

// ---------------------------------------------------------------- the list
Op* List::add(uint8_t type, uint32_t c, float x0, float y0, float x1, float y1) {
  if (n_ >= MAX_OPS) { full_ = true; return nullptr; }
  Op* o = &ops_[n_]; memset((void*)o, 0, sizeof *o); o->type = type; o->color = rgb(c);
  float a = floorf(x0 < -500 ? -500 : x0), b = floorf(y0 < -500 ? -500 : y0), d = ceilf(x1 > 900 ? 900 : x1), e = ceilf(y1 > 900 ? 900 : y1);
  o->x = (int16_t)a; o->y = (int16_t)b; o->w = (int16_t)(d - a); o->h = (int16_t)(e - b);
  if (o->x >= W || o->y >= H || o->x + o->w <= 0 || o->y + o->h <= 0) return nullptr; // off the screen
  n_++; return o;
}
void List::done(Op* o) {
  uint32_t h = 2166136261u; const uint8_t* p = (const uint8_t*)o;
  for (size_t i = 0; i < offsetof(Op, hash); i++) h = (h ^ p[i]) * 16777619u;
  o->hash = h;
}
void List::rect(int x, int y, int w, int h, uint32_t c) {
  float a = roundf(X((float)x)), b = roundf(Y((float)y)); bool one = k_ == 1; Op* o = add(OP_RECT, c, a, b, one ? a + w : roundf(X((float)(x + w))), one ? b + h : roundf(Y((float)(y + h)))); if (o) done(o);
}
void List::poly(const float* xy, int n, uint32_t c) {
  if (n > 6) n = 6;
  float a = 1e9f, b = 1e9f, d = -1e9f, e = -1e9f;
  for (int i = 0; i < n; i++) { float x = X(xy[2 * i]), y = Y(xy[2 * i + 1]); a = fminf(a, x); d = fmaxf(d, x); b = fminf(b, y); e = fmaxf(e, y); }
  Op* o = add(OP_POLY, c, a, b, d, e); if (!o) return;
  o->n = (uint8_t)n; for (int i = 0; i < n; i++) { o->pt[2 * i] = (int16_t)lroundf(X(xy[2 * i]) * 16); o->pt[2 * i + 1] = (int16_t)lroundf(Y(xy[2 * i + 1]) * 16); }
  done(o);
}
void List::path(const Path& p, float x, float y, float s, uint32_t c, float deg) {
  x = X(x); y = Y(y); float k = s * k_ / 10.0f, r = deg * 0.01745329f, cs = cosf(r), sn = sinf(r), a = 1e9f, b = 1e9f, d = -1e9f, e = -1e9f; const int16_t* q = POINTS + p.off;
  for (int i = 0; i < p.contours; i++) { int n = *q++; for (; n; n--, q += 2) { float u = q[0] * k, v = q[1] * k, X = x + u * cs - v * sn, Y = y + u * sn + v * cs; a = fminf(a, X); d = fmaxf(d, X); b = fminf(b, Y); e = fmaxf(e, Y); } }
  Op* o = add(OP_PATH, c, a, b, d, e); if (!o) return;
  o->path.p = &p; o->path.tx = x; o->path.ty = y; o->path.s = k; o->path.deg = r; done(o);
}
void List::ring(float cx, float cy, float r, float in, uint32_t c) {
  cx = X(cx); cy = Y(cy); r *= k_; in *= k_; Op* o = add(OP_RING, c, cx - r, cy - r, cx + r, cy + r); if (!o) return;
  o->ring.cx = cx; o->ring.cy = cy; o->ring.r = r; o->ring.in = in; done(o);
}
static inline void put16(char* p, float v) { int16_t q = (int16_t)lroundf(v * 16); memcpy(p, &q, 2); }
void List::line(const float* xy, int n, float width, uint32_t c, float upto) {
  if (n < 1 || upto <= 0) return;
  if (used_ + 4 * n > POOL) { full_ = true; return; }
  float a = 1e9f, b = 1e9f, d = -1e9f, e = -1e9f, left = 1e9f; char* q = pool_ + used_; int m = 0; float px = 0, py = 0;
  if (upto < 1) { left = 0; for (int i = 1; i < n; i++) left += hypotf(xy[2 * i] - xy[2 * i - 2], xy[2 * i + 1] - xy[2 * i - 1]); left *= upto; }
  for (int i = 0; i < n; i++) {
    float x = xy[2 * i], y = xy[2 * i + 1]; bool last = false;
    if (i && upto < 1) { float s = hypotf(x - px, y - py); if (s >= left) { float t = s > 0 ? left / s : 0; x = px + (x - px) * t; y = py + (y - py) * t; last = true; } left -= s; }
    px = x; py = y; float u = X(x), v = Y(y); a = fminf(a, u); d = fmaxf(d, u); b = fminf(b, v); e = fmaxf(e, v); put16(q + 4 * m, u); put16(q + 4 * m + 2, v); m++; if (last) break;
  }
  float r = width * k_ / 2; Op* o = add(OP_LINE, c, a - r - 1, b - r - 1, d + r + 1, e + r + 1); if (!o) return;
  o->line.half = r; o->line.at = 0; o->line.np = (uint16_t)m; done(o); for (int i = 0; i < 4 * m; i++) o->hash = (o->hash ^ (uint8_t)q[i]) * 16777619u;
  o->line.at = (uint16_t)used_; used_ += 4 * m;
}
void List::area(const float* xy, int n, uint32_t c) {
  if (used_ + 4 * n > POOL) { full_ = true; return; }
  float a = 1e9f, b = 1e9f, d = -1e9f, e = -1e9f; char* q = pool_ + used_; for (int i = 0; i < n; i++) { float u = X(xy[2 * i]), v = Y(xy[2 * i + 1]); a = fminf(a, u); d = fmaxf(d, u); b = fminf(b, v); e = fmaxf(e, v); put16(q + 4 * i, u); put16(q + 4 * i + 2, v); }
  Op* o = add(OP_AREA, c, a, b, d, e); if (!o) return;
  o->line.np = (uint16_t)n; done(o); for (int i = 0; i < 4 * n; i++) o->hash = (o->hash ^ (uint8_t)q[i]) * 16777619u;
  o->line.at = (uint16_t)used_; used_ += 4 * n;
}
void List::round(int x, int y, int w, int h, int r, uint32_t c) {
  Op* o = add(OP_ROUND, c, roundf(X((float)x)), roundf(Y((float)y)), roundf(X((float)(x + w))), roundf(Y((float)(y + h)))); if (!o) return;
  float k = r * k_, m = fminf(o->w, o->h) / 2.0f; o->ring.r = k > m ? m : k; done(o);
}
void List::stroke(const Path& p, float x, float y, float sx, float sy, float width, uint32_t c) {
  const int16_t* q = POINTS + p.off; float b[2 * 72];
  for (int i = 0; i < p.contours; i++) { int n = *q++, m = n > 72 ? 72 : n; for (int k = 0; k < m; k++) { b[2 * k] = x + q[2 * k] * sx; b[2 * k + 1] = y + q[2 * k + 1] * sy; } q += 2 * n; line(b, m, width, c); }
}
void List::shade(int x, int y, int w, int h, uint8_t keep) { Op* o = add(OP_SHADE, 0, (float)x, (float)y, (float)(x + w), (float)(y + h)); if (o) { o->alpha = keep; done(o); } }
void List::bits(int x, int y, int cell, const uint32_t* rows, int n, uint32_t c) {
  if (used_ + 4 * n > POOL) { full_ = true; return; }
  Op* o = add(OP_BITS, c, (float)x, (float)y, (float)(x + n * cell), (float)(y + n * cell)); if (!o) return;
  o->n = (uint8_t)n; o->text.font = (uint8_t)cell; done(o); for (int i = 0; i < n; i++) o->hash = (o->hash ^ rows[i]) * 16777619u;
  memcpy(pool_ + used_, rows, (size_t)n * 4); o->text.str = (uint16_t)used_; used_ += 4 * n;
}
void List::text(float x, float y, float size, const char* s, uint32_t c, int font, Align al, float lh) {
  if (!s || !*s) return;
  const Font& f = FONTS[font]; float w = text_width(font, size, s), k = size / 1000.0f; if (lh <= 0) lh = roundf(size * 1.2f);
  if (al == CENTER) x -= w / 2; else if (al == RIGHT) x -= w;
  float base = Y(y + (lh - (f.asc + f.desc) * k) / 2 + f.asc * k); x = X(x); w *= k_; size *= k_; size_t n = strlen(s) + 1;
  if (used_ + (int)n > POOL) { full_ = true; return; }
  Op* o = add(OP_TEXT, c, x - size * 0.06f, base - size * 0.98f, x + w + size * 0.06f, base + size * 0.26f); if (!o) return;
  o->text.x = x; o->text.base = base; o->text.size = size; o->text.font = (uint8_t)font; o->text.str = 0; done(o);
  for (size_t i = 0; i + 1 < n; i++) o->hash = (o->hash ^ (uint8_t)s[i]) * 16777619u;
  memcpy(pool_ + used_, s, n); o->text.str = (uint16_t)used_; used_ += (int)n;
}
static void shorten(char* b, size_t cap, float w, float size, int font) {
  if (text_width(font, size, b) <= w) return;
  size_t n = strlen(b); if (n > cap - 4) n = cap - 4;
  while (n) { while (n > 1 && ((unsigned char)b[n - 1] & 0xC0) == 0x80) n--; n--; while (n && b[n - 1] == ' ') n--; strcpy(b + n, "\u2026"); if (text_width(font, size, b) <= w) return; }
}
void List::fit(float x, float y, float w, float size, const char* s, uint32_t c, int font, Align al, float lh) {
  char b[96]; snprintf(b, sizeof b, "%s", s); shorten(b, sizeof b, w, size, font); text(x, y, size, b, c, font, al, lh);
}
// The longest run of whole words from `s` that fits `w`, copied into b. Returns where the next line starts, or null if nothing is left.
static const char* take_line(const char*& s, float w, float size, int font, char* b, size_t cap, size_t& best) {
  while (*s == ' ') s++;
  const char *end = s, *p = s; best = 0; if (!*s) return nullptr;
  while (*p && *p != '\n') {
    const char* q = p; while (*q == ' ') q++;
    while (*q && *q != ' ' && *q != '\n') q++;
    size_t len = (size_t)(q - s); if (len >= cap) break;
    memcpy(b, s, len); b[len] = 0; float t = text_width(font, size, b); if (best && t > w) break;
    best = len; end = p = q; if (t > w) break;
  }
  return best || *s == '\n' ? end : nullptr;
}
int lines_needed(const char* s, float w, float size, int font) { char b[160]; size_t k; int n = 0; while (*s) { const char* e = take_line(s, w, size, font, b, sizeof b, k); if (!e) break; n++; s = *e == '\n' ? e + 1 : e; } return n; }
int List::para(float x, float y, float w, float size, const char* s, uint32_t c, int font, float lh, int lines, Align al) {
  if (lh <= 0) lh = roundf(size * 1.2f);
  int n = 0; char b[160]; size_t best;
  while (*s && n < lines) {
    const char* end = take_line(s, w, size, font, b, sizeof b, best); if (!end) break;
    bool more = *end && *end != '\n';
    if (n == lines - 1 && more) snprintf(b, sizeof b, "%s", s); else { memcpy(b, s, best); b[best] = 0; }
    char* nl = strchr(b, '\n'); if (nl) *nl = 0;
    shorten(b, sizeof b, w, size, font); text(x, y + (float)n * lh, size, b, c, font, al, lh); n++;
    s = end; if (*s == '\n') s++;
  }
  return n;
}

// ---------------------------------------------------------------- frames
static bool cut(const Rect& a, const Rect& b) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; }
static Rect join(const Rect& a, const Rect& b) {
  int x = a.x < b.x ? a.x : b.x, y = a.y < b.y ? a.y : b.y, r = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w, d = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
  return {(int16_t)x, (int16_t)y, (int16_t)(r - x), (int16_t)(d - y)};
}
uint16_t Screen::buf_[Screen::BAND];
void Screen::dirty(Rect r) {
  int x = r.x < 0 ? 0 : r.x & ~1, y = r.y < 0 ? 0 : r.y & ~1, x1 = r.x + r.w > W ? W : (r.x + r.w + 1) & ~1, y1 = r.y + r.h > H ? H : (r.y + r.h + 1) & ~1; // the panel wants even windows
  if (x >= x1 || y >= y1) return;
  r = {(int16_t)x, (int16_t)y, (int16_t)(x1 - x), (int16_t)(y1 - y)};
  for (bool again = true; again;) {
    again = false;
    for (int i = 0; i < nr_; i++) { Rect u = join(rects_[i], r); if (cut(rects_[i], r) || (int)u.w * u.h <= ((int)r.w * r.h + (int)rects_[i].w * rects_[i].h) * 5 / 4) { r = u; rects_[i] = rects_[--nr_]; again = true; break; } }
  }
  if (nr_ == MAX_DIRTY) { r = join(rects_[--nr_], r); dirty(r); return; }
  rects_[nr_++] = r;
}
void Screen::render(const List& l, const Rect& r) {
  int rows = BAND / r.w; rows &= ~1;
  for (int y = r.y; y < r.y + r.h; y += rows) {
    int h = r.y + r.h - y < rows ? r.y + r.h - y : rows; Band b{buf_, r.x, y, r.w, h}; Rect br{r.x, (int16_t)y, r.w, (int16_t)h};
    memset(buf_, 0, (size_t)(r.w * h) * 2);
    for (int i = 0; i < l.size(); i++) {
      const Op& o = l.op(i); if (!cut({o.x, o.y, o.w, o.h}, br)) continue;
      float lo = 1e9f, hi = -1e9f;
      switch (o.type) {
        case OP_RECT: fill(b, o.x, o.y, o.w, o.h, o.color); break;
        case OP_POLY: for (int k = 0; k < o.n; k++) { int m = (k + 1) % o.n; line(o.pt[2 * k] / 16.0f, o.pt[2 * k + 1] / 16.0f, o.pt[2 * m] / 16.0f, o.pt[2 * m + 1] / 16.0f); } flush(b, o.color, o.x, (float)(o.x + o.w)); break;
        case OP_PATH: outline(POINTS + o.path.p->off, o.path.p->contours, o.path.tx, o.path.ty, o.path.s, cosf(o.path.deg), sinf(o.path.deg), lo, hi); flush(b, o.color, lo, hi); break;
        case OP_BITS: for (int j = 0; j < o.n; j++) { uint32_t v; memcpy(&v, l.str(o) + 4 * j, 4); int q = o.text.font; for (int k = 0; k < o.n; k++) if ((v >> k) & 1) fill(b, o.x + k * q, o.y + j * q, q, q, o.color); } break;
        case OP_TEXT: draw_text(b, o, l.str(o)); break;
        case OP_LINE: draw_line(b, o, l.data(o)); break;
        case OP_AREA: { int16_t q[4]; for (int k = 0; k < o.line.np; k++) { memcpy(q, l.data(o) + 4 * k, 4); memcpy(q + 2, l.data(o) + 4 * ((k + 1) % o.line.np), 4); line(q[0] / 16.0f, q[1] / 16.0f, q[2] / 16.0f, q[3] / 16.0f); } flush(b, o.color, o.x, (float)(o.x + o.w)); break; }
        case OP_ROUND: {
          float q = o.ring.r, x0 = o.x + q, x1 = o.x + o.w - q, y0 = o.y + q, y1 = o.y + o.h - q; int m = (int)ceilf(q); if (m < 1) { fill(b, o.x, o.y, o.w, o.h, o.color); break; }
          fill(b, o.x, o.y + m, o.w, o.h - 2 * m, o.color); // the middle is a plain rectangle, only the ends are curved
          for (int side = 0; side < 2; side++) { float cy = side ? y1 : y0, sg = side ? 1.f : -1.f, edge = side ? (float)(o.y + o.h - m) : (float)(o.y + m), px = o.x, py = edge; if (edge < b.y - m || edge > b.y + b.h + m) continue;
            for (int k = 0; k <= 8; k++) { float t = k * 0.19635f, x = x0 - q * cosf(t), y = cy + sg * q * sinf(t); line(px, py, x, y); px = x; py = y; }
            for (int k = 8; k >= 0; k--) { float t = k * 0.19635f, x = x1 + q * cosf(t), y = cy + sg * q * sinf(t); line(px, py, x, y); px = x; py = y; }
            line(px, py, (float)(o.x + o.w), edge); line((float)(o.x + o.w), edge, o.x, edge); flush(b, o.color, o.x, (float)(o.x + o.w)); }
          break; }
        case OP_RING:
          for (int side = 0; side < (o.ring.in > 0 ? 2 : 1); side++) { float q = side ? o.ring.in : o.ring.r, px = o.ring.cx + q, py = o.ring.cy; const int N = 72;
            for (int k = 1; k <= N; k++) { float t = (float)(side ? -k : k) * 6.2831853f / N, x = o.ring.cx + q * cosf(t), v = o.ring.cy + q * sinf(t); line(px, py, x, v); px = x; py = v; } }
          flush(b, o.color, o.x, (float)(o.x + o.w)); break;
        case OP_SHADE: {
          int x0 = o.x > b.x ? o.x : b.x, y0 = o.y > b.y ? o.y : b.y, x1 = o.x + o.w < b.x + b.w ? o.x + o.w : b.x + b.w, y1 = o.y + o.h < b.y + b.h ? o.y + o.h : b.y + b.h, a = o.alpha >> 3;
          for (int j = y0; j < y1; j++) for (int k = x0; k < x1; k++) { uint16_t& p = buf_[(j - b.y) * b.w + k - b.x]; p = mix(0, p, a); }
          break; }
      }
    }
    d_.push(br, buf_); pixels += (uint32_t)(r.w * h);
  }
}
void Screen::end() {
  const List &a = l_[cur_], &b = l_[cur_ ^ 1]; nr_ = 0; frames++;
  if (all_) { rects_[0] = {0, 0, W, H}; nr_ = 1; all_ = false; }
  else {
    // the same thing at the end of both lists is unchanged even if something was added before it
    int na = a.size(), nb = b.size(), s = 0, e = 0;
    while (s < na && s < nb && a.op(s).hash == b.op(s).hash) s++;
    while (e < na - s && e < nb - s && a.op(na - 1 - e).hash == b.op(nb - 1 - e).hash) e++;
    for (int i = s; i < na - e || i < nb - e; i++) {
      if (i < na - e && i < nb - e && a.op(i).hash == b.op(i).hash) continue;
      if (i < na - e) dirty({a.op(i).x, a.op(i).y, a.op(i).w, a.op(i).h});
      if (i < nb - e) dirty({b.op(i).x, b.op(i).y, b.op(i).w, b.op(i).h});
    }
  }
  cur_ ^= 1;
  for (int i = 0; i < nr_; i++) render(l_[cur_], rects_[i]);
}
}}
