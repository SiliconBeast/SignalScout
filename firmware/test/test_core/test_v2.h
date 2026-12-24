// SignalOS 2: mesh answers and retries, SOS without GPS, storage inside the device.
static void test_mesh_restart_gets_new_numbers() { // a friend who switched off and on again must still be heard
  mesh::Node b(2, 6); uint8_t raw[mesh::MAX_PACKET];
  { mesh::Node a(1, 1111); size_t n = make_text(a, "before", raw); TEST_ASSERT_TRUE(b.on_receive(raw, n, 0).deliver); }
  { mesh::Node a(1, 2222); size_t n = make_text(a, "after", raw); TEST_ASSERT_TRUE(b.on_receive(raw, n, 50).deliver); }
}
static void test_mesh_repeat_is_relayed_and_recognised() {
  mesh::Node a(1, 5), relay(2, 6); uint8_t raw[mesh::MAX_PACKET]; mesh::Packet p1, p2;
  uint16_t id = a.originate(mesh::TEXT, (const uint8_t*)"hi", 2, 0, 3); size_t n = a.next_tx(0, raw, sizeof raw);
  TEST_ASSERT_TRUE(mesh::decode(raw, n, p1)); TEST_ASSERT_TRUE(relay.on_receive(raw, n, 0).forwarded);
  TEST_ASSERT_TRUE(a.repeat(id, 1, mesh::TEXT, (const uint8_t*)"hi", 2, 100, 3)); n = a.next_tx(100, raw, sizeof raw);
  TEST_ASSERT_TRUE(mesh::decode(raw, n, p2)); TEST_ASSERT_TRUE(relay.on_receive(raw, n, 100).forwarded);
  TEST_ASSERT_NOT_EQUAL(p1.id, p2.id); TEST_ASSERT_EQUAL(mesh::base_id(p1.id), mesh::base_id(p2.id));
}
static void test_mesh_ack_goes_back() {
  mesh::Node a(1, 5), b(2, 6); uint8_t raw[mesh::MAX_PACKET];
  uint16_t id = a.originate(mesh::TEXT, (const uint8_t*)"hi", 2, 0); size_t n = a.next_tx(0, raw, sizeof raw);
  mesh::RxResult r = b.on_receive(raw, n, 0); b.acknowledge(r.pkt, false, 0);
  uint32_t t = 0; mesh::Ack k{}; bool got = false;
  for (; t < 4000 && !got; t += 10) { n = b.next_tx(t, raw, sizeof raw); if (!n) continue; mesh::RxResult q = a.on_receive(raw, n, t); if (q.pkt.type == mesh::ACK) got = q.deliver && mesh::unpack(q.pkt.payload, q.pkt.len, k); }
  TEST_ASSERT_TRUE(got); TEST_ASSERT_EQUAL(mesh::base_id(id), k.id); TEST_ASSERT_EQUAL(mesh::TEXT, k.type); TEST_ASSERT_EQUAL(0, k.person);
}
static void test_mesh_position_age_and_old_form() {
  mesh::Position p{535268700, -1135292100, 64, mesh::FIX_LAST, 32}, q; uint8_t b[12];
  TEST_ASSERT_EQUAL(12, mesh::pack(p, b)); TEST_ASSERT_TRUE(mesh::unpack(b, 12, q)); TEST_ASSERT_EQUAL(32, q.age_min); TEST_ASSERT_EQUAL(mesh::FIX_LAST, q.fix);
  b[9] = 1; TEST_ASSERT_TRUE(mesh::unpack(b, 10, q)); TEST_ASSERT_EQUAL(0, q.age_min);  // firmware 1.1, live
  b[9] = 0; TEST_ASSERT_TRUE(mesh::unpack(b, 10, q)); TEST_ASSERT_EQUAL(mesh::AGE_UNKNOWN, q.age_min);
}

// ---- services. The mock radio's friend answers by itself unless told not to.
static int texts(const std::vector<Event>& v, bool mine) { int n = 0; for (auto& e : v) n += e.type == EV_MSG && e.u.msg.kind == mesh::TEXT && e.u.msg.mine == mine; return n; }
static const Event* sent_state(const std::vector<Event>& v, uint8_t st) { for (auto& e : v) if (e.type == EV_SENT && e.u.sent.state == st) return &e; return nullptr; }
static void quiet(Sys& s) { s.rig.lora.peer = false; s.rig.lora.answer = false; }
static mesh::Packet last_of(Sys& s, uint8_t type) { mesh::Packet p, r; r.type = 0; for (auto& raw : s.rig.lora.sent) if (mesh::decode(raw.data(), raw.size(), p) && p.type == type) r = p; return r; }
static int count_of(Sys& s, uint8_t type) { mesh::Packet p; int n = 0; for (auto& raw : s.rig.lora.sent) n += mesh::decode(raw.data(), raw.size(), p) && p.src == 0x51A7 && p.type == type; return n; }

static void test_svc_text_delivered() {
  Sys s; s.rig.lora.peer = false; s.run(300); s.drain();
  Cmd c(CMD_SEND_TEXT, 0xB7C4); snprintf(c.text, sizeof c.text, "OK"); s.bus.cmds.push(c); s.run(5000); auto ev = s.drain();
  const Event* d = sent_state(ev, SENT_OK); TEST_ASSERT_NOT_NULL(d); TEST_ASSERT_EQUAL_HEX16(0xB7C4, d->u.sent.by); TEST_ASSERT_EQUAL(1, count_of(s, mesh::TEXT));
  TEST_ASSERT_EQUAL(1, texts(ev, true));
}
static void test_svc_text_no_answer_after_three_tries() {
  Sys s; quiet(s); s.run(300); s.drain();
  Cmd c(CMD_SEND_TEXT, 0xB7C4); snprintf(c.text, sizeof c.text, "OK"); s.bus.cmds.push(c); s.run(20000); auto ev = s.drain();
  TEST_ASSERT_NULL(sent_state(ev, SENT_NO_ANSWER)); s.run(12000); ev = s.drain();
  TEST_ASSERT_NOT_NULL(sent_state(ev, SENT_NO_ANSWER)); TEST_ASSERT_EQUAL(3, count_of(s, mesh::TEXT));
}
static void test_svc_repeated_text_shown_once_but_answered_twice() {
  Sys s; quiet(s); s.run(300); s.drain(); mesh::Node f(0xB7C4, 77); uint8_t raw[mesh::MAX_PACKET];
  uint16_t id = f.originate(mesh::TEXT, (const uint8_t*)"Camp", 4, 0); size_t n = f.next_tx(0, raw, sizeof raw); s.rig.lora.inject(raw, n); s.run(4000);
  f.repeat(id, 1, mesh::TEXT, (const uint8_t*)"Camp", 4, 0); n = f.next_tx(0, raw, sizeof raw); s.rig.lora.inject(raw, n); s.run(4000);
  TEST_ASSERT_EQUAL(1, texts(s.drain(), false)); TEST_ASSERT_EQUAL(2, count_of(s, mesh::ACK));
}
static void test_svc_sos_sends_last_known_place() {
  Sys s; quiet(s); s.run(12000); TEST_ASSERT_EQUAL(1, s.svc.shared.fix);
  s.rig.gnss.silent = true; s.run(8000); TEST_ASSERT_EQUAL(0, s.svc.shared.fix); s.run(120000);
  s.bus.cmds.push(Cmd(CMD_SOS, 1)); s.run(500);
  mesh::Position p; mesh::Packet k = last_of(s, mesh::SOS); TEST_ASSERT_EQUAL(mesh::SOS, k.type); TEST_ASSERT_TRUE(mesh::unpack(k.payload, k.len, p));
  TEST_ASSERT_EQUAL(mesh::FIX_LAST, p.fix); TEST_ASSERT_INT_WITHIN(1, 2, p.age_min); TEST_ASSERT_INT_WITHIN(30000, 535268700, p.lat_e7);
}
static void test_svc_friend_sos_without_gps_still_shows_place() {
  Sys s; quiet(s); s.run(300); s.drain(); mesh::Node f(0xB7C4, 77); uint8_t raw[mesh::MAX_PACKET], b[12];
  mesh::Position p{535300000, -1135200000, 40, mesh::FIX_LAST, 25}; mesh::pack(p, b);
  f.originate(mesh::SOS, b, 12, 0); size_t n = f.next_tx(0, raw, sizeof raw); s.rig.lora.inject(raw, n); s.run(1500); auto ev = s.drain(); bool ok = false;
  for (auto& e : ev) if (e.type == EV_MSG && e.u.msg.sos) ok = e.u.msg.has_pos && !e.u.msg.live && e.u.msg.age_min == 25;
  TEST_ASSERT_TRUE(ok); TEST_ASSERT_EQUAL(1, count_of(s, mesh::ACK));
  s.bus.cmds.push(Cmd(CMD_COMING, 0xB7C4)); s.run(1500); mesh::Ack a; mesh::Packet k = last_of(s, mesh::ACK); TEST_ASSERT_TRUE(mesh::unpack(k.payload, k.len, a)); TEST_ASSERT_EQUAL(1, a.person);
}
static void test_svc_sos_heard_and_mute() {
  Sys s; s.rig.lora.peer = false; s.run(300); s.drain(); s.bus.cmds.push(Cmd(CMD_SOS, 1)); s.run(3000); auto ev = s.drain(); bool heard = false;
  for (auto& e : ev) if (e.type == EV_SENT && e.u.sent.kind == mesh::SOS && e.u.sent.state == SENT_OK) heard = e.u.sent.by == 0xB7C4;
  TEST_ASSERT_TRUE(heard); TEST_ASSERT_TRUE(s.rig.siren.on);
  s.bus.cmds.push(Cmd(CMD_SIREN_MUTE, 1)); s.run(1000); TEST_ASSERT_FALSE(s.rig.siren.on); TEST_ASSERT_TRUE(s.svc.shared.sos);
}
static void test_svc_mesh_off_and_sos_turns_it_on() {
  Sys s; quiet(s); s.run(300); Cmd c(CMD_SET_SETTINGS); c.settings = s.svc.shared.settings; c.settings.mesh = false; s.bus.cmds.push(c); s.run(300);
  TEST_ASSERT_TRUE(s.rig.lora.asleep); size_t n = s.rig.lora.sent.size(); s.run(5000); TEST_ASSERT_EQUAL(n, s.rig.lora.sent.size());
  s.bus.cmds.push(Cmd(CMD_SOS, 1)); s.run(500); TEST_ASSERT_FALSE(s.rig.lora.asleep); TEST_ASSERT_EQUAL(mesh::SOS, last_of(s, mesh::SOS).type); TEST_ASSERT_TRUE(s.svc.shared.settings.mesh);
}
static void test_svc_radio_recovers() { // the radio did not answer at start: SOS keeps trying
  Sys s; quiet(s); s.rig.lora.fail = true; s.run(300); s.bus.cmds.push(Cmd(CMD_SOS, 1)); s.run(1000); TEST_ASSERT_EQUAL(0, s.rig.lora.sent.size());
  s.rig.lora.fail = false; s.run(6000); TEST_ASSERT_EQUAL(mesh::SOS, last_of(s, mesh::SOS).type);
}
static void test_svc_ask_send_position_and_names() {
  Sys s; s.rig.lora.peer = false; s.run(12000); s.drain();
  s.bus.cmds.push(Cmd(CMD_SEND_POS, 0xFFFF)); s.run(3000); mesh::Position p; mesh::Packet k = last_of(s, mesh::POSITION); TEST_ASSERT_TRUE(mesh::unpack(k.payload, k.len, p)); TEST_ASSERT_EQUAL(mesh::FIX_LIVE, p.fix);
  s.bus.cmds.push(Cmd(CMD_ASK_POS, 0xB7C4)); s.run(3000); TEST_ASSERT_EQUAL_HEX16(0xB7C4, last_of(s, mesh::ASK_POS).dst);
  auto ev = s.drain(); bool pos = false, name = false; for (auto& e : ev) { if (e.type == EV_MSG && e.u.msg.kind == mesh::POSITION && !e.u.msg.mine) pos = true; }
  TEST_ASSERT_TRUE(pos);
  s.rig.lora.say_hello("Sam"); s.run(3000); ev = s.drain(); for (auto& e : ev) if (e.type == EV_NAME && e.u.name.id == 0xB7C4) name = !strcmp(e.u.name.name, "Sam");
  TEST_ASSERT_TRUE(name); Sys t; t.rig.flash.data = s.rig.flash.data; t.run(300); ev = t.drain(); name = false; for (auto& e : ev) if (e.type == EV_NAME) name = true; TEST_ASSERT_TRUE(name);
}
static void test_svc_kept_inside_without_card() {
  Sys s; quiet(s); s.rig.storage.present = false; s.run(12000);
  Cmd w(CMD_WP_SAVE); snprintf(w.text, sizeof w.text, "Truck"); s.bus.cmds.push(w);
  Cmd c(CMD_SET_SETTINGS); c.settings = s.svc.shared.settings; c.settings.brightness = 40; snprintf(c.settings.name, sizeof c.settings.name, "Suvir"); s.bus.cmds.push(c); s.run(300);
  Sys t; t.rig.storage.present = false; t.rig.flash.data = s.rig.flash.data; t.run(300); auto ev = t.drain();
  TEST_ASSERT_EQUAL(40, t.svc.shared.settings.brightness); TEST_ASSERT_EQUAL_STRING("Suvir", t.svc.shared.settings.name);
  int n = 0; for (auto& e : ev) if (e.type == EV_WP_ITEM) { n++; TEST_ASSERT_EQUAL_STRING("Truck", e.u.wp.name); } TEST_ASSERT_EQUAL(1, n);
  TEST_ASSERT_TRUE(t.svc.shared.have_pos); // last place survives switching off
}
static void test_svc_card_import_once_and_damaged_files() {
  Sys s; quiet(s); s.rig.storage.files["/waypoints.csv"] = "Truck,53.53,-113.52\nbroken line\n,,\nCamp,99.0,-113.5\n"; s.rig.storage.files["/settings.txt"] = "brightness=35\nprofile=1\nhello\n=5\n"; s.run(300); auto ev = s.drain();
  TEST_ASSERT_EQUAL(1, s.count(ev, EV_WP_ITEM)); TEST_ASSERT_EQUAL(35, s.svc.shared.settings.brightness);
  s.bus.cmds.push(Cmd(CMD_WP_DELETE, 0)); s.run(300); Sys t; t.rig.storage.files = s.rig.storage.files; t.rig.flash.data = s.rig.flash.data; t.run(300); ev = t.drain();
  TEST_ASSERT_EQUAL(0, t.count(ev, EV_WP_ITEM)); // deleted stays deleted, the card does not bring it back
}
static void test_svc_place_names() {
  Sys s; quiet(s); s.run(12000); s.drain();
  s.bus.cmds.push(Cmd(CMD_WP_SAVE)); s.run(100); Cmd r(CMD_WP_RENAME, 0); snprintf(r.text, sizeof r.text, "Truck"); s.bus.cmds.push(r); s.run(100);
  s.bus.cmds.push(Cmd(CMD_WP_SAVE)); s.run(100); r.a = 1; s.bus.cmds.push(r); s.run(100); auto ev = s.drain(); // the truck moved: one truck, not two
  int last = 0; for (size_t i = 0; i < ev.size(); i++) if (ev[i].type == EV_WP_BEGIN) last = (int)i; int n = 0; for (size_t i = (size_t)last; i < ev.size(); i++) n += ev[i].type == EV_WP_ITEM; TEST_ASSERT_EQUAL(1, n);
  Cmd w(CMD_WP_SAVE); snprintf(w.text, sizeof w.text, "Water"); s.bus.cmds.push(w); s.bus.cmds.push(w); s.run(200); ev = s.drain(); bool two = false; for (auto& e : ev) if (e.type == EV_WP_ITEM && !strcmp(e.u.wp.name, "Water 2")) two = true; TEST_ASSERT_TRUE(two);
}
static void test_svc_find_one_device() {
  Sys s; quiet(s); s.run(300); Cmd c(CMD_FIND, 2); uint8_t a[6] = {0xD2, 0x5F, 74, 0x9A, 0x22, 0xC2}; memcpy(c.text, a, 6); s.bus.cmds.push(Cmd(CMD_SET_MODE, MODE_FIND)); s.bus.cmds.push(c); s.run(8000); auto ev = s.drain(); int n = 0;
  for (auto& e : ev) if (e.type == EV_FIND && e.u.find.seen) { n++; TEST_ASSERT_INT_WITHIN(12, -71, e.u.find.rssi); } TEST_ASSERT_GREATER_THAN(5, n);
}
static void test_svc_new_bluetooth_device() {
  Sys s; quiet(s); s.bus.cmds.push(Cmd(CMD_SET_MODE, MODE_FIELD)); s.run(9000); auto ev = s.drain(); for (auto& e : ev) if (e.type == EV_BLE_DEV) TEST_ASSERT_FALSE(e.u.ble.fresh); // the first look is the starting point
  s.rig.ble.extra = true; s.run(9000); ev = s.drain(); int n = 0; for (auto& e : ev) if (e.type == EV_BLE_DEV && e.u.ble.fresh) { n++; TEST_ASSERT_EQUAL_STRING("Tag", e.u.ble.name); } TEST_ASSERT_GREATER_THAN(0, n);
}
static void test_svc_save_power_and_level_zero() {
  Sys s; quiet(s); s.run(300); Cmd c(CMD_SET_SETTINGS); c.settings = s.svc.shared.settings; c.settings.saver = true; s.bus.cmds.push(c); s.run(300); TEST_ASSERT_EQUAL(30, s.rig.backlight.pct);
  s.rig.charger.usb = true; s.run(2500); TEST_ASSERT_FALSE(s.svc.shared.settings.saver); TEST_ASSERT_EQUAL(70, s.rig.backlight.pct);
  s.bus.cmds.push(Cmd(CMD_SET_MODE, MODE_LEVEL)); s.run(2000); s.bus.cmds.push(Cmd(CMD_LEVEL_ZERO)); s.run(500); auto ev = s.drain(); float p = 9; for (auto& e : ev) if (e.type == EV_TILT) p = e.u.tilt.pitch; TEST_ASSERT_FLOAT_WITHIN(0.1f, 0, p);
}
static void run_v2() {
  RUN_TEST(test_mesh_restart_gets_new_numbers); RUN_TEST(test_mesh_repeat_is_relayed_and_recognised); RUN_TEST(test_mesh_ack_goes_back); RUN_TEST(test_mesh_position_age_and_old_form);
  RUN_TEST(test_svc_text_delivered); RUN_TEST(test_svc_text_no_answer_after_three_tries); RUN_TEST(test_svc_repeated_text_shown_once_but_answered_twice);
  RUN_TEST(test_svc_sos_sends_last_known_place); RUN_TEST(test_svc_friend_sos_without_gps_still_shows_place); RUN_TEST(test_svc_sos_heard_and_mute);
  RUN_TEST(test_svc_mesh_off_and_sos_turns_it_on); RUN_TEST(test_svc_radio_recovers); RUN_TEST(test_svc_ask_send_position_and_names);
  RUN_TEST(test_svc_kept_inside_without_card); RUN_TEST(test_svc_card_import_once_and_damaged_files); RUN_TEST(test_svc_place_names);
  RUN_TEST(test_svc_find_one_device); RUN_TEST(test_svc_new_bluetooth_device); RUN_TEST(test_svc_save_power_and_level_zero);
}
static void test_svc_no_storm_before_the_height_is_known() { // 934 hPa is normal at 668 m
  Sys s; quiet(s); s.rig.gnss.silent = true; for (uint32_t t = 0; t <= 2 * 3600; t += 600) s.svc.house.plog.add(t, 934); s.rig.clk.ms = 2 * 3600 * 1000 + 700000; s.run(61000);
  Weather w{}; for (auto& e : s.drain()) if (e.type == EV_WEATHER) w = e.u.wx; TEST_ASSERT_NOT_EQUAL(wx::UNKNOWN, w.cond); TEST_ASSERT_NOT_EQUAL(wx::STORM, w.cond); TEST_ASSERT_NOT_EQUAL(wx::RAIN, w.cond);
  s.rig.gnss.silent = false; s.run(75000); for (auto& e : s.drain()) if (e.type == EV_WEATHER) w = e.u.wx; TEST_ASSERT_FLOAT_WITHIN(12, 1010, w.hpa); TEST_ASSERT_EQUAL(wx::UNKNOWN, w.cond); // starts over, no false jump
}
static void test_svc_sweep_waits_for_something_to_compare() {
  Sys s; quiet(s); s.rig.sled.floor = -64; s.bus.cmds.push(Cmd(CMD_SET_MODE, MODE_SWEEP)); s.run(1500); int n = 0; for (auto& e : s.drain()) if (e.type == EV_RF) { n++; TEST_ASSERT_EQUAL(corr::QUIET, e.u.rf.state); } TEST_ASSERT_GREATER_THAN(5, n);
}
static void run_v2b() { RUN_TEST(test_svc_no_storm_before_the_height_is_known); RUN_TEST(test_svc_sweep_waits_for_something_to_compare); }
static void test_svc_long_wifi_password_is_kept() {
  Sys s; quiet(s); s.run(300); Cmd c(CMD_WIFI_ADD); std::string p(63, 'x'); snprintf(c.text, sizeof c.text, "%s\t%s", "A network name of 32 characters!", p.c_str()); s.bus.cmds.push(c); s.run(200); TEST_ASSERT_NOT_NULL(strstr(s.rig.flash.data["nets"].c_str(), p.c_str()));
}
