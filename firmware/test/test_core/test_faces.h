// The four faces: same data, same buttons, different looks. Plus choosing one and switching by itself.
static const char* const FACES[] = {"face=0\n", "face=1\n", "face=2\n", "face=3\n"};
static bool drawn(Sim& s, int item) { for (int i = 0; i < s.ui.hits().n; i++) if (s.ui.hits().h[i].item == item) return true; return false; }

static void test_gfx_line_width_and_ends() {
  Panel p; auto s = std::make_unique<gfx::Screen>(p); gfx::List& l = s->begin(); const float a[] = {50, 100, 150, 100}, b[] = {200, 100, 240, 100, 240, 160}; l.line(a, 2, 6, 0xffffff); l.line(b, 3, 6, 0xffffff); l.line(a, 1, 10, 0xff0000); s->end();
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, p.at(100, 97)); TEST_ASSERT_EQUAL_HEX16(0xFFFF, p.at(100, 102)); TEST_ASSERT_EQUAL_HEX16(0, p.at(100, 96)); TEST_ASSERT_EQUAL_HEX16(0, p.at(100, 103)); TEST_ASSERT_EQUAL_HEX16(0, p.at(154, 100)); // 6 wide, round end 3 past the last point
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, p.at(240, 100)); TEST_ASSERT_EQUAL_HEX16(0xF800, p.at(50, 100));
}
static void test_gfx_line_grows() {
  Panel p; auto s = std::make_unique<gfx::Screen>(p); const float a[] = {50, 100, 150, 100, 150, 200}; s->begin().line(a, 3, 6, 0xffffff, .25f); s->end(); TEST_ASSERT_EQUAL_HEX16(0xFFFF, p.at(98, 100)); TEST_ASSERT_EQUAL_HEX16(0, p.at(110, 100));
  s->begin().line(a, 3, 6, 0xffffff, 1); s->end(); TEST_ASSERT_EQUAL_HEX16(0xFFFF, p.at(150, 198));
}
static void more_shapes(gfx::List& l, int k) {
  const float q[] = {-20, 200.f + k, 60, 140, 61, 230, 90, 180.f - k * 3, 200, 181, 390, 181}; l.line(q, 6, 5 + k * .5f, 0x5fb3c8); l.round(20, 20 + k * 3, 200, 60, 18, 0xd8442a); l.area(q, 6, 0x3a0d06); l.stroke(gfx::PEN_DIGITS[k].p, 100, 330, .1f, .1f, 20, 0xff5a30); l.stroke(gfx::CUT_DIGITS[9 - k].p, 200, 330, .1f, .1f, 6, 0xffffff);
  l.path(gfx::SOLIDS[k], 250, 250, .7f, 0xffffff, 11.f * k); l.text(20, 360, 30, "Pri\xC3\xA9 is 348 m away", 0xe3b9c8, gfx::F_SAY); l.place(200, 20, .4f); l.text(0, 0, 40, "Small", 0xffffff, gfx::F_MONO); l.rect(0, 60, 100, 40, 0xffffff); l.line(q, 6, 8, 0xffffff); l.place(0, 0, 1);
}
static void test_gfx_new_shapes_partial_equals_full() {
  Panel a; auto s = std::make_unique<gfx::Screen>(a);
  for (int k = 0; k < 8; k++) { more_shapes(s->begin(), k); s->end(); Panel b; auto f = std::make_unique<gfx::Screen>(b); more_shapes(f->begin(), k); f->end(); int bad = 0; for (size_t i = 0; i < a.fb.size(); i++) bad += a.fb[i] != b.fb[i]; TEST_ASSERT_EQUAL_MESSAGE(0, bad, "pixels differ"); }
}
static void test_gfx_every_letter_in_every_font() { // no missing or broken outlines
  for (int f = 0; f < gfx::F_COUNT; f++) for (int c = 0x21; c < 0x7F; c++) { char t[2] = {(char)c, 0}; TEST_ASSERT_GREATER_THAN(100, (int)gfx::text_width(f, 1000, t)); TEST_ASSERT_GREATER_THAN(0, gfx::FONTS[f].g[c - 0x20].contours); }
  for (int k = 0; k < gfx::SIL_COUNT; k++) { TEST_ASSERT_GREATER_THAN(0, gfx::SOLIDS[k].contours); TEST_ASSERT_EQUAL(1, gfx::OVER[k].contours); const int16_t* p = gfx::POINTS + gfx::OVER[k].off; TEST_ASSERT_LESS_THAN(150, p[0]); TEST_ASSERT_INT_WITHIN(12, 0, p[2]); TEST_ASSERT_INT_WITHIN(12, 0, p[2 * p[0]]); } // starts and ends on the ground
}
static void test_faces_show_what_a_does() { // on every screen of every face the lit item can be seen and tapped, and Up and Down reach every item
  for (int f = 0; f < FACE_COUNT; f++) for (int p = 0; p < P_COUNT; p++) {
    if (p == P_BYE) continue; // nothing to press there
    auto s = dev(FACES[f]); s->at(0xB7C4, 53.53765, -113.52907); s->press(KEY_SIDE); if (s->ui.page() != P_HOME) s->press(KEY_SIDE); s->ui.open((uint8_t)p, p == P_PERSON || p == P_REPLY || p == P_ASKED ? 0xB7C4 : 0); s->step(300); TEST_ASSERT_EQUAL(f, s->ui.face()); uint64_t seen = 0; char m[80];
    bool grid = p == P_NAME || p == P_QUICK || p == P_TOOLS; static const uint16_t K[] = {KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT}; mock::Rng g(7);
    for (int i = 0; i < (grid ? 400 : 60); i++) { int k = s->ui.view.sel; if (s->ui.view.n && s->ui.view.it[k].act != A_NONE) { snprintf(m, sizeof m, "%s page %d item %d", face::NAME[f], p, k); TEST_ASSERT_TRUE_MESSAGE(drawn(*s, k), m); } seen |= 1ull << k; uint8_t was = s->ui.page(); s->press(grid ? K[g.next() % 4] : i < 30 ? KEY_DOWN : KEY_UP, 80); if (s->ui.page() != was) break; }
    for (int i = 0; i < s->ui.view.n && i < 60; i++) { const Item& t = s->ui.view.it[i]; bool side = t.foot || s->ui.view.layout == L_TORCH; if (t.act == A_NONE || side) continue; snprintf(m, sizeof m, "%s page %d cannot reach item %d", face::NAME[f], p, i); TEST_ASSERT_TRUE_MESSAGE((seen >> i) & 1, m); }
  }
}
static void test_faces_buttons_mean_the_same() {
  for (int f = 0; f < FACE_COUNT; f++) {
    auto s = dev(FACES[f]); s->text(0xB7C4, "Camp?"); s->step(400); TEST_ASSERT_EQUAL(P_ALERT, s->ui.page()); s->press(KEY_A); TEST_ASSERT_EQUAL(P_REPLY, s->ui.page()); s->press(KEY_DOWN); s->press(KEY_A); s->step(3000); TEST_ASSERT_EQUAL_STRING("Sam got it", s->ui.view.big); s->press(KEY_A); TEST_ASSERT_EQUAL(P_HOME, s->ui.page());
    s->press(KEY_SIDE); TEST_ASSERT_EQUAL(P_QUICK, s->ui.page()); s->press(KEY_A); TEST_ASSERT_TRUE(s->svc.shared.settings.wifi); for (int i = 0; i < 12 && s->ui.view.sel != 8; i++) s->press(KEY_DOWN); TEST_ASSERT_EQUAL(8, s->ui.view.sel); s->press(KEY_LEFT); TEST_ASSERT_EQUAL(60, s->svc.shared.settings.brightness); s->press(KEY_B);
    s->hold(KEY_SOS, 2200); s->step(300); TEST_ASSERT_EQUAL(L_SOS, s->ui.view.layout); TEST_ASSERT_TRUE(s->svc.shared.sos);
  }
}
static void test_face_first_choice_and_change() {
  auto s = std::make_unique<Sim>(); s->step(2500); s->press(KEY_A); TEST_ASSERT_EQUAL(P_FACE, s->ui.page()); TEST_ASSERT_EQUAL(FACE_HOIST, s->ui.view.pick); s->press(KEY_RIGHT); s->press(KEY_RIGHT); TEST_ASSERT_EQUAL(FACE_TRACES, s->ui.view.pick); TEST_ASSERT_EQUAL(FACE_HOIST, s->ui.face()); // only looking
  s->press(KEY_A); TEST_ASSERT_EQUAL(P_HOME, s->ui.page()); TEST_ASSERT_EQUAL(FACE_TRACES, s->ui.face()); s->step(1500);
  auto t = std::make_unique<Sim>(); t->rig.flash.data = s->rig.flash.data; t->step(3000); TEST_ASSERT_EQUAL(FACE_TRACES, t->ui.face()); t->ui.open(P_FACE); t->step(100); t->press(KEY_LEFT); t->press(KEY_LEFT); t->press(KEY_LEFT); TEST_ASSERT_EQUAL(FACE_EMBER, t->ui.view.pick); t->press(KEY_B); TEST_ASSERT_EQUAL(FACE_TRACES, t->ui.face()); // B changes nothing
}
static void test_face_switches_by_itself() {
  auto s = dev("screen_off_s=30\nauto_face=1\nwhen0=1\nwhen1=2\nwhen2=0\nwhen3=3\ntz_min=-420\n"); // it starts at 14:34 in Edmonton
  s->rig.net.unix_at_0 -= 10800; s->rig.gnss.unix0 = s->rig.net.unix_at_0; s->step(3000);
  TEST_ASSERT_FALSE(s->ui.vm.dark()); TEST_ASSERT_EQUAL(FACE_SENTENCE, s->ui.face()); Settings q = s->svc.shared.settings; q.wifi = true; Cmd c(CMD_SET_SETTINGS); c.settings = q; s->bus.cmds.push(c); s->ui.open(P_AIR); s->until([&] { return s->ui.vm.wifi.state == NET_ONLINE; }); s->step(3000);
  TEST_ASSERT_EQUAL(FACE_SENTENCE, s->ui.face()); s->press(KEY_SIDE); s->step(31000); TEST_ASSERT_TRUE_MESSAGE(s->ui.asleep(), "asleep"); TEST_ASSERT_EQUAL(FACE_TRACES, s->ui.face()); // never while in use
  s->skip(4 * 3600000u); s->step(31000); TEST_ASSERT_TRUE_MESSAGE(s->ui.vm.dark(), "dark"); s->step(1000); TEST_ASSERT_EQUAL(FACE_EMBER, s->ui.face()); s->press(KEY_A); s->ui.open(P_TORCH); s->step(200); TEST_ASSERT_TRUE(s->ui.view.ok); // red light after dark
  s->press(KEY_SIDE); s->ui.open(P_FACE, 1); s->step(100); s->press(KEY_A); TEST_ASSERT_EQUAL(FACE_HOIST, s->ui.face()); TEST_ASSERT_FALSE(s->svc.shared.settings.auto_face);
}
static void test_dark_follows_the_sun() {
  auto v = std::make_unique<Vm>(); v->now = 1000; auto at = [&](uint32_t t, double la, double lo) { v->utc0 = t; v->have_pos = true; v->lat = la; v->lon = lo; return v->dark(); };
  TEST_ASSERT_FALSE(at(1782068400u, 53.5, -113.5)); TEST_ASSERT_FALSE(at(1782100800u, 53.5, -113.5)); TEST_ASSERT_TRUE(at(1782113400u, 53.5, -113.5)); // 21 June 2026, Edmonton: 13:00, 22:00 (still light), 01:30
  TEST_ASSERT_TRUE(at(1766361600u, 53.5, -113.5)); TEST_ASSERT_FALSE(at(1766343600u, 53.5, -113.5)); // 21 December 2025: 17:00 and 12:00
}
static void run_faces() {
  RUN_TEST(test_gfx_line_width_and_ends); RUN_TEST(test_gfx_line_grows); RUN_TEST(test_gfx_new_shapes_partial_equals_full); RUN_TEST(test_gfx_every_letter_in_every_font);
  RUN_TEST(test_faces_show_what_a_does); RUN_TEST(test_faces_buttons_mean_the_same); RUN_TEST(test_face_first_choice_and_change); RUN_TEST(test_face_switches_by_itself); RUN_TEST(test_dark_follows_the_sun);
}
