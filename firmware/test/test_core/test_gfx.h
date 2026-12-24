// Renderer: exact fills, and a partial redraw must give the same picture as a full one.
#include "gfx.h"
#include <memory>
struct Panel : gfx::IDisplay { std::vector<uint16_t> fb = std::vector<uint16_t>(gfx::W * gfx::H, 0x1234); int odd = 0;
  void push(const gfx::Rect& r, const uint16_t* px) override { odd += (r.x & 1) || (r.y & 1) || (r.w & 1) || (r.h & 1); for (int j = 0; j < r.h; j++) memcpy(&fb[(size_t)((r.y + j) * gfx::W + r.x)], px + j * r.w, (size_t)r.w * 2); }
  uint16_t at(int x, int y) { return fb[(size_t)(y * gfx::W + x)]; } };
static void scene(gfx::List& l, int k) {
  l.rect(0, 60, 368, 90, 0x17191c); const float f[] = {26.f, 134.f, 364.f, 134.f, 327.3f + k, 185.f, 364.f, 236.f, 26.f, 236.f}; l.poly(f, 5, 0xc9982b);
  l.text(30, 20 + k * 1.7f, 33, "Pri\xC3\xA9 AV 12\xC2\xB0", 0xe0dfd6); l.path(gfx::ARROW, 184, 260, 2.1f, 0xc9982b, 17.0f * k); l.ring(80.5f, 380, 40, 30, 0x8d9094);
  if (k & 1) l.text(40, 330, 20, "only sometimes", 0xffffff, 0); if (k > 2) l.shade(0, 200, 368, 100, 115);
  l.para(180, 350, 170, 19, "A longer line that has to wrap and then stop", 0xffffff, 0, 24, 2);
}
static void test_gfx_fill_exact() {
  Panel p; auto s = std::make_unique<gfx::Screen>(p); gfx::List& l = s->begin(); l.rect(10, 12, 20, 6, 0xff0000); const float t[] = {100, 100, 140, 100, 140, 140, 100, 140}; l.poly(t, 4, 0x00ff00);
  const float h[] = {200.5f, 100, 210, 100, 210, 110, 200.5f, 110}; l.poly(h, 4, 0xffffff); s->end();
  TEST_ASSERT_EQUAL_HEX16(0, p.at(0, 0)); TEST_ASSERT_EQUAL_HEX16(0xF800, p.at(10, 12)); TEST_ASSERT_EQUAL_HEX16(0xF800, p.at(29, 17)); TEST_ASSERT_EQUAL_HEX16(0, p.at(30, 17));
  TEST_ASSERT_EQUAL_HEX16(0x07E0, p.at(100, 100)); TEST_ASSERT_EQUAL_HEX16(0x07E0, p.at(139, 139)); TEST_ASSERT_EQUAL_HEX16(0, p.at(140, 139));
  TEST_ASSERT_INT_WITHIN(1, 16, p.at(200, 105) & 31); TEST_ASSERT_EQUAL_HEX16(0xFFFF, p.at(201, 105));
}
static void test_gfx_partial_equals_full() {
  Panel a; auto s = std::make_unique<gfx::Screen>(a);
  for (int k = 0; k < 6; k++) {
    scene(s->begin(), k); s->end(); Panel b; auto f = std::make_unique<gfx::Screen>(b); scene(f->begin(), k); f->end();
    int bad = 0; for (size_t i = 0; i < a.fb.size(); i++) bad += a.fb[i] != b.fb[i]; TEST_ASSERT_EQUAL_MESSAGE(0, bad, "pixels differ"); TEST_ASSERT_EQUAL(0, a.odd);
  }
  uint32_t px = s->pixels; scene(s->begin(), 5); s->end(); TEST_ASSERT_EQUAL(px, s->pixels); // nothing changed, nothing sent
}
static void test_gfx_text_measures_and_shortens() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, gfx::text_width(1, 40, "Truck"), 2 * gfx::text_width(1, 20, "Truck"));
  TEST_ASSERT_TRUE(gfx::text_width(1, 20, "AV") < gfx::text_width(1, 20, "A") + gfx::text_width(1, 20, "V"));
  auto l = std::make_unique<gfx::List>(); l->clear(); l->fit(0, 0, 90, 24, "Eduroam-Guest-Network", 0xffffff); const char* t = l->str(l->op(0)); TEST_ASSERT_NOT_NULL(strstr(t, "\xE2\x80\xA6")); TEST_ASSERT_TRUE(gfx::text_width(1, 24, t) <= 90);
  l->clear(); TEST_ASSERT_EQUAL(2, l->para(0, 0, 170, 19, "A longer line that has to wrap and then stop", 0xffffff, 0, 24, 2));
  l->clear(); TEST_ASSERT_EQUAL(1, l->para(0, 0, 60, 24, "Donaudampfschifffahrt", 0xffffff)); l->text(0, 0, 20, "", 0); l->text(0, 0, 20, "\xFF\xC3", 0xffffff); // broken text must not break us
}
static void run_gfx() { RUN_TEST(test_gfx_fill_exact); RUN_TEST(test_gfx_partial_equals_full); RUN_TEST(test_gfx_text_measures_and_shortens); }
