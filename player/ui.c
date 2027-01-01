/*
 * Playback screen of DOSMid Jukebox, replaces the original DOSMid interface.
 * Based on ui.c from DOSMid, Copyright (C) 2014-2016 Mateusz Viste
 */

#ifdef __NT__
#define far
#else
#include <dos.h>
#endif
#include <i86.h>
#include <conio.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "mem.h"
#include "ui.h"
#include "version.h"
#include "icons.h"
#include "gm.h"

#define A_DIM  0x0800u
#define A_TEXT 0x0700u
#define A_HI   0x0F00u
#define A_IDLE 0x0200u    /* name of an instrument that is silent */
#define A_IDLEI 0x0400u   /* its icon */
#define A_ERR  0x7000u

#define ROW0   2          /* first instrument row */
#define BARX   22
#define BARW   56
#define KEYX   2
#define KEYY   18
#define ROW_PLAY 21       /* time and progress */
#define ROW_NEXT 22       /* next song, sound device */
#define ROW_CTL1 23       /* transport controls */
#define ROW_CTL2 24       /* volume, gain, menu */
#define KEYLO  28         /* E1, lowest string of a bass guitar */
#define KEYN   64         /* up to G6 */
#define KEYW   38         /* number of white keys */
#define C_KEY  3          /* ivory of the white keys */
#define C_BLK  1          /* colour of the black keys */
#define FRAME  50000ul    /* 20 frames per second */
#define FULL   (BARW * 16)

enum { I_PREV, I_PLAY, I_PAUSE, I_NEXT, I_VOL, I_INST, I_SHUFFLE = 22, I_LOOP, I_GAIN, I_COUNT };

#define HALFBAR 0xA3      /* left half of a cell, 0xDD is taken by an icon */

unsigned short far *screenptr = NULL;
static int oldmode = 0;
static int paused = 0;
static int stage = -1;                /* part being drawn in the current frame */
static unsigned long lastframe = 0;

static unsigned int level[16], peak[16];      /* in 1/16 of a cell */
static unsigned char hold[16], quiet[16], chvol[16], lastact[16];
static int shownlen[16], shownpeak[16];
static unsigned char hit[128], hitchan[128];  /* keeps short notes lit for a few frames */
static unsigned char keycol[KEYN + 2];         /* one spare slot at each end */
static int rowchan[16], nrows;

static char s_title[UI_SONGLEN], s_cat[24], s_next[UI_SONGLEN];
static int s_idx, s_total, s_shuffle, s_loop, s_gain;

/* character codes used for icons. Halves that touch must be in C0-DF, where VGA repeats the 8th dot in the 9th column */
static const unsigned char codeL[I_COUNT] = {
  0xC0,0xC1,0xA0,0xC2,0xA1,0xC3,0xC5,0xC6,0xC7,0xC8,0xC9,0xCA,0xCB,0xCC,0xCE,0xCF,0xD0,0xD1,0xD2,0xD3,0xD4,0xD5,
  0xDF,0xDD,0xA2};

/* right halves. 96-9A are piano glyphs, so the last icons are elsewhere */
#define CODER(n) ((n) < I_SHUFFLE ? 0x80 + (n) : 0xA4 - I_SHUFFLE + (n))

/* piano glyphs. White keys are 2 cells wide and meet in the middle of a cell,
 * so each black key has a cell of its own: it can be lit inside of a black edge */
enum { K_LIT, K_LITEND, K_HALF, K_LINE, K_LINEEND, K_COUNT };
static const unsigned char codeK[K_COUNT] = {0x96,0x97,0x98,0x99,0x9A};
static const unsigned char keyglyph[K_COUNT][16] = {
  {126,126,126,126,126,126,126,126,126,126,126,126,126,126,126,126},
  {126,126,126,126,126,126,126,126,126,126,126,126,126,126,0,0},
  {240,240,240,240,240,240,240,240,240,240,240,240,240,240,240,240},
  {8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8},
  {8,8,8,8,8,8,8,8,8,8,8,8,8,8,28,28}
};

/*                             piano ... one entry per General MIDI family of 8 */
static const unsigned char famicon[16]  = {0,1,2,3,5,6,6,8,9,10,11,12,13,14,15,16};
static const unsigned char famcolor[16] = {11,10,13,14,9,13,13,14,10,10,11,9,9,11,12,12};

static void ui_printchar(int y, int x, unsigned short charbyte) {
  screenptr[(y << 6) + (y << 4) + x] = charbyte;
}

static void ui_printstr(int y, int x, const char *string, int staticlen, unsigned short attrib) {
  int xs;
  for (xs = 0; string[xs] != 0 && (staticlen < 0 || xs < staticlen); xs++) ui_printchar(y, x++, (unsigned char)string[xs] | attrib);
  for (; xs < staticlen; xs++) ui_printchar(y, x++, ' ' | attrib);
}

static void icon(int y, int x, int n, unsigned short attrib) {
  ui_printchar(y, x, codeL[n] | attrib);
  ui_printchar(y, x + 1, CODER(n) | attrib);
}

#ifdef __NT__
#include "textscr.h"   /* the Windows version draws to a fake text screen */

void ui_init(void) {
  int i;
  unsigned char bar[16];
  screenptr = scr_cells;
  for (i = 0; i < I_COUNT; i++) {
    scr_glyph(icons[i], codeL[i]);
    scr_glyph(icons[i] + 16, CODER(i));
  }
  /* bars: 14 lines of 16, so that neighbours of the same colour do not merge */
  memset(bar, 0, sizeof bar);
  memset(bar, 0xFF, 14); scr_glyph(bar, 0xDB);
  memset(bar, 0xF0, 14); scr_glyph(bar, HALFBAR);
  memset(bar, 0x0F, 14); scr_glyph(bar, 0xDE);
  for (i = 0; i < K_COUNT; i++) scr_glyph(keyglyph[i], codeK[i]);
  scr_color(C_KEY, 54, 54, 52); scr_color(C_BLK, 5, 5, 6);
  scr_color(2, 47, 47, 47); scr_color(4, 30, 30, 30);
  /* six pastel colours instead of the harsh VGA colours 9-14 */
  scr_color(57, 40, 48, 60); scr_color(58, 42, 56, 44); scr_color(59, 40, 56, 56);
  scr_color(60, 60, 42, 42); scr_color(61, 54, 44, 60); scr_color(62, 60, 54, 38);
}

#else
static void loadglyph(const unsigned char *bits, int code) {
  union REGPACK r;
  memset(&r, 0, sizeof r);
  r.w.ax = 0x1100; r.w.bx = 0x1000; r.w.cx = 1; r.w.dx = code;
  r.w.es = FP_SEG((void far *)bits); r.w.bp = FP_OFF((void far *)bits);
  intr(0x10, &r);
}

static void dac(int i, int r, int g, int b) {
  outp(0x3C8, i); outp(0x3C9, r); outp(0x3C9, g); outp(0x3C9, b);
}

void ui_init(void) {
  union REGS regs;
  unsigned char bar[16];
  int i;
  regs.h.ah = 0x0F;
  int86(0x10, &regs, &regs);
  oldmode = regs.h.al & 0x7F;
  screenptr = MK_FP(0xB800, 0);
  regs.x.ax = 0x0003;
  int86(0x10, &regs, &regs);
  regs.x.ax = 0x1003;  /* no blinking */
  regs.x.bx = 0;
  int86(0x10, &regs, &regs);
  for (i = 0; i < I_COUNT; i++) {
    loadglyph(icons[i], codeL[i]);
    loadglyph(icons[i] + 16, CODER(i));
  }
  /* bars: 14 lines of 16, so that neighbours of the same colour do not merge */
  memset(bar, 0, sizeof bar);
  memset(bar, 0xFF, 14); loadglyph(bar, 0xDB);
  memset(bar, 0xF0, 14); loadglyph(bar, HALFBAR);
  memset(bar, 0x0F, 14); loadglyph(bar, 0xDE);
  for (i = 0; i < K_COUNT; i++) loadglyph(keyglyph[i], codeK[i]);
  dac(C_KEY, 54, 54, 52); dac(C_BLK, 5, 5, 6);
  dac(2, 47, 47, 47); dac(4, 30, 30, 30);
  /* six pastel colours instead of the harsh VGA colours 9-14 */
  dac(57, 40, 48, 60); dac(58, 42, 56, 44); dac(59, 40, 56, 56);
  dac(60, 60, 42, 42); dac(61, 54, 44, 60); dac(62, 60, 54, 38);
}

void ui_close(void) {
  union REGS regs;
  regs.h.ah = 0x00;
  regs.h.al = oldmode;
  int86(0x10, &regs, &regs);
}

void ui_hidecursor(void) {
  union REGS regs;
  regs.h.ah = 0x01;
  regs.x.cx = 0x2000;
  int86(0x10, &regs, &regs);
}

#endif

void ui_puterrmsg(char *title, char *errmsg) {
  int x, y, w, l = strlen(errmsg);
  w = l;
  if (title != NULL && (int)strlen(title) > w) w = strlen(title);
  if (w > 72) w = 72;
  x = 38 - (w >> 1);
  for (y = 8; y < 13; y++) ui_printstr(y, x, "", w + 4, A_ERR);
  if (title != NULL) ui_printstr(9, x + 2, title, w, A_ERR);
  ui_printstr(11, x + 2, errmsg, w, A_ERR);
}

/* ---------- song information ---------- */

void ui_setsong(const char *title, const char *cat, int idx, int total, const char *next) {
  strncpy(s_title, title, UI_SONGLEN - 1);
  strncpy(s_cat, cat, sizeof(s_cat) - 1);
  strncpy(s_next, next, UI_SONGLEN - 1);
  s_idx = idx; s_total = total;
}

void ui_resetmeters(void) {
  int i;
  memset(level, 0, sizeof level); memset(peak, 0, sizeof peak);
  memset(hold, 0, sizeof hold); memset(hit, 0, sizeof hit);
  memset(quiet, 255, sizeof quiet);
  for (i = 0; i < 16; i++) chvol[i] = 100;
  stage = -1; lastframe = 0;
}

void ui_noteon(int chan, int note, int velocity) {
  unsigned int v, l;
  if (velocity == 0) return;
  v = chvol[chan] + 27u;
  if (v > 127) v = 127;
  v = (v * (unsigned)velocity) >> 7;           /* 0..126 */
  l = v * (FULL / 126);
  if (l > FULL) l = FULL;
  if (l > level[chan]) level[chan] = l;
  if (level[chan] >= peak[chan]) { peak[chan] = level[chan]; hold[chan] = 12; }
  quiet[chan] = 0;
  if (chan != 9) { hit[note & 127] = 3; hitchan[note & 127] = chan; }
}

void ui_chanvol(int chan, int vol) { chvol[chan] = vol; }

/* ---------- drawing ---------- */

static unsigned short chcolor(struct trackinfodata *ti, int ch) {
  if (ch == 9) return 0x0C00u;
  return (unsigned short)famcolor[ti->chanprogs[ch] >> 3] << 8;
}

static void draw_name(struct trackinfodata *ti, int r) {
  int ch = rowchan[r], p = ti->chanprogs[ch], ic, act = quiet[ch] < 30;
  if (ch == 9) ic = 15;
  else {
    ic = famicon[p >> 3];
    if (p >= 26 && p <= 31) ic = 4;            /* electric guitar */
    if (p == 47) ic = 15;                      /* timpani */
    if (p >= 52 && p <= 54) ic = 7;            /* voices */
  }
  icon(ROW0 + r, 2, I_INST + ic, act ? chcolor(ti, ch) : A_IDLEI);
  ui_printstr(ROW0 + r, 5, ch == 9 ? "Percussion" : gmset[p], 16, act ? A_HI : A_IDLE);
  lastact[ch] = act;
}

static void draw_bar(struct trackinfodata *ti, int r) {
  int ch = rowchan[r], x, len = level[ch] >> 3, pk = (peak[ch] >> 4) - 1;   /* len: half cells */
  unsigned short c, far *p;
  if ((quiet[ch] < 30) != lastact[ch]) draw_name(ti, r);
  if (len == shownlen[ch] && pk == shownpeak[ch]) return;
  shownlen[ch] = len; shownpeak[ch] = pk;
  c = chcolor(ti, ch);
  p = screenptr + (ROW0 + r) * 80 + BARX;
  for (x = 0; x < BARW; x++, len -= 2) {
    if (len >= 2) *p++ = 0xDB | c;
    else if (x == pk) *p++ = 0xDE | A_HI;
    else if (len == 1) *p++ = HALFBAR | c;
    else *p++ = 0xFA | A_DIM;
  }
}

/* notes outside the keyboard fold to the nearest octave */
static int foldkey(int n) {
  while (n < KEYLO) n += 12;
  while (n >= KEYLO + KEYN) n -= 12;
  return n - KEYLO;
}

static void draw_keys(struct trackinfodata *ti, int force) {
  static const unsigned char step[12] = {2,0,2,0,1,2,0,2,0,2,0,1};  /* to the next white key */
  unsigned char now[KEYN + 2];
  unsigned short st, l, r, edge;
  int i, n, k, x, ch, prev, black;
  memset(now, 0, sizeof now);
  for (n = 0; n < 128; n++) {
    st = ti->notestates[n] & ~(1u << 9);
    if (st) { for (ch = 0; !(st & 1); ch++) st >>= 1; }
    else if (hit[n]) ch = hitchan[n];
    else continue;
    now[1 + foldkey(n)] = famcolor[ti->chanprogs[ch] >> 3];
  }
  n = KEYLO; x = KEYX; prev = 0;
  for (i = 0; i <= KEYW; i++, x += 2) {
    /* a cell shared by two white keys (prev and k), then the middle of k. slot 0 is unused */
    k = (i < KEYW) ? n - KEYLO + 1 : 0;
    black = (prev != 0 && k - prev == 2) ? prev + 1 : 0;
    if (force || now[k] != keycol[k] || now[prev] != keycol[prev] || now[black] != keycol[black]) {
      l = (prev == 0) ? 0 : (now[prev] ? now[prev] : C_KEY);
      r = (k == 0) ? 0 : (now[k] ? now[k] : C_KEY);
      if (l == r) edge = codeK[K_LINE] | (r << 12) | (C_BLK << 8);
      else edge = codeK[K_HALF] | (r << 12) | (l << 8);
      if (black == 0) {
        ui_printchar(KEYY, x, edge);
        ui_printchar(KEYY + 1, x, edge);
      } else if (now[black]) {
        ui_printchar(KEYY, x, codeK[K_LIT] | (C_BLK << 12) | ((unsigned short)now[black] << 8));
        ui_printchar(KEYY + 1, x, codeK[K_LITEND] | (C_BLK << 12) | ((unsigned short)now[black] << 8));
      } else {
        ui_printchar(KEYY, x, ' ' | (C_BLK << 12));
        ui_printchar(KEYY + 1, x, ' ' | (C_BLK << 12));
      }
      if (l == r) edge += K_LINEEND - K_LINE;   /* their codes follow each other */
      ui_printchar(KEYY + 2, x, edge);
      if (k != 0) {
        ui_printchar(KEYY, x + 1, ' ' | (r << 12));
        ui_printchar(KEYY + 1, x + 1, ' ' | (r << 12));
        ui_printchar(KEYY + 2, x + 1, ' ' | (r << 12));
      }
    }
    prev = k;
    n += step[n % 12];
  }
  memcpy(keycol, now, sizeof now);
}

static void draw_state(void) {
  char t[UI_SONGLEN + 16];
  icon(ROW_PLAY, 2, paused ? I_PAUSE : I_PLAY, A_HI);
  icon(ROW_CTL1, 36, paused ? I_PLAY : I_PAUSE, A_TEXT);
  if (paused) strcpy(t, "Paused");
  else if (s_next[0]) sprintf(t, "Next: %s", s_next);
  else t[0] = 0;
  ui_printstr(ROW_NEXT, 2, t, 60, A_TEXT);
}

void ui_setmode(int shuffle, int loop, int gain) {
  s_shuffle = shuffle;
  s_loop = loop;
  s_gain = gain;
}

/* a switch: its icon is lit when it is on, dark when it is off */
static void draw_switch(int y, int x, int ic, const char *key, int on) {
  icon(y, x, ic, on ? A_HI : A_DIM);
  ui_printstr(y, x + 3, key, 2, A_HI);
}

/* the song, its place in the list, what comes next and why */
void ui_drawsong(struct trackinfodata *ti) {
  char t[48];
  ui_printstr(0, 0, "", 80, A_TEXT);
  ui_printstr(0, 2, s_title[0] ? s_title : ti->title[0], UI_SONGLEN - 1, A_HI);
  if (s_total) sprintf(t, "%s    Song %d / %d", s_cat, s_idx, s_total); else strcpy(t, ti->filename);
  /* a long title has priority over the category */
  if (s_total && strlen(s_title) + strlen(t) > 74) sprintf(t, "Song %d / %d", s_idx, s_total);
  ui_printstr(0, 78 - strlen(t), t, -1, A_TEXT);
  draw_switch(ROW_CTL1, 2, I_SHUFFLE, "S", s_shuffle);
  draw_switch(ROW_CTL1, 73, I_LOOP, s_loop == 1 ? "L1" : "L", s_loop < 2);
  draw_switch(ROW_CTL2, 38, I_GAIN, "G", s_gain);
  draw_state();
}

/* refreshes the static part of the screen. Moving parts are in ui_tick() */
void ui_draw(struct trackinfodata *ti, unsigned short *refreshflags, unsigned short *refreshchans, char *devname, unsigned int mpuport, int volume) {
  int x, y, i;
  char t[48];
  mpuport = mpuport;
  if (*refreshflags & UI_REFRESH_TUI) {
    for (y = 0; y < 25; y++) ui_printstr(y, 0, "", 80, A_TEXT);
    for (x = 0; x < 80; x++) ui_printchar(1, x, 0xC4 | A_DIM);
    nrows = 0;
    for (i = 0; i < 16; i++) if (ti->channelsusage & (1u << i)) rowchan[nrows++] = i;
    for (i = 0; i < 16; i++) shownlen[i] = shownpeak[i] = -99;
    for (i = 0; i < nrows; i++) { draw_name(ti, i); draw_bar(ti, i); }
    draw_keys(ti, 1);
    ui_drawsong(ti);
    if (!strcmp(devname, "AWE")) devname = "AWE64";
    else if (!strcmp(devname, "NONE")) devname = "No sound";
    ui_printstr(ROW_NEXT, 78 - strlen(devname), devname, -1, A_TEXT);
    /* keys bright, actions grey. The pause control is in the middle of the screen */
    icon(ROW_CTL1, 24, I_PREV, A_TEXT); ui_printstr(ROW_CTL1, 27, "Bksp", -1, A_HI);
                                        ui_printstr(ROW_CTL1, 39, "Space", -1, A_HI);
    icon(ROW_CTL1, 49, I_NEXT, A_TEXT); ui_printstr(ROW_CTL1, 52, "Enter", -1, A_HI);
    icon(ROW_CTL2, 2, I_VOL, A_TEXT);   ui_printstr(ROW_CTL2, 5, "+/-", -1, A_HI);
    ui_printstr(ROW_CTL2, 70, "Esc", -1, A_HI); ui_printstr(ROW_CTL2, 74, "menu", -1, A_TEXT);
  } else if (*refreshflags & UI_REFRESH_PROGS) {
    for (i = 0; i < nrows; i++) { draw_name(ti, i); shownlen[rowchan[i]] = -99; }
  }
  if (*refreshflags & UI_REFRESH_VOLUME) {
    sprintf(t, "%d%%", volume);
    ui_printstr(ROW_CTL2, 9, t, 4, A_TEXT);
  }
  if (*refreshflags & UI_REFRESH_TIME) {
    int done = 0;
    if (ti->totlen > 0) done = (int)((ti->elapsedsec * 60) / ti->totlen);
    sprintf(t, "%lu:%02lu", ti->elapsedsec / 60, ti->elapsedsec % 60);
    ui_printstr(ROW_PLAY, 6, t, 5, A_TEXT);
    for (x = 0; x < 60; x++) ui_printchar(ROW_PLAY, 12 + x, x < done ? (0xCD | A_HI) : (0xC4 | A_DIM));
    sprintf(t, "%2lu:%02lu", ti->totlen / 60, ti->totlen % 60);
    ui_printstr(ROW_PLAY, 73, t, 5, A_TEXT);
  }
  *refreshchans = 0;
  *refreshflags = 0;
}

/* Does ONE small piece of work, then gives control back to the player.
 * Returns 0 if there is nothing to draw right now. */
int ui_tick(struct trackinfodata *ti, unsigned long now) {
  int i;
  unsigned int d;
  if (stage < 0) {
    if (now - lastframe < FRAME) return 0;
    lastframe = now;
    for (i = 0; i < 16; i++) {
      d = (level[i] >> 3) + 4;
      level[i] = level[i] > d ? level[i] - d : 0;
      if (hold[i]) hold[i]--;
      else peak[i] = peak[i] > 16 ? peak[i] - 16 : 0;
      if (quiet[i] < 255) quiet[i]++;
    }
    for (i = 0; i < 128; i++) if (hit[i]) hit[i]--;
    stage = 0;
    return 1;
  }
  if (stage < nrows) { draw_bar(ti, stage++); return 1; }
  draw_keys(ti, 0);
  stage = -1;
  return 1;
}

void ui_setpause(struct trackinfodata *ti, int p) {
  paused = p;
  draw_state();
  if (p) {
    memset(level, 0, sizeof level); memset(peak, 0, sizeof peak); memset(hit, 0, sizeof hit);
    { int i; for (i = 0; i < nrows; i++) draw_bar(ti, i); }
  }
}

#ifndef __NT__
/* waits for a keypress and return it. Returns 0 for extended keystroke, then
   function must be called again to return scan code. */
int getkey(void) {
  union REGS regs;
  int res;
  regs.h.ah = 0x08;
  int86(0x21, &regs, &regs);
  res = regs.h.al;
  if (res == 0) { /* extended key - poll again */
    regs.h.ah = 0x08;
    int86(0x21, &regs, &regs);
    res = regs.h.al | 0x100;
  }
  return(res);
}


/* poll the keyboard, and return the next input key if any, or -1 */
int getkey_ifany(void) {
  union REGS regs;
  regs.h.ah = 0x0B;
  int86(0x21, &regs, &regs);
  if (regs.h.al == 0xFF) {
    return(getkey());
  } else {
    return(-1);
  }
}
#endif
