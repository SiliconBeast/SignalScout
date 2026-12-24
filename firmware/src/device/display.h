// CO5300 AMOLED over QSPI (ESP-IDF spi_master) and the capacitive touch controller.
#pragma once
#include <stdint.h>
#include "gfx.h"
namespace dev {
bool display_begin();
ss::gfx::IDisplay& panel();      // where the renderer sends its pixels (UI task only)
void display_brightness(uint8_t pct); // 0 = display off; safe from any task
void display_poll();             // UI task: applies brightness changes between bands
void display_sleep();
bool touch_begin();
bool touch_read(int& x, int& y); // true while a finger is down
}
