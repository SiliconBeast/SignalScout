// Board-level constants that are not pins (pins: include/pins.h, generated).
#pragma once
// TOQ206XVT-01 2.06" AMOLED. Resolution and driver IC are taken from the
// vendor listing for this panel family (CO5300, 368 x 448, QSPI). VERIFY
// against the panel datasheet during bring-up (docs/BRINGUP.md step 4).
#define SS_LCD_W 368
#define SS_LCD_H 448
#define SS_FW_VERSION "2.0.0"
#define SS_FW_VERSION_BCD 0x0200
// CO5300 RAM is 480 columns wide; the 368-column glass starts at column 22.
#define SS_LCD_COL_OFFSET 16 // VERIFY at first power-on: a wrong value shifts the picture sideways
#define SS_LCD_ROW_OFFSET 0
#define SS_LCD_SPI_HZ 40000000
// u-blox M10 factory default UART baud rate.
#define SS_GNSS_BAUD 9600
#define SS_SLED_BAUD 115200
