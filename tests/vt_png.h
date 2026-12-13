/* Minimal PNG writer for tests and screenshot tools (stored deflate). */
#ifndef VT_PNG_H
#define VT_PNG_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys.h"

/* ---- minimal PNG writer (stored deflate blocks) ---------------------- */
static uint32_t crc_table[256];
static void crc_init(void) {
  uint32_t n, c;
  int k;
  for (n = 0; n < 256; n++) {
    c = n;
    for (k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    crc_table[n] = c;
  }
}
static uint32_t crc(const uint8_t *b, size_t n, uint32_t c) {
  size_t i;
  for (i = 0; i < n; i++) c = crc_table[(c ^ b[i]) & 0xFF] ^ (c >> 8);
  return c;
}
static void be32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);
  p[3] = (uint8_t)v;
}
static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len) {
  uint8_t hdr[8], tail[4];
  uint32_t c;
  be32(hdr, len);
  memcpy(hdr + 4, type, 4);
  fwrite(hdr, 1, 8, f);
  if (len) fwrite(data, 1, len, f);
  c = crc(hdr + 4, 4, 0xFFFFFFFFu);
  c = crc(data, len, c) ^ 0xFFFFFFFFu;
  be32(tail, c);
  fwrite(tail, 1, 4, f);
}
static int write_png(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h) {
  size_t raw_len = (size_t)(w * 4 + 1) * h, i, nblocks = (raw_len + 65534) / 65535;
  size_t z_len = 2 + raw_len + nblocks * 5 + 4, zp = 0;
  uint8_t *raw = (uint8_t *)malloc(raw_len), *z = (uint8_t *)malloc(z_len), ihdr[13];
  uint32_t a = 1, b = 0, y;
  FILE *f;
  if (!raw || !z) {
    free(raw);
    free(z);
    return -1;
  }
  for (y = 0; y < h; y++) {
    raw[(size_t)y * (w * 4 + 1)] = 0;
    memcpy(raw + (size_t)y * (w * 4 + 1) + 1, rgba + (size_t)y * w * 4, (size_t)w * 4);
  }
  z[zp++] = 0x78;
  z[zp++] = 0x01;
  for (i = 0; i < raw_len; i += 65535) {
    size_t n = raw_len - i < 65535 ? raw_len - i : 65535;
    z[zp++] = (uint8_t)(i + n == raw_len ? 1 : 0);
    z[zp++] = (uint8_t)(n & 0xFF);
    z[zp++] = (uint8_t)(n >> 8);
    z[zp++] = (uint8_t)(~n & 0xFF);
    z[zp++] = (uint8_t)((~n >> 8) & 0xFF);
    memcpy(z + zp, raw + i, n);
    zp += n;
  }
  for (i = 0; i < raw_len; i++) {
    a = (a + raw[i]) % 65521u;
    b = (b + a) % 65521u;
  }
  be32(z + zp, (b << 16) | a);
  zp += 4;
  f = vt_fopen(path, "wb");
  if (!f) {
    free(raw);
    free(z);
    return -1;
  }
  fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
  be32(ihdr, w);
  be32(ihdr + 4, h);
  ihdr[8] = 8;
  ihdr[9] = 6;
  ihdr[10] = ihdr[11] = ihdr[12] = 0;
  chunk(f, "IHDR", ihdr, 13);
  chunk(f, "IDAT", z, (uint32_t)zp);
  chunk(f, "IEND", NULL, 0);
  fclose(f);
  free(raw);
  free(z);
  return 0;
}

#endif
