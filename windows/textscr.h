/* A fake 80x25 text screen, drawn to a window. DOSMid Jukebox for Windows */
#ifndef textscr_h_sentinel
#define textscr_h_sentinel
#define SCR_W 640
#define SCR_H 400
extern unsigned short scr_cells[80 * 25];      /* like the memory at B800 */
void scr_init(void);
void scr_glyph(const unsigned char *bits, int code);
void scr_color(int i, int r, int g, int b);    /* like the VGA DAC, 0..63 (56-63 are colours 8-15) */
void scr_put(int x, int y, const char *s, int w, int attr);
/* converts what has changed to pixels: lines top to bottom-1. returns 0 if nothing did */
int scr_update(int *top, int *bottom);
#endif
