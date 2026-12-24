// QR code, one size only: version 3, level L, up to 53 bytes. Enough for a Wi-Fi join code.
#pragma once
#include <stdint.h>
namespace ss { namespace gfx {
static const int QR_N = 29;
bool qr_make(const char* text, uint32_t rows[QR_N]); // bit x of rows[y] = dark; false if the text is too long
}}
