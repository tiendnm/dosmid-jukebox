/* A fake 80x25 text screen, drawn to a window. DOSMid Jukebox for Windows */
#include <windows.h>
#include <string.h>
#include "textscr.h"
#include "app.h"
#include "font8x16.h"

unsigned short scr_cells[80 * 25];
static unsigned short shown[80 * 25];
static unsigned char font[256][16];
static unsigned char pixels[SCR_H][SCR_W];
static struct { BITMAPINFOHEADER h; RGBQUAD c[256]; } bmi;
static int all = 1;

void scr_color(int i, int r, int g, int b) {
  if (i >= 56) i -= 48;
  bmi.c[i & 15].rgbRed = (BYTE)(r * 255 / 63);
  bmi.c[i & 15].rgbGreen = (BYTE)(g * 255 / 63);
  bmi.c[i & 15].rgbBlue = (BYTE)(b * 255 / 63);
  all = 1;
}

void scr_glyph(const unsigned char *bits, int code) { memcpy(font[code & 255], bits, 16); all = 1; }

void scr_init(void) {
  int i;
  memcpy(font, font8x16, sizeof font);
  memset(&bmi, 0, sizeof bmi);
  bmi.h.biSize = sizeof bmi.h; bmi.h.biWidth = SCR_W; bmi.h.biHeight = -SCR_H;
  bmi.h.biPlanes = 1; bmi.h.biBitCount = 8; bmi.h.biClrUsed = 16;
  scr_color(0, 0, 0, 0); scr_color(7, 42, 42, 42); scr_color(8, 21, 21, 21); scr_color(15, 63, 63, 63);
  for (i = 0; i < 2000; i++) scr_cells[i] = 0x0720;
}

void scr_put(int x, int y, const char *s, int w, int attr) {
  unsigned short *p = scr_cells + y * 80 + x;
  while (w-- > 0 && x++ < 80) *p++ = (unsigned short)((*s ? (unsigned char)*s++ : ' ') | (attr << 8));
}

int scr_update(int *top, int *bottom) {
  int i, y, x, n = 0;
  for (i = 0; i < 2000; i++) {
    unsigned short c = scr_cells[i];
    unsigned char fg, bg, bits, *p;
    if (c == shown[i] && !all) continue;
    shown[i] = c;
    if (!n++) *top = i / 80;
    *bottom = i / 80 + 1;
    fg = (c >> 8) & 15; bg = c >> 12;
    for (y = 0; y < 16; y++) {
      p = &pixels[(i / 80) * 16 + y][(i % 80) * 8];
      bits = font[c & 255][y];
      for (x = 0; x < 8; x++, bits <<= 1) *p++ = (bits & 0x80) ? fg : bg;
      /* two piano keys of different colours (K_HALF of ui.c): the line between them
       * needs a third colour, a real text screen has only two for each cell */
      if ((c & 255) == 0x98 && fg && bg) {
        p[-4] = 1;
        if (i / 80 == 20 && y >= 14) p[-5] = p[-3] = 1;
      }
    }
  }
  all = 0;
  return n;
}

void scr_paint(HDC dc, int x, int y, int scale) {
  SetStretchBltMode(dc, COLORONCOLOR);
  StretchDIBits(dc, x, y, SCR_W * scale, SCR_H * scale, 0, 0, SCR_W, SCR_H, pixels, (BITMAPINFO *)&bmi, DIB_RGB_COLORS, SRCCOPY);
}
