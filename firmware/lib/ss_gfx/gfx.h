// SignalOS renderer. A screen is a short list of shapes and words. Each frame the
// new list is compared with the last one, and only the parts that changed are
// drawn again and sent to the display. No bitmaps, no widgets, no heap.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "outlines_gen.h"
namespace ss { namespace gfx {

static const int W = 368, H = 448;
struct Rect { int16_t x, y, w, h; };
struct IDisplay { virtual ~IDisplay() {} virtual void push(const Rect& r, const uint16_t* px) = 0; }; // RGB565, native byte order

inline uint16_t rgb(uint32_t c) { return (uint16_t)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x1F)); }

enum OpType : uint8_t { OP_RECT, OP_POLY, OP_PATH, OP_TEXT, OP_RING, OP_SHADE, OP_BITS, OP_LINE, OP_ROUND, OP_AREA };
struct Op {
  uint8_t type, n; uint16_t color; int16_t x, y, w, h;  // bounding box
  union { int16_t pt[12]; struct { const Path* p; float tx, ty, s, deg; } path; struct { float x, base, size; uint16_t str; uint8_t font; } text; struct { float cx, cy, r, in; } ring; struct { float half; uint16_t at, np; } line; uint8_t alpha; };
  uint32_t hash;
};

float text_width(int font, float size, const char* s);       // UTF-8
int lines_needed(const char* s, float w, float size, int font);  // how many lines `para` would use
int next_char(const char*& s);                                // decodes one character; unknown ones become '?'
enum Align : uint8_t { LEFT = 0, CENTER, RIGHT };

class List {
 public:
  static const int MAX_OPS = 220, POOL = 5200;
  void clear() { n_ = 0; used_ = 0; dx_ = dy_ = ox_ = oy_ = 0; k_ = 1; full_ = false; }
  void shift(float dx, float dy) { dx_ = dx; dy_ = dy; }      // moves everything added after it
  void place(float x, float y, float scale) { ox_ = x; oy_ = y; k_ = scale; } // draws everything after it smaller, e.g. a preview; 0, 0, 1 = normal
  void rect(int x, int y, int w, int h, uint32_t c);
  void poly(const float* xy, int points, uint32_t c);         // up to 6 points
  void path(const Path& p, float x, float y, float scale, uint32_t c, float deg = 0); // scale: size of one unit of the drawing
  // A line through n points with round corners and ends. `upto`: how much of it to draw, 0..1.
  void line(const float* xy, int n, float width, uint32_t c, float upto = 1);
  void stroke(const Path& p, float x, float y, float sx, float sy, float width, uint32_t c); // stored centre lines
  void area(const float* xy, int n, uint32_t c);              // filled, any number of points
  void round(int x, int y, int w, int h, int r, uint32_t c);  // rectangle with round corners
  void ring(float cx, float cy, float r, float inner, uint32_t c);
  void bits(int x, int y, int cell, const uint32_t* rows, int n, uint32_t c); // n x n squares, for QR codes
  void shade(int x, int y, int w, int h, uint8_t keep);       // darkens what is below; keep 255 = unchanged
  // y is the top of a line `lh` high (0 = 1.2 x size), like the design files.
  void text(float x, float y, float size, const char* s, uint32_t c, int font = 1, Align al = LEFT, float lh = 0);
  // Wraps to `w`, at most `lines` lines; what does not fit ends in "…". Returns the lines used.
  int para(float x, float y, float w, float size, const char* s, uint32_t c, int font = 1, float lh = 0, int lines = 4, Align al = LEFT);
  void fit(float x, float y, float w, float size, const char* s, uint32_t c, int font = 1, Align al = LEFT, float lh = 0); // one line, shortened with "…"
  int size() const { return n_; }
  const Op& op(int i) const { return ops_[i]; }
  const char* str(const Op& o) const { return pool_ + o.text.str; }
  const char* data(const Op& o) const { return pool_ + o.line.at; }
  bool full() const { return full_; }
 private:
  Op* add(uint8_t type, uint32_t c, float x0, float y0, float x1, float y1);
  void done(Op* o);
  Op ops_[MAX_OPS]; char pool_[POOL]; int n_ = 0, used_ = 0; float dx_ = 0, dy_ = 0, ox_ = 0, oy_ = 0, k_ = 1; float X(float x) const { return (x + dx_) * k_ + ox_; } float Y(float y) const { return (y + dy_) * k_ + oy_; } bool full_ = false;
};

class Screen {
 public:
  explicit Screen(IDisplay& d) : d_(d) {}
  List& begin() { List& l = l_[cur_ ^ 1]; l.clear(); return l; }
  void end();                       // compares, draws, sends
  void redraw() { all_ = true; }
  const List& shown() const { return l_[cur_]; }
  uint32_t pixels = 0, frames = 0;  // sent so far
 private:
  void dirty(Rect r); void render(const List& l, const Rect& r);
  static const int BAND = W * 40, MAX_DIRTY = 10;
  IDisplay& d_; List l_[2]; int cur_ = 0; bool all_ = true; Rect rects_[MAX_DIRTY]; int nr_ = 0; static uint16_t buf_[BAND]; // internal RAM on the device; one screen draws at a time
};
}}
