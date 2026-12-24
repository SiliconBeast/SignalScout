#include "display.h"
#include <Arduino.h>
#include <driver/spi_master.h>
#include <esp_heap_caps.h>
#include <string.h>
#include "pins.h"
#include "board.h"

namespace dev {

static spi_device_handle_t spi;
static bool on = false;
// Two buffers in internal RAM: the renderer fills one while DMA sends the other.
static const size_t LINES = 40;
static const size_t CHUNK = (size_t)SS_LCD_W * LINES * 2; // one band = one SPI transaction
static uint8_t* bufs[2] = {nullptr, nullptr}; static int next_buf = 0;
static volatile bool dma_busy = false;
static volatile int16_t want_level = -1; // brightness requested by other tasks, applied between bands
static spi_transaction_t px_trans;
static void IRAM_ATTR on_dma_done(spi_transaction_t* t) { if (t == &px_trans) dma_busy = false; }

// QSPI framing used by CO5300 / SH8601 class drivers:
//   register write: opcode 0x02, 24-bit address 0x00:CMD:0x00, parameters on one data line
//   pixel write:    opcode 0x32, 24-bit address 0x00:0x2C:0x00 (0x3C to continue), pixels on four lines
static void cmd(uint8_t c, const uint8_t* p = nullptr, size_t n = 0) {
  spi_transaction_t t; memset(&t, 0, sizeof t);
  t.cmd = 0x02; t.addr = (uint32_t)c << 8; t.length = n * 8; t.tx_buffer = n ? p : nullptr;
  spi_device_polling_transmit(spi, &t);
}
static void cmd1(uint8_t c, uint8_t v) { cmd(c, &v, 1); }
static void window(int x1, int y1, int x2, int y2) {
  x1 += SS_LCD_COL_OFFSET; x2 += SS_LCD_COL_OFFSET; y1 += SS_LCD_ROW_OFFSET; y2 += SS_LCD_ROW_OFFSET;
  const uint8_t cx[4] = {(uint8_t)(x1 >> 8), (uint8_t)x1, (uint8_t)(x2 >> 8), (uint8_t)x2};
  const uint8_t cy[4] = {(uint8_t)(y1 >> 8), (uint8_t)y1, (uint8_t)(y2 >> 8), (uint8_t)y2};
  cmd(0x2A, cx, 4); cmd(0x2B, cy, 4);
}
static void wait_dma() { // the queued band has to be collected before the next command
  spi_transaction_t* r;
  if (!px_trans.length) return;
  spi_device_get_trans_result(spi, &r, pdMS_TO_TICKS(100)); px_trans.length = 0; dma_busy = false;
}
struct Panel : ss::gfx::IDisplay {
  void push(const ss::gfx::Rect& r, const uint16_t* px) override {
    if (!bufs[0]) return; // no panel: the rest of the device still works
    // the renderer already aligns to even windows, as the CO5300 needs
    uint8_t* b = bufs[next_buf]; if (bufs[1]) next_buf ^= 1; else wait_dma();
    size_t n = (size_t)r.w * (size_t)r.h; uint16_t* o = (uint16_t*)b; for (size_t i = 0; i < n; i++) o[i] = __builtin_bswap16(px[i]); // the panel is big-endian
    wait_dma(); window(r.x, r.y, r.x + r.w - 1, r.y + r.h - 1);
    memset(&px_trans, 0, sizeof px_trans); px_trans.flags = SPI_TRANS_MODE_QIO; px_trans.cmd = 0x32; px_trans.addr = 0x002C00; px_trans.length = n * 16; px_trans.tx_buffer = b; dma_busy = true;
    if (spi_device_queue_trans(spi, &px_trans, portMAX_DELAY) != ESP_OK) { px_trans.length = 0; dma_busy = false; }
  }
};
static Panel panel_;
ss::gfx::IDisplay& panel() { return panel_; }

bool display_begin() {
  pinMode(PIN_DISP_RESET, OUTPUT);
  digitalWrite(PIN_DISP_RESET, HIGH); delay(10); digitalWrite(PIN_DISP_RESET, LOW); delay(20); digitalWrite(PIN_DISP_RESET, HIGH); delay(120);

  spi_bus_config_t bus; memset(&bus, 0, sizeof bus);
  bus.data0_io_num = PIN_LCD_D0; bus.data1_io_num = PIN_LCD_D1; bus.data2_io_num = PIN_LCD_D2; bus.data3_io_num = PIN_LCD_D3;
  bus.sclk_io_num = PIN_LCD_SCK; bus.max_transfer_sz = (int)CHUNK + 8; bus.flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_QUAD;
  if (spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
  spi_device_interface_config_t dc; memset(&dc, 0, sizeof dc);
  dc.command_bits = 8; dc.address_bits = 24; dc.mode = 0; dc.clock_speed_hz = SS_LCD_SPI_HZ; dc.spics_io_num = PIN_LCD_CS;
  dc.flags = SPI_DEVICE_HALFDUPLEX; dc.queue_size = 2; dc.post_cb = on_dma_done;
  if (spi_bus_add_device(SPI3_HOST, &dc, &spi) != ESP_OK) return false;

  cmd(0x11); delay(120);          // sleep out
  cmd1(0xFE, 0x00);               // user command page
  cmd1(0xC4, 0x80);               // QSPI interface control
  cmd1(0x3A, 0x55);               // 16 bits per pixel
  cmd1(0x35, 0x00);               // tearing-effect output on (DISP_TE)
  cmd1(0x53, 0x20);               // brightness control on
  cmd1(0x63, 0xFF);               // high-brightness-mode level
  cmd1(0x51, 0x00);               // start dark, HouseSvc sets the real level
  cmd(0x29); delay(20);           // display on
  on = true;

  bufs[0] = (uint8_t*)heap_caps_malloc(CHUNK, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  bufs[1] = (uint8_t*)heap_caps_malloc(CHUNK, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL); // may fail: then one buffer is used
  return bufs[0] != nullptr;
}
static void apply_brightness(uint8_t pct) {
  if (pct == 0) { if (on) { cmd(0x28); on = false; } return; }
  if (!on) { cmd(0x29); on = true; }
  cmd1(0x51, (uint8_t)(20 + (uint32_t)pct * 235 / 100));
}
void display_brightness(uint8_t pct) { want_level = pct; } // any task; applied by display_poll() on the UI task
void display_poll() {
  if (!spi || want_level < 0 || dma_busy) return;
  wait_dma(); int16_t v = want_level; want_level = -1; apply_brightness((uint8_t)v);
}
void display_sleep() { if (!spi) return; wait_dma(); cmd(0x28); cmd(0x10); on = false; delay(5); }
}
