// What makes it a system and not a set of screens: switching off, restarting, updates, crashes, erasing,
// full cards, and that every one of these has its own look in each face.
static uint64_t picture(Sim& s) { uint64_t h = 1469598103934665603ull; for (uint16_t p : s.panel.fb) h = (h ^ p) * 1099511628211ull; return h; }
static void all_different(const char* what, const std::function<void(Sim&)>& story) {
  uint64_t h[FACE_COUNT]; for (int f = 0; f < FACE_COUNT; f++) { auto s = dev(FACES[f]); story(*s); h[f] = picture(*s); for (int k = 0; k < f; k++) TEST_ASSERT_TRUE_MESSAGE(h[k] != h[f], (std::string(what) + ": " + face::NAME[k] + " and " + face::NAME[f] + " look the same").c_str()); }
}
static void test_every_screen_in_every_face() {
  for (int p = 0; p < P_COUNT; p++) all_different(("page " + std::to_string(p)).c_str(), [p](Sim& s) { s.at(0xB7C4, 53.53765, -113.52907); s.press(KEY_SIDE); if (s.ui.page() != P_HOME) s.press(KEY_SIDE); s.ui.open((uint8_t)p, p == P_PERSON || p == P_REPLY || p == P_ASKED ? 0xB7C4 : 0); s.step(300); });
  all_different("own SOS", [](Sim& s) { s.hold(KEY_SOS, 2200); s.step(300); TEST_ASSERT_EQUAL(L_SOS, s.ui.view.layout); });
  all_different("holding SOS", [](Sim& s) { s.rig.buttons.mask = KEY_SOS; s.step(1200); TEST_ASSERT_EQUAL(L_SOSHOLD, s.ui.view.layout); });
  all_different("SOS stopped", [](Sim& s) { s.hold(KEY_SOS, 2200); s.step(300); s.hold(KEY_SOS, 2200); s.step(300); TEST_ASSERT_EQUAL(L_SOSOVER, s.ui.view.layout); });
  all_different("a friend's SOS", [](Sim& s) { s.at(0xB7C4, 53.53765, -113.52907, 1, 0, 40, mesh::SOS); s.step(300); TEST_ASSERT_EQUAL(L_SOSFRIEND, s.ui.view.layout); });
  all_different("locked", [](Sim& s) { s.rig.buttons.mask = KEY_LOCK; s.step(300); });
  uint64_t boot[FACE_COUNT], ask[FACE_COUNT];
  for (int f = 0; f < FACE_COUNT; f++) { auto s = std::make_unique<Sim>(); s->rig.flash.data["settings"] = std::string("setup_done=0\n") + FACES[f]; s->ui.still = true; s->step(1200); TEST_ASSERT_EQUAL(L_BOOT, s->ui.view.layout); boot[f] = picture(*s); s->step(1500); TEST_ASSERT_EQUAL(L_PICK, s->ui.view.layout); ask[f] = picture(*s); for (int k = 0; k < f; k++) { TEST_ASSERT_TRUE(boot[k] != boot[f]); TEST_ASSERT_TRUE(ask[k] != ask[f]); } }
}
static void wear(Sim& s, uint8_t f) { Cmd c(CMD_SET_SETTINGS); c.settings = s.svc.shared.settings; c.settings.face = f; s.bus.cmds.push(c); s.step(200); }
static void test_face_chosen_elsewhere_shows_at_once() { // also while looking at another one
  auto s = dev(); s->ui.open(P_FACE); s->step(100); s->press(KEY_RIGHT); TEST_ASSERT_EQUAL(FACE_SENTENCE, s->ui.view.pick);
  wear(*s, FACE_EMBER); TEST_ASSERT_EQUAL(FACE_EMBER, s->ui.view.pick); wear(*s, FACE_TRACES); TEST_ASSERT_EQUAL(FACE_TRACES, s->ui.view.pick); s->press(KEY_LEFT); TEST_ASSERT_EQUAL(FACE_SENTENCE, s->ui.view.pick);
}
static void test_os_turning_off() {
  auto s = dev(); s->ui.open(P_OFF); s->step(100); s->press(KEY_A, 400); TEST_ASSERT_EQUAL(P_BYE, s->ui.page()); TEST_ASSERT_FALSE(s->rig.sys.slept); s->press(KEY_B); TEST_ASSERT_EQUAL(P_BYE, s->ui.page()); s->step(1000); TEST_ASSERT_TRUE(s->rig.sys.slept);
  auto t = dev(); t->ui.open(P_OFF); t->step(100); t->press(KEY_A, 200); t->hold(KEY_SOS, 2200); t->step(2000); TEST_ASSERT_TRUE(t->svc.shared.sos); // SOS pressed while it says goodbye, before it is off: it may be too late, but then the button wakes it
  auto u = dev(); u->ui.open(P_OFF); u->step(100); u->press(KEY_A, 200); u->at(0xB7C4, 53.53765, -113.52907, 1, 0, 40, mesh::SOS); u->step(3000); TEST_ASSERT_FALSE(u->rig.sys.slept); TEST_ASSERT_EQUAL(L_SOSFRIEND, u->ui.view.layout); // a friend needs you: stay on
  auto w = dev(); w->hold(KEY_SOS, 2200); w->ui.open(P_BYE); w->step(3000); TEST_ASSERT_FALSE(w->rig.sys.slept);
}
static void test_os_empty_battery() {
  auto s = dev(); s->rig.gauge.soc = 0.4f; s->rig.gauge.volts = 3.2f; s->step(15000); TEST_ASSERT_FALSE(s->rig.sys.slept); s->step(13000); TEST_ASSERT_TRUE(s->rig.sys.slept);
  auto t = dev(); t->rig.gauge.soc = 0.4f; t->rig.gauge.volts = 3.9f; t->step(40000); TEST_ASSERT_FALSE(t->rig.sys.slept); // the gauge says empty, the voltage does not
  auto u = dev(); u->hold(KEY_SOS, 2200); u->rig.gauge.soc = 0.4f; u->rig.gauge.volts = 3.2f; u->step(40000); TEST_ASSERT_FALSE(u->rig.sys.slept); TEST_ASSERT_TRUE(u->svc.shared.sos); // SOS until the very end
}
static void test_os_asks_before_deleting() {
  auto s = dev(); s->ui.open(P_PLACES); s->step(100); s->press(KEY_A); TEST_ASSERT_EQUAL(P_PLACE, s->ui.page()); std::string name = s->ui.view.title; for (int i = 0; i < 3; i++) s->press(KEY_DOWN); s->press(KEY_A); TEST_ASSERT_EQUAL(P_SURE, s->ui.page()); TEST_ASSERT_EQUAL(3, s->ui.vm.n_wp);
  s->press(KEY_B); TEST_ASSERT_EQUAL(P_PLACE, s->ui.page()); TEST_ASSERT_EQUAL(3, s->ui.vm.n_wp); s->press(KEY_A); s->press(KEY_A); TEST_ASSERT_EQUAL(P_PLACES, s->ui.page()); TEST_ASSERT_EQUAL(2, s->ui.vm.n_wp); for (int i = 0; i < 2; i++) TEST_ASSERT_TRUE(name != s->ui.vm.wp[i].name);
}
static void test_os_networks_can_be_forgotten() {
  auto s = dev(); for (const char* n : {"Cabin\tpinecone88", "Van\tnext-exit"}) { Cmd c(CMD_WIFI_ADD); snprintf(c.text, sizeof c.text, "%s", n); s->bus.cmds.push(c); s->step(100); } TEST_ASSERT_EQUAL(3, s->ui.vm.n_nets); TEST_ASSERT_EQUAL_STRING("Van", s->ui.vm.nets[0]);
  Cmd w(CMD_SET_SETTINGS); w.settings = s->svc.shared.settings; w.settings.wifi = true; s->bus.cmds.push(w); TEST_ASSERT_TRUE(s->until([&] { return s->ui.vm.wifi.state == NET_ONLINE; }, 60000)); TEST_ASSERT_EQUAL_STRING("HackerspaceYEG", s->ui.vm.wifi.ssid);
  s->step(6000); s->ui.open(P_NETS); s->step(200); s->press(KEY_DOWN); s->press(KEY_A); TEST_ASSERT_EQUAL(P_SURE, s->ui.page()); s->press(KEY_A); TEST_ASSERT_EQUAL(P_NETS, s->ui.page()); TEST_ASSERT_EQUAL(2, s->ui.vm.n_nets); s->step(6000); TEST_ASSERT_EQUAL(NET_ONLINE, s->ui.vm.wifi.state); TEST_ASSERT_EQUAL_STRING("HackerspaceYEG", s->ui.vm.wifi.ssid); // still on the other one
  TEST_ASSERT_TRUE(s->rig.flash.data["nets"].find("Cabin") == std::string::npos); s->press(KEY_A); s->press(KEY_A); s->step(200); TEST_ASSERT_TRUE(s->ui.vm.wifi.state != NET_ONLINE); TEST_ASSERT_TRUE(s->rig.net.ssid != "HackerspaceYEG"); // forgetting the joined one leaves it
  TEST_ASSERT_EQUAL_STRING("Van\tnext-exit\n", s->rig.flash.data["nets"].c_str()); s->bus.cmds.push(Cmd(CMD_WIFI_FORGET, 0)); s->bus.cmds.push(Cmd(CMD_WIFI_FORGET, 0)); s->bus.cmds.push(Cmd(CMD_WIFI_FORGET, 9)); s->step(300); TEST_ASSERT_EQUAL(0, s->ui.vm.n_nets); TEST_ASSERT_EQUAL(L_SAY, s->ui.view.layout);
}
static void test_os_erase() {
  auto s = dev(); s->ui.open(P_SURE, sure_arg(SURE_ERASE)); s->step(100); s->press(KEY_A); TEST_ASSERT_TRUE(s->rig.flash.data.size() > 2); // A keeps everything
  s->ui.open(P_SURE, sure_arg(SURE_ERASE)); s->step(100); s->press(KEY_DOWN); s->press(KEY_A); TEST_ASSERT_EQUAL(P_BYE, s->ui.page()); s->step(1500); TEST_ASSERT_EQUAL(0, (int)s->rig.flash.data.size()); TEST_ASSERT_EQUAL(1, s->rig.net.restarts); s->step(700000); TEST_ASSERT_EQUAL(0, (int)s->rig.flash.data.size()); // nothing is written back
  auto t = std::make_unique<Sim>(); t->rig.flash.data = s->rig.flash.data; t->step(2500); TEST_ASSERT_EQUAL(P_USE, t->ui.page());
}
static void test_os_update_worked_is_said_once() {
  auto s = std::make_unique<Sim>(); s->used(); s->rig.flash.data["fw"] = "1.9.0"; s->step(3000); TEST_ASSERT_EQUAL(P_UPDATE, s->ui.page()); TEST_ASSERT_TRUE(strstr(s->ui.view.big, " is on")); s->press(KEY_A); TEST_ASSERT_EQUAL(P_HOME, s->ui.page());
  auto t = std::make_unique<Sim>(); t->rig.flash.data = s->rig.flash.data; t->step(3000); TEST_ASSERT_EQUAL(P_HOME, t->ui.page()); auto u = std::make_unique<Sim>(); u->used(); u->step(3000); TEST_ASSERT_EQUAL(P_HOME, u->ui.page()); // a first start is not an update
  auto w = std::make_unique<Sim>(); w->used(); w->rig.flash.data["fw"] = "9.9.9"; w->rig.sys.back = true; w->step(3000); TEST_ASSERT_TRUE(strstr(w->ui.view.big, "Went back"));
}
static void test_os_restart_into_update() {
  auto s = dev("wifi=1\n"); TEST_ASSERT_TRUE(s->until([&] { return s->ui.vm.ota.state == OTA_AVAILABLE; })); s->ui.open(P_UPDATE); s->rig.gauge.soc = 12; s->step(2500); while (s->ui.page() != P_UPDATE) { s->press(KEY_SIDE); s->ui.open(P_UPDATE); s->step(100); } TEST_ASSERT_EQUAL_STRING("Charge it first", s->ui.view.big); s->press(KEY_A); TEST_ASSERT_EQUAL(OTA_AVAILABLE, s->ui.vm.ota.state);
  s->rig.gauge.soc = 80; s->step(2500); s->ui.open(P_UPDATE); s->step(100); s->press(KEY_A); TEST_ASSERT_TRUE(s->until([&] { return s->ui.vm.ota.state == OTA_READY; })); s->press(KEY_A); TEST_ASSERT_EQUAL(P_BYE, s->ui.page()); TEST_ASSERT_EQUAL(0, s->rig.net.restarts); s->step(1500); TEST_ASSERT_EQUAL(1, s->rig.net.restarts);
}
static void test_os_after_a_crash() {
  auto s = dev(); s->hold(KEY_SOS, 2200); TEST_ASSERT_TRUE(s->svc.shared.sos);
  auto t = std::make_unique<Sim>(); t->rig.flash.data = s->rig.flash.data; t->rig.sys.crash = true; t->step(3000); TEST_ASSERT_TRUE(t->svc.shared.sos); TEST_ASSERT_EQUAL(L_SOS, t->ui.view.layout); // SOS goes on
  auto u = std::make_unique<Sim>(); u->rig.flash.data = s->rig.flash.data; u->step(3000); TEST_ASSERT_FALSE(u->svc.shared.sos); TEST_ASSERT_EQUAL(P_HOME, u->ui.page()); // switched on again later: over
  auto w = std::make_unique<Sim>(); w->rig.flash.data = u->rig.flash.data; w->rig.sys.crash = true; w->step(3000); TEST_ASSERT_FALSE(w->svc.shared.sos); TEST_ASSERT_EQUAL(P_CRASHED, w->ui.page()); w->press(KEY_A); TEST_ASSERT_EQUAL(P_HOME, w->ui.page());
}
static void test_os_card_that_takes_no_more() {
  auto s = dev("logging=1\n"); s->rig.storage.full = true; s->ui.open(P_SWEEP); s->step(12000); TEST_ASSERT_TRUE(s->ui.vm.card_stuck); s->press(KEY_SIDE); s->ui.open(P_NOCARD); s->step(100); TEST_ASSERT_EQUAL_STRING("The card takes no more", s->ui.view.big);
  s->rig.storage.full = false; s->ui.open(P_SWEEP); s->step(12000); TEST_ASSERT_FALSE(s->ui.vm.card_stuck);
}
static void test_os_hotspot_that_does_not_start() {
  auto s = dev(); s->rig.net.no_ap = true; s->ui.open(P_SHARE); s->step(100); s->press(KEY_A); TEST_ASSERT_EQUAL_STRING("It did not start", s->ui.view.big); s->rig.net.no_ap = false; s->press(KEY_A); TEST_ASSERT_EQUAL(L_QR, s->ui.view.layout);
}
static void run_os() {
  RUN_TEST(test_every_screen_in_every_face); RUN_TEST(test_face_chosen_elsewhere_shows_at_once); RUN_TEST(test_os_turning_off); RUN_TEST(test_os_empty_battery); RUN_TEST(test_os_asks_before_deleting); RUN_TEST(test_os_networks_can_be_forgotten); RUN_TEST(test_os_erase);
  RUN_TEST(test_os_update_worked_is_said_once); RUN_TEST(test_os_restart_into_update); RUN_TEST(test_os_after_a_crash); RUN_TEST(test_os_card_that_takes_no_more); RUN_TEST(test_os_hotspot_that_does_not_start);
}
