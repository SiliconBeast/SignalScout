// Signal Scout base firmware (ESP32-S3). One FreeRTOS task per service; the
// Arduino loop task is the UI task. Tasks only meet at the message bus.
#include <Arduino.h>
#include "board.h"
#include "services.h"
#include "ui.h"
#include "hal_device.h"
#include "display.h"
#include "net_device.h"

using namespace ss;

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

static Bus* bus;
static Hal hal;
static Services* svc;
static os::Ui* gui;

template <class F> static void every(uint32_t period_ms, F f) {
  TickType_t last = xTaskGetTickCount();
  for (;;) { f((uint32_t)millis()); vTaskDelayUntil(&last, pdMS_TO_TICKS(period_ms)); }
}
static void t_control(void*) { every(20, [](uint32_t now) { svc->route(now); svc->store.tick(now); svc->house.tick(now); }); }
static void t_input(void*) { every(10, [](uint32_t now) { svc->input.tick(now); }); }
static void t_scan(void*) { every(50, [](uint32_t now) { svc->scan.tick(now); }); }
static void t_sweep(void*) { every(10, [](uint32_t now) { svc->sweep.tick(now); }); }
static void t_gnss(void*) { every(50, [](uint32_t now) { svc->gnss.tick(now); }); }
static void t_mesh(void*) { every(10, [](uint32_t now) { svc->mesh.tick(now); }); }
static void t_net(void*) { every(50, [](uint32_t now) { svc->net.tick(now); }); }   // HTTPS calls block here only
static void t_web(void*) { every(5, [](uint32_t) { dev::net_poll(); }); }

void setup() {
  Serial.begin(115200);
  uint32_t faults = dev::hal_begin(hal);
  Serial.printf("SignalOS %s  boot faults: 0x%02lX\n", SS_FW_VERSION, (unsigned long)faults);
  dev::ota_boot_check((hal.buttons->read() & KEY_B) != 0); // B held at power-on: previous firmware

  bus = new Bus();
  svc = new Services(*bus, hal);
  dev::net_attach(bus, &svc->shared, hal.flash);
  gui = new os::Ui(*bus, dev::panel());

  // Core 0 also runs the Wi-Fi/BLE stacks; the UI stays alone on core 1.
  xTaskCreatePinnedToCore(t_control, "control", 8192, nullptr, 3, nullptr, 0);
  xTaskCreatePinnedToCore(t_input, "input", 4096, nullptr, 4, nullptr, 0);
  xTaskCreatePinnedToCore(t_scan, "scan", 8192, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(t_sweep, "sweep", 4096, nullptr, 3, nullptr, 0);
  xTaskCreatePinnedToCore(t_gnss, "gnss", 4096, nullptr, 2, nullptr, 0);
  xTaskCreatePinnedToCore(t_mesh, "mesh", 8192, nullptr, 2, nullptr, 0);
  xTaskCreatePinnedToCore(t_net, "net", 12288, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(t_web, "web", 8192, nullptr, 1, nullptr, 0);
}

void loop() {
  static bool marked = false, down = false; static int x = 0, y = 0; static uint32_t t_touch = 0;
  uint32_t now = millis();
  if (now - t_touch >= 12) { t_touch = now; bool d = dev::touch_read(x, y); if (d || down) gui->touch(x, y, d, now); down = d; }
  gui->tick(now);
  dev::display_poll();
  // Self-test passed if the UI has run for 30 s: keep this firmware (cancels the automatic rollback).
  if (!marked && now > 30000) { marked = true; dev::ota_mark_good(); }
  delay(4);
}
