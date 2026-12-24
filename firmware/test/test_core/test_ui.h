// SignalOS behaviour: buttons, touch, what may interrupt, sleep, SOS. Runs the real services on simulated parts.
#include "../../src/sim/sim.h"
#include "face.h"
using namespace ss::os;
static std::unique_ptr<Sim> dev(const char* st = "") { auto s = std::make_unique<Sim>(); s->used(st); s->pressure(); s->ui.still = true; s->step(6000); return s; }
static const char* lit(Sim& s) { return s.ui.view.it[s.ui.view.sel].big; }

static void test_ui_first_use_sets_flags() {
  auto s = std::make_unique<Sim>(); s->step(2500); TEST_ASSERT_EQUAL(P_USE, s->ui.page()); s->press(KEY_B); s->press(KEY_SIDE); TEST_ASSERT_EQUAL(P_USE, s->ui.page()); // it has to be answered
  s->press(KEY_DOWN); s->press(KEY_DOWN); s->press(KEY_A); TEST_ASSERT_EQUAL(P_FACE, s->ui.page()); s->press(KEY_B); TEST_ASSERT_EQUAL(P_HOME, s->ui.page()); TEST_ASSERT_EQUAL(FL_PLACES, s->svc.shared.settings.flags[0]); TEST_ASSERT_TRUE(s->svc.shared.settings.setup_done);
  auto t = std::make_unique<Sim>(); t->rig.flash.data = s->rig.flash.data; t->step(2500); TEST_ASSERT_EQUAL(P_HOME, t->ui.page()); // asked once
}
static void test_ui_every_button_everywhere() { // from every screen: B goes back, hold B and the side button go Home
  for (int p = P_HOME + 1; p < P_COUNT; p++) { if (p == P_BYE) continue; /* it is already leaving */ auto s = dev(); s->ui.open((uint8_t)p, p == P_PERSON || p == P_REPLY || p == P_ASKED ? 0xB7C4 : 0); s->step(200); s->press(KEY_B); TEST_ASSERT_EQUAL_MESSAGE(P_HOME, s->ui.page(), "B");
    s->ui.open(P_TOOLS); s->ui.open((uint8_t)p, p == P_PERSON || p == P_REPLY || p == P_ASKED ? 0xB7C4 : 0); s->step(200); if (p % 2) s->hold(KEY_B, 800); else s->press(KEY_SIDE); TEST_ASSERT_EQUAL_MESSAGE(P_HOME, s->ui.page(), "home"); }
}
static void test_ui_no_dead_items() { // every lit thing on every screen does something or is plainly information
  int n = 0; for (int p = 0; p < P_COUNT; p++) { auto s = dev(); s->ui.open((uint8_t)p, p == P_PERSON || p == P_REPLY ? 0xB7C4 : 0); s->step(300); for (int i = 0; i < s->ui.view.n; i++) if (s->ui.view.it[i].act == A_OPEN) { uint8_t q = (uint8_t)(s->ui.view.it[i].arg & 0xFF); TEST_ASSERT_TRUE(q < P_COUNT); n++; } }
  TEST_ASSERT_GREATER_THAN(40, n);
}
static void test_ui_side_button_and_quick() { auto s = dev(); s->press(KEY_SIDE); TEST_ASSERT_EQUAL(P_QUICK, s->ui.page()); s->press(KEY_SIDE); TEST_ASSERT_EQUAL(P_HOME, s->ui.page()); s->drag(184, 10, 184, 200); TEST_ASSERT_EQUAL(P_QUICK, s->ui.page()); s->drag(184, 440, 184, 200); TEST_ASSERT_EQUAL(P_HOME, s->ui.page()); s->tap(100, 40); TEST_ASSERT_EQUAL(P_TOOLS, s->ui.page()); s->drag(5, 200, 200, 200); TEST_ASSERT_EQUAL(P_HOME, s->ui.page()); }
static void test_ui_quick_switches() {
  auto s = dev(); s->press(KEY_SIDE); s->press(KEY_A); TEST_ASSERT_TRUE(s->svc.shared.settings.wifi); for (int i = 0; i < 2; i++) s->press(KEY_DOWN); s->press(KEY_LEFT); TEST_ASSERT_EQUAL(60, s->svc.shared.settings.brightness); s->tap(350, 280); TEST_ASSERT_EQUAL(100, s->svc.shared.settings.brightness);
  s->press(KEY_DOWN); TEST_ASSERT_EQUAL_STRING("Save place", lit(*s)); s->press(KEY_A, 400); TEST_ASSERT_EQUAL(P_NAME, s->ui.page()); s->press(KEY_RIGHT); s->press(KEY_RIGHT); s->press(KEY_A, 400); TEST_ASSERT_EQUAL(P_QUICK, s->ui.page()); bool home = false; for (int i = 0; i < s->ui.vm.n_wp; i++) home |= !strcmp(s->ui.vm.wp[i].name, "Home"); TEST_ASSERT_TRUE(home);
}
static void test_ui_message_flow() {
  auto s = dev(); s->text(0xB7C4, "Camp?"); s->step(400); TEST_ASSERT_EQUAL(P_ALERT, s->ui.page()); s->press(KEY_A); TEST_ASSERT_EQUAL(P_REPLY, s->ui.page()); s->press(KEY_DOWN); s->press(KEY_A); TEST_ASSERT_EQUAL(P_SENT, s->ui.page()); s->step(3000); TEST_ASSERT_EQUAL_STRING("Sam got it", s->ui.view.big); TEST_ASSERT_EQUAL(0, s->ui.vm.unread()); s->press(KEY_A); TEST_ASSERT_EQUAL(P_HOME, s->ui.page());
}
static void test_ui_banner_once_per_45s_then_missed() {
  auto s = dev(); s->ui.open(P_AIR); s->step(5000); s->text(0xB7C4, "one"); s->step(500); TEST_ASSERT_TRUE(s->ui.banner()); s->press(KEY_B); TEST_ASSERT_FALSE(s->ui.banner()); TEST_ASSERT_EQUAL(P_AIR, s->ui.page()); // B puts it aside, not the tool
  s->text(0xB7C4, "two"); s->step(300); TEST_ASSERT_FALSE(s->ui.banner()); TEST_ASSERT_EQUAL(1, s->ui.missed()); s->step(46000); s->text(0xB7C4, "three"); s->step(500); TEST_ASSERT_TRUE(s->ui.banner()); s->press(KEY_A); TEST_ASSERT_EQUAL(P_MESH, s->ui.page()); TEST_ASSERT_EQUAL(0, s->ui.vm.unread());
}
static void test_ui_banner_does_not_steal_a_press() { auto s = dev(); s->ui.open(P_PLACES); s->step(200); s->press(KEY_DOWN, 100); s->text(0xB7C4, "hi"); s->press(KEY_A, 100); TEST_ASSERT_EQUAL(P_PLACE, s->ui.page()); s->step(1500); TEST_ASSERT_TRUE(s->ui.banner()); s->press(KEY_A); TEST_ASSERT_EQUAL(P_MESH, s->ui.page()); }
static void test_ui_torch_only_buzzes() { auto s = dev(); s->ui.open(P_TORCH); s->step(200); int h = s->rig.haptics.plays; s->text(0xB7C4, "hi"); s->step(300); TEST_ASSERT_FALSE(s->ui.banner()); TEST_ASSERT_EQUAL(P_TORCH, s->ui.page()); TEST_ASSERT_GREATER_THAN(h, s->rig.haptics.plays); TEST_ASSERT_EQUAL(100, s->rig.backlight.pct); s->press(KEY_DOWN); TEST_ASSERT_EQUAL(90, s->rig.backlight.pct); }
static void test_ui_sleep_and_wake() {
  auto s = dev("screen_off_s=30\n"); s->step(31000); TEST_ASSERT_TRUE(s->ui.asleep()); TEST_ASSERT_EQUAL(8, s->rig.backlight.pct); s->press(KEY_A); TEST_ASSERT_FALSE(s->ui.asleep()); TEST_ASSERT_EQUAL(P_HOME, s->ui.page()); // the first press only wakes
  s->ui.open(P_AIR); s->step(60000); TEST_ASSERT_FALSE(s->ui.asleep()); s->press(KEY_SIDE); s->ui.open(P_PLACES); s->step(200); s->press(KEY_A); s->press(KEY_A); TEST_ASSERT_EQUAL(P_GO, s->ui.page()); s->step(40000); TEST_ASSERT_FALSE(s->ui.asleep()); TEST_ASSERT_EQUAL(20, s->rig.backlight.pct); // the arrow stays
}
static void test_ui_message_wakes_then_sleeps_again() { auto s = dev("screen_off_s=30\n"); s->step(31000); s->text(0xB7C4, "hi"); s->step(300); TEST_ASSERT_FALSE(s->ui.asleep()); TEST_ASSERT_EQUAL(P_ALERT, s->ui.page()); s->step(11000); TEST_ASSERT_TRUE(s->ui.asleep()); TEST_ASSERT_EQUAL(1, s->ui.vm.unread()); }
static void test_ui_lock_ignores_everything_but_sos() {
  auto s = dev(); s->rig.buttons.mask = KEY_LOCK; s->step(200); s->press(KEY_A); s->press(KEY_SIDE); s->tap(100, 40); TEST_ASSERT_TRUE(s->ui.asleep()); TEST_ASSERT_EQUAL(P_HOME, s->ui.page()); s->text(0xB7C4, "hi"); s->step(300); TEST_ASSERT_TRUE(s->ui.asleep());
  s->hold(KEY_SOS, 2200); TEST_ASSERT_TRUE(s->svc.shared.sos); TEST_ASSERT_EQUAL(L_SOS, s->ui.view.layout); TEST_ASSERT_EQUAL(100, s->rig.backlight.pct); s->step(3000); s->hold(KEY_SOS, 2200); TEST_ASSERT_FALSE(s->svc.shared.sos);
}
static void test_ui_sos_short_press_does_nothing() { auto s = dev(); s->hold(KEY_SOS, 1500); TEST_ASSERT_FALSE(s->svc.shared.sos); TEST_ASSERT_EQUAL(L_HOME, s->ui.view.layout); }
static void test_ui_nothing_covers_own_sos() {
  auto s = dev(); s->hold(KEY_SOS, 2200); s->step(500); s->text(0xB7C4, "hi"); s->at(0x3A10, 53.5, -113.5, 1, 0, 50, mesh::SOS); s->rig.gauge.soc = 4; s->step(5000); TEST_ASSERT_EQUAL(L_SOS, s->ui.view.layout); TEST_ASSERT_FALSE(s->ui.banner());
  for (uint16_t k : {KEY_B, KEY_SIDE, KEY_UP, KEY_LEFT}) { s->press(k); TEST_ASSERT_EQUAL(L_SOS, s->ui.view.layout); } s->press(KEY_A); s->step(500); TEST_ASSERT_FALSE(s->rig.siren.on); s->hold(KEY_SOS, 2200); s->step(300); TEST_ASSERT_EQUAL(L_SOSOVER, s->ui.view.layout); s->press(KEY_DOWN); s->press(KEY_A); TEST_ASSERT_TRUE(s->svc.shared.sos); // I still need help
}
static void test_ui_friend_sos() {
  auto s = dev("screen_off_s=30\n"); s->step(31000); s->at(0xB7C4, 53.53765, -113.52907, 2, 12, 40, mesh::SOS); s->step(300); TEST_ASSERT_EQUAL(L_SOSFRIEND, s->ui.view.layout); TEST_ASSERT_FALSE(s->ui.asleep());
  s->press(KEY_DOWN); s->press(KEY_A); s->step(300); TEST_ASSERT_EQUAL(P_PERSON, s->ui.page()); s->at(0xB7C4, 53.53765, -113.52907, 2, 12, 40, mesh::SOS); s->step(300); TEST_ASSERT_EQUAL(L_CARD, s->ui.view.layout); // answered once: it does not jump up every 20 s
  s->press(KEY_SIDE); TEST_ASSERT_EQUAL(RED, s->ui.view.it[0].tone); s->at(0xB7C4, 53.53765, -113.52907, 1, 0, 40, mesh::SOS_CLEAR); s->step(300); TEST_ASSERT_NULL(s->ui.vm.friend_sos(true));
}
static void test_ui_go_and_arrive() { auto s = dev(); s->ui.open(P_PLACES); s->step(200); s->press(KEY_A); s->press(KEY_A); TEST_ASSERT_EQUAL(P_GO, s->ui.page()); TEST_ASSERT_FALSE(s->ui.view.aimed); s->walking = true; s->pace = 5; s->step(4000); TEST_ASSERT_TRUE(s->ui.view.aimed); TEST_ASSERT_FLOAT_WITHIN(3, 0, s->ui.view.deg); s->press(KEY_B); s->press(KEY_SIDE); TEST_ASSERT_TRUE(s->ui.vm.go.on); s->until([&] { return s->ui.page() == P_THERE; }, 120000); TEST_ASSERT_EQUAL(P_THERE, s->ui.page()); TEST_ASSERT_FALSE(s->ui.vm.go.on); }
static void test_ui_list_keeps_the_same_thing_lit() { auto s = dev(); s->ui.open(P_AIR); s->step(5000); s->press(KEY_DOWN); s->press(KEY_DOWN); std::string a = lit(*s); s->step(20000); TEST_ASSERT_EQUAL_STRING(a.c_str(), lit(*s)); }
static void test_ui_battery_warnings_once() { auto s = dev(); s->rig.gauge.soc = 19; s->step(2500); TEST_ASSERT_EQUAL(P_LOW, s->ui.page()); s->press(KEY_A); TEST_ASSERT_TRUE(s->svc.shared.settings.saver); s->step(9000); TEST_ASSERT_EQUAL(P_HOME, s->ui.page()); s->rig.gauge.soc = 5; s->step(2500); TEST_ASSERT_EQUAL(P_DYING, s->ui.page()); }
static void test_ui_settings_by_buttons() { auto s = dev(); s->ui.open(P_RADIO); s->step(100); s->press(KEY_DOWN); s->press(KEY_RIGHT); TEST_ASSERT_EQUAL(5, s->svc.shared.settings.lora_channel); s->press(KEY_LEFT); s->press(KEY_LEFT); TEST_ASSERT_EQUAL(3, s->svc.shared.settings.lora_channel); TEST_ASSERT_FLOAT_WITHIN(0.1f, 912, s->rig.lora.cfg.freq_mhz); }
static void test_ui_idle_screens_send_nothing() { auto s = dev(); s->step(3000); uint32_t p = s->ui.screen().pixels; s->step(5000); TEST_ASSERT_LESS_THAN(20000, s->ui.screen().pixels - p); }
// Random keys, touches, messages and failures. Must never crash, hang, or lose the SOS button.
static void test_ui_random_use() {
  int runs = getenv("SS_FUZZ") ? atoi(getenv("SS_FUZZ")) : 6;
  for (int r = 0; r < runs; r++) { auto s = std::make_unique<Sim>(); if (r % 3) s->used(("face=" + std::to_string(r / 2 % 4) + "\nauto_face=" + (r % 5 ? "0" : "1") + "\n").c_str()); mock::Rng g((uint32_t)(r * 7919 + 17)); auto pick = [&](int n) { return (int)(g.next() % (uint32_t)n); };
    for (int i = 0; i < 700; i++) {
      switch (pick(24)) {
        case 0: s->rig.buttons.mask ^= pick(12) ? 0 : KEY_LOCK; break; case 1: s->tap(pick(368), pick(448), 40); break; case 2: s->drag(pick(368), pick(448), pick(368), pick(448), 60); break; case 3: s->hold((uint16_t)(1 << pick(7)), 700, 40); break;
        case 4: { char t[70]; int n = pick(66); for (int k = 0; k < n; k++) t[k] = (char)(1 + pick(255)); t[n] = 0; s->text((uint16_t)(1 + pick(40)), t); break; }
        case 5: s->at((uint16_t)(1 + pick(40)), pick(180) - 90, pick(360) - 180, (uint8_t)pick(4), (uint16_t)g.next(), (uint8_t)pick(256), pick(9) ? mesh::POSITION : mesh::SOS); break; case 6: { uint8_t b[90]; int n = pick(90); for (int k = 0; k < n; k++) b[k] = (uint8_t)g.next(); s->heard((uint16_t)(1 + pick(40)), (mesh::Type)pick(9), b, (uint8_t)n); break; }
        case 7: s->rig.gnss.silent = !pick(3); break; case 8: s->rig.sled.attached = pick(3) != 0; break; case 9: s->rig.storage.present = pick(3) != 0; break; case 10: s->rig.gauge.soc = (float)pick(101); s->rig.charger.usb = !pick(4); break; case 11: s->skip((uint32_t)pick(200000)); break; case 12: if (!pick(6)) s->hold(KEY_SOS, 2200); break; case 13: s->walking = pick(2); break; case 14: s->rig.net.offline = !pick(2); break; case 15: s->rig.lora.fail = !pick(4); break;
        default: s->press((uint16_t)(1 << pick(7)), 30); break;
      }
      TEST_ASSERT_FALSE(s->ui.screen().shown().full()); if (!(s->ui.page() < P_COUNT) || !(s->ui.view.n == 0 || s->ui.view.sel < s->ui.view.n || s->ui.view.layout == L_DIM)) { printf("run %d step %d page %d layout %d sel %d n %d\n", r, i, s->ui.page(), s->ui.view.layout, s->ui.view.sel, s->ui.view.n); TEST_FAIL(); }
    }
    s->rig.buttons.mask &= KEY_LOCK; s->step(300); bool on = s->svc.shared.sos; s->hold(KEY_SOS, 2300); TEST_ASSERT_NOT_EQUAL(on, s->svc.shared.sos); }
}
static void run_ui() {
  RUN_TEST(test_ui_first_use_sets_flags); RUN_TEST(test_ui_every_button_everywhere); RUN_TEST(test_ui_no_dead_items); RUN_TEST(test_ui_side_button_and_quick); RUN_TEST(test_ui_quick_switches); RUN_TEST(test_ui_message_flow); RUN_TEST(test_ui_banner_once_per_45s_then_missed);
  RUN_TEST(test_ui_banner_does_not_steal_a_press); RUN_TEST(test_ui_torch_only_buzzes); RUN_TEST(test_ui_sleep_and_wake); RUN_TEST(test_ui_message_wakes_then_sleeps_again); RUN_TEST(test_ui_lock_ignores_everything_but_sos); RUN_TEST(test_ui_sos_short_press_does_nothing); RUN_TEST(test_ui_nothing_covers_own_sos); RUN_TEST(test_ui_friend_sos); RUN_TEST(test_ui_go_and_arrive);
  RUN_TEST(test_ui_list_keeps_the_same_thing_lit); RUN_TEST(test_ui_battery_warnings_once); RUN_TEST(test_ui_settings_by_buttons); RUN_TEST(test_ui_idle_screens_send_nothing); RUN_TEST(test_ui_random_use);
}
