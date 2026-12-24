// What the four faces have in common. Each face is one function that draws a View.
#pragma once
#include "ui.h"
namespace ss { namespace os { namespace face {
struct P { gfx::List& l; Hits& h; const View& v; const Vm& m; const View* home; }; // home: the Home screen, for the face preview
int window(int n, int vis, int sel);                       // first row of a list so that `sel` is in view
float back_out(float t); float ease_out(float t);          // 0..1 in, 0..1 out
int wraps(const char* s, float w, float size, int font);   // lines a text needs
float fit_size(const char* s, float w, int lines, float most, float least, int font); // largest size that needs at most `lines`
void squeeze(gfx::List& l, float x, float y, float w, float size, float least, const char* s, uint32_t c, int font, gfx::Align al = gfx::LEFT, float lh = 0); // smaller first, then shortened
uint8_t silhouette(uint8_t icon, const char* name);        // a place called Truck looks like one
bool wet(uint8_t cond); bool night(const View& v);
void preview(P& p, uint32_t frame, uint32_t arrows, float width); // choosing a face: Home in that face, with an arrow on both sides
extern const char* const NAME[FACE_COUNT]; extern const char* const ABOUT[FACE_COUNT];
}
void draw_hoist(face::P& p); void draw_sentence(face::P& p); void draw_traces(face::P& p); void draw_ember(face::P& p);
void draw_face(uint8_t which, face::P& p);
}}
