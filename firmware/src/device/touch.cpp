// Capacitive touch. The panel carries a CST820 (0x15); FT3168 (0x38) shares the
// register layout, so both are probed. VERIFY axes during bring-up (step 4b).
#include "display.h"
#include "i2c_dev.h"
#include "board.h"
namespace dev {
static uint8_t addr = 0;
bool touch_begin() { if (present(0x15)) addr = 0x15; else if (present(0x38)) addr = 0x38; return addr != 0; }
bool touch_read(int& x, int& y) { // polled, so a lifted finger is never missed (TP_INT is only a hint)
  uint8_t r[5]; if (!addr || !rd(addr, 0x02, r, 5) || !(r[0] & 0x0F)) return false;
  int a = ((r[1] & 0x0F) << 8) | r[2], b = ((r[3] & 0x0F) << 8) | r[4]; if (a >= SS_LCD_W || b >= SS_LCD_H) return false;
  x = a; y = b; return true;
}
}
