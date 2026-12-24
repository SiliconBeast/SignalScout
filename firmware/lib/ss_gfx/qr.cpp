#include "qr.h"
#include <string.h>
namespace ss { namespace gfx {
static uint8_t mul(uint8_t a, uint8_t b) { int r = 0; for (int i = 7; i >= 0; i--) { r = (r << 1) ^ ((r >> 7) * 0x11D); r ^= ((b >> i) & 1) * a; } return (uint8_t)r; } // GF(256)
struct Grid { uint32_t dark[QR_N], fixed[QR_N];
  void set(int x, int y, bool d) { if (x < 0 || y < 0 || x >= QR_N || y >= QR_N) return; fixed[y] |= 1u << x; if (d) dark[y] |= 1u << x; else dark[y] &= ~(1u << x); } };
static bool masked(int m, int x, int y) {
  switch (m) { case 0: return (x + y) % 2 == 0; case 1: return y % 2 == 0; case 2: return x % 3 == 0; case 3: return (x + y) % 3 == 0; case 4: return (x / 3 + y / 2) % 2 == 0; case 5: return x * y % 2 + x * y % 3 == 0; case 6: return (x * y % 2 + x * y % 3) % 2 == 0; default: return ((x + y) % 2 + x * y % 3) % 2 == 0; }
}
static int penalty(const uint32_t* r) { // long runs and 2 x 2 blocks make a code hard to read
  auto at = [&](int x, int y) { return (r[y] >> x) & 1; }; int p = 0;
  for (int k = 0; k < 2; k++) for (int a = 0; a < QR_N; a++) { int run = 1; for (int b = 1; b < QR_N; b++) { bool same = k ? at(a, b) == at(a, b - 1) : at(b, a) == at(b - 1, a); if (same) { if (++run == 5) p += 3; else if (run > 5) p++; } else run = 1; } }
  for (int y = 1; y < QR_N; y++) for (int x = 1; x < QR_N; x++) if (at(x, y) == at(x - 1, y) && at(x, y) == at(x, y - 1) && at(x, y) == at(x - 1, y - 1)) p += 3;
  return p;
}
static void format(Grid& g, int m) {
  int d = (1 << 3) | m, r = d; for (int i = 0; i < 10; i++) r = (r << 1) ^ ((r >> 9) * 0x537); int b = ((d << 10) | r) ^ 0x5412; auto bit = [&](int i) { return ((b >> i) & 1) != 0; };
  for (int i = 0; i <= 5; i++) g.set(8, i, bit(i));
  g.set(8, 7, bit(6)); g.set(8, 8, bit(7)); g.set(7, 8, bit(8)); for (int i = 9; i < 15; i++) g.set(14 - i, 8, bit(i));
  for (int i = 0; i < 8; i++) g.set(QR_N - 1 - i, 8, bit(i));
  for (int i = 8; i < 15; i++) g.set(8, QR_N - 15 + i, bit(i));
  g.set(8, QR_N - 8, true);
}
bool qr_make(const char* text, uint32_t rows[QR_N]) {
  size_t n = strlen(text); if (n > 53) return false;
  uint8_t cw[70] = {0}; int bits = 0; auto put = [&](uint32_t v, int k) { while (k--) { if ((v >> k) & 1) cw[bits >> 3] |= (uint8_t)(0x80 >> (bits & 7)); bits++; } };
  put(4, 4); put((uint32_t)n, 8); for (size_t i = 0; i < n; i++) put((uint8_t)text[i], 8);
  put(0, 55 * 8 - bits < 4 ? 55 * 8 - bits : 4); while (bits & 7) bits++;
  for (uint8_t pad = 0xEC; bits < 55 * 8; pad ^= 0xEC ^ 0x11) put(pad, 8);
  uint8_t gen[15] = {0}, rem[15] = {0}; gen[14] = 1; uint8_t root = 1; // Reed-Solomon, 15 check bytes
  for (int i = 0; i < 15; i++) { for (int j = 0; j < 15; j++) { gen[j] = mul(gen[j], root); if (j + 1 < 15) gen[j] ^= gen[j + 1]; } root = mul(root, 2); }
  for (int i = 0; i < 55; i++) { uint8_t f = cw[i] ^ rem[0]; memmove(rem, rem + 1, 14); rem[14] = 0; for (int j = 0; j < 15; j++) rem[j] ^= mul(gen[j], f); }
  memcpy(cw + 55, rem, 15);
  Grid g; memset(&g, 0, sizeof g);
  for (int i = 0; i < QR_N; i++) { g.set(6, i, i % 2 == 0); g.set(i, 6, i % 2 == 0); }
  const int c[3][2] = {{3, 3}, {QR_N - 4, 3}, {3, QR_N - 4}};
  for (auto& q : c) for (int dy = -4; dy <= 4; dy++) for (int dx = -4; dx <= 4; dx++) { int a = dx < 0 ? -dx : dx, b = dy < 0 ? -dy : dy, d = a > b ? a : b; g.set(q[0] + dx, q[1] + dy, d != 2 && d != 4); }
  for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) { int a = dx < 0 ? -dx : dx, b = dy < 0 ? -dy : dy; g.set(22 + dx, 22 + dy, (a > b ? a : b) != 1); }
  format(g, 0);
  int i = 0; for (int right = QR_N - 1; right >= 1; right -= 2) { if (right == 6) right = 5; for (int v = 0; v < QR_N; v++) for (int j = 0; j < 2; j++) { int x = right - j, y = ((right + 1) & 2) == 0 ? QR_N - 1 - v : v; if ((g.fixed[y] >> x) & 1) continue; if (i < 560 && ((cw[i >> 3] >> (7 - (i & 7))) & 1)) g.dark[y] |= 1u << x; i++; } }
  int best = 0, low = 1 << 30; for (int m = 0; m < 9; m++) { Grid t = g; int k = m < 8 ? m : best; for (int y = 0; y < QR_N; y++) for (int x = 0; x < QR_N; x++) if (!((g.fixed[y] >> x) & 1) && masked(k, x, y)) t.dark[y] ^= 1u << x; format(t, k); if (m == 8) { memcpy(rows, t.dark, sizeof t.dark); break; } int p = penalty(t.dark); if (p < low) { low = p; best = m; } }
  return true;
}
}}
