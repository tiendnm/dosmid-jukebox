/*
 * Loudness estimation of MIDI songs (part of DOSMid Jukebox)
 *
 * A MIDI file has no sound to measure, so this looks at the notes: how hard
 * they are hit, the volume and expression of their channel, and how many of
 * them sound together. The time spent at each level goes to a histogram.
 * Only integers here, it runs on a 486 (or less) while the song loads.
 */

#include <string.h>

#include "loud.h" /* include self for control */

#define BINS 64  /* two for each doubling of the power, ie. 1.5 dB each */

static unsigned char lvl[16][128];  /* amplitude of each note that sounds now */
static unsigned char vol[16], expr[16];
static unsigned long power;         /* power of all of them together */
static unsigned long hist[BINS];    /* time spent at each level, in ms (or so) */
static int maxvol, bin;
static unsigned short rest;

void loud_reset(void) {
  memset(lvl, 0, sizeof(lvl));
  memset(vol, 100, sizeof(vol));
  memset(expr, 127, sizeof(expr));
  memset(hist, 0, sizeof(hist));
  power = 0;
  maxvol = 0;
  bin = -1;
  rest = 0;
}

void loud_time(unsigned long us) {
  if (power == 0) return;
  if (bin < 0) { /* power changed since last time */
    unsigned long p = power;
    bin = 0;
    while (p >= 256) { p >>= 1; bin += 2; }
    while (p < 128) { p <<= 1; bin -= 2; }
    if (p >= 181) bin++; /* 128 * sqrt(2) */
    bin += 14;
  }
  us += rest;
  rest = (unsigned short)us & 1023;
  hist[bin] += us >> 10;
}

void loud_event(struct midi_event_t *event) {
  int c;
  unsigned short a;
  unsigned char *l;
  switch (event->type) {
    case EVENT_NOTEON:
    case EVENT_NOTEOFF:
      c = event->data.note.chan & 15;
      l = &lvl[c][event->data.note.note & 127];
      a = 0;
      if ((event->type == EVENT_NOTEON) && (event->data.note.velocity != 0)) {
        /* synths follow a square law: half the volume is 12 dB less */
        a = ((unsigned short)event->data.note.velocity * vol[c]) >> 7;
        a = (a * expr[c]) >> 7;
        a = (a * a) >> 6;
        if (vol[c] > maxvol) maxvol = vol[c];
      }
      power -= (unsigned short)*l * *l;
      power += a * a;
      *l = (unsigned char)a;
      bin = -1;
      break;
    case EVENT_CONTROL:
      c = event->data.control.chan & 15;
      if (event->data.control.id == 7) vol[c] = event->data.control.val & 127;
      else if (event->data.control.id == 11) expr[c] = event->data.control.val & 127;
      else if (event->data.control.id == 121) expr[c] = 127;
      break;
  }
}

int loud_get(void) {
  unsigned long total = 0, sum = 0;
  int i;
  for (i = 0; i < BINS; i++) total += hist[i];
  total /= 5;
  if (total == 0) return(0);
  for (i = BINS - 1; i > 0; i--) {
    sum += hist[i];
    if (sum >= total) break;
  }
  return((i * 3) / 2);
}

int loud_maxvol(void) {
  return(maxvol);
}
