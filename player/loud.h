/*
 * Loudness estimation of MIDI songs (part of DOSMid Jukebox)
 */
#ifndef loud_h_sentinel
#define loud_h_sentinel

#include "midi.h"

/* forgets everything about the previous song */
void loud_reset(void);

/* time goes by, us microseconds */
void loud_time(unsigned long us);

/* an event of the song happens */
void loud_event(struct midi_event_t *event);

/* loudness of the song, in dB. This is the level that the loudest fifth of the
 * song reaches, so a long quiet introduction does not fool it */
int loud_get(void);

/* the highest channel volume that the song uses (0..127) */
int loud_maxvol(void);

#endif
