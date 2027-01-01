/* Playback. One thread sends the events of the song in time, either to a MIDI
 * device of Windows, or to TinySoundFont whose sound goes to the sound card */
#include <windows.h>
#include <process.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <malloc.h>
#include "app.h"
#include "loud.h"
#include "fx.h"
#define powf(a,b) ((float)pow(a,b))
#define expf(a) ((float)exp(a))
#define sqrtf(a) ((float)sqrt(a))
#define TSF_IMPLEMENTATION
#define TSF_STATIC
#include "tsf.h"

typedef struct { unsigned long t; unsigned char st, a, b; unsigned long sx, sxlen; } EV;   /* t in microseconds */
struct trackinfodata track;
volatile int eng_progs;

static CRITICAL_SECTION cs;
static EV *ev; static long nev, idx;
static unsigned char *data;               /* the file, sysex messages are read from there */
static double pos;                        /* microseconds */
static unsigned long endpos;
static int loaded, paused;
static HANDLE thread, wake; static volatile int quit;

static HMIDIOUT midi; static tsf *sf; static HWAVEOUT wave;
#define RATE 44100
#define NBUF 8
#define FRAMES 512
static WAVEHDR hdr[NBUF]; static short pcm[NBUF][FRAMES * 2];

static int volume = 100, gainon = 1, gaindb, fxon = 1;
static unsigned char chanvol[16];

void eng_lock(void) { EnterCriticalSection(&cs); }
void eng_unlock(void) { LeaveCriticalSection(&cs); }

/* ---------- output ---------- */
static void out(int st, int a, int b) {
  int c = st & 15;
  if (midi) midiOutShortMsg(midi, st | (a << 8) | ((unsigned long)b << 16));
  else if (sf) switch (st >> 4) {
    case 8: tsf_channel_note_off(sf, c, a); break;
    case 9: if (b) tsf_channel_note_on(sf, c, a, b / 127.0f); else tsf_channel_note_off(sf, c, a); break;
    case 11: tsf_channel_midi_control(sf, c, a, b); break;
    case 12: tsf_channel_set_presetnumber(sf, c, a, c == 9); break;
    case 14: tsf_channel_set_pitchwheel(sf, c, a | (b << 7)); break;
  }
}
static void outsysex(unsigned char *p, unsigned long n) {
  MIDIHDR h; int i;
  if (!midi || n < 2) return;
  memset(&h, 0, sizeof h); h.lpData = (char *)p; h.dwBufferLength = h.dwBytesRecorded = n;
  if (midiOutPrepareHeader(midi, &h, sizeof h)) return;
  if (!midiOutLongMsg(midi, &h, sizeof h)) for (i = 0; i < 300 && !(h.dwFlags & MHDR_DONE); i++) Sleep(1);
  midiOutUnprepareHeader(midi, &h, sizeof h);
}

/* song gain and master volume both work on the volume of channels. Synths
 * follow a square law, so this is not linear */
static void setvol(int c, int v) {
  double f = sqrt(volume / 100.0);
  int w;
  chanvol[c] = (unsigned char)v;
  if (gainon) f *= pow(10, gaindb / 40.0);
  w = (int)(v * f + 0.5);
  if (w < 1 && v && volume) w = 1;
  if (w > 127) w = 127;
  out(0xB0 | c, 7, w);
}

static void notesoff(void) {
  int n, c;
  for (n = 0; n < 128; n++) if (track.notestates[n]) {
    for (c = 0; c < 16; c++) if (track.notestates[n] & (1 << c)) out(0x80 | c, n, 64);
    track.notestates[n] = 0;
  }
  for (c = 0; c < 16; c++) { out(0xB0 | c, 64, 0); out(0xB0 | c, 123, 0); }
}

static void resetchannels(void) {
  int c;
  for (c = 0; c < 16; c++) {
    out(0xB0 | c, 120, 0); out(0xB0 | c, 121, 0); out(0xB0 | c, 0, 0); out(0xB0 | c, 32, 0);
    out(0xC0 | c, 0, 0); track.chanprogs[c] = 0;
    out(0xB0 | c, 101, 0); out(0xB0 | c, 100, 0); out(0xB0 | c, 6, 2); out(0xB0 | c, 38, 0);     /* bend range, then tuning */
    out(0xB0 | c, 100, 1); out(0xB0 | c, 6, 64); out(0xB0 | c, 38, 0); out(0xB0 | c, 100, 2); out(0xB0 | c, 6, 64);
    out(0xB0 | c, 101, 127); out(0xB0 | c, 100, 127);
    out(0xE0 | c, 0, 64); out(0xB0 | c, 10, 64); out(0xB0 | c, 11, 127);
    out(0xB0 | c, 91, 40); out(0xB0 | c, 93, 0); setvol(c, 100); ui_chanvol(c, 100);
  }
  eng_progs = 1;
}

/* ---------- sequencer. all of these are called with the lock on ---------- */
static void dispatch(EV *e) {
  int c = e->st & 15;
  if (e->st == 0xF0) { outsysex(data + e->sx, e->sxlen); return; }
  switch (e->st >> 4) {
    case 9:
      if (e->b) { track.notestates[e->a] |= 1 << c; ui_noteon(c, e->a, e->b); out(e->st, e->a, e->b); break; }
    case 8: track.notestates[e->a] &= ~(1 << c); out(0x80 | c, e->a, e->b); break;
    case 11: if (e->a == 7) { setvol(c, e->b); ui_chanvol(c, e->b); }
      else { out(e->st, e->a, e->b); if (e->a == 121) setvol(c, chanvol[c]); }    /* some synths reset the volume too */
      break;
    case 12: track.chanprogs[c] = e->a; eng_progs = 1;
    default: out(e->st, e->a, e->b);
  }
}
static void advance(double us) {
  if (!loaded || paused) return;
  pos += us;
  while (idx < nev && ev[idx].t <= pos) dispatch(&ev[idx++]);
}

static unsigned __stdcall midithread(void *x) {
  LARGE_INTEGER f, a, b; int qpc = QueryPerformanceFrequency(&f) && f.QuadPart > 0; DWORD t = timeGetTime(), u;
  if (qpc) QueryPerformanceCounter(&a);
  while (!quit) {
    double d;
    Sleep(1);
    if (qpc) { QueryPerformanceCounter(&b); d = (double)(b.QuadPart - a.QuadPart) * 1e6 / (double)f.QuadPart; a = b; }
    else { u = timeGetTime(); d = (u - t) * 1000.0; t = u; }
    if (d < 0) d = 0;
    if (d > 2e6) d = 1000;                 /* the machine was asleep */
    eng_lock(); advance(d); eng_unlock();
  }
  return 0;
}

/* 64 samples. Loud places are turned down for a moment instead of being cut */
#define MAKEUP 1.4f
static float lim = 1;
static void render(short *o) {
  float b[128], rev[64], cho[64], p = 0, v, g, d; int i;
  if (fxon) { tsf_render_sends(sf, b, rev, cho, 64); fx_run(rev, cho, b, 64); }
  else tsf_render_float(sf, b, 64, 0);
  for (i = 0; i < 128; i++) { v = b[i] * MAKEUP; b[i] = v; if (v < 0) v = -v; if (v > p) p = v; }
  g = p * lim > 0.95f ? 0.95f / p : lim + (1 - lim) * 0.004f;
  d = (g - lim) / 16;
  for (i = 0; i < 64; i++) {
    if (i < 16) lim += d;
    v = b[i*2] * lim * 32767; o[i*2] = (short)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
    v = b[i*2+1] * lim * 32767; o[i*2+1] = (short)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
  }
  lim = g;
}

static unsigned __stdcall wavethread(void *x) {
  int i, j;
  while (!quit) {
    int busy = 1;
    for (i = 0; i < NBUF && !quit; i++) if (hdr[i].dwFlags & WHDR_DONE) {
      busy = 0;
      eng_lock();
      for (j = 0; j < FRAMES; j += 64) { advance(64 * 1e6 / RATE); render(pcm[i] + j * 2); }
      eng_unlock();
      hdr[i].dwFlags &= ~WHDR_DONE;
      waveOutWrite(wave, &hdr[i], sizeof(WAVEHDR));
    }
    if (busy) WaitForSingleObject(wake, 20);
  }
  return 0;
}

/* ---------- devices ---------- */
static void closeout(void) {
  int i;
  if (thread) {
    quit = 1; if (wake) SetEvent(wake);
    WaitForSingleObject(thread, 3000); CloseHandle(thread); thread = NULL; quit = 0;
  }
  if (midi) { notesoff(); midiOutReset(midi); midiOutClose(midi); midi = NULL; }
  if (wave) {
    waveOutReset(wave);
    for (i = 0; i < NBUF; i++) waveOutUnprepareHeader(wave, &hdr[i], sizeof(WAVEHDR));
    waveOutClose(wave); wave = NULL;
  }
  if (sf) { tsf_close(sf); sf = NULL; _heapshrink(); }      /* hundreds of MB go back to Windows */
  if (wake) { CloseHandle(wake); wake = NULL; }
}
static void start(unsigned (__stdcall *f)(void *), int prio) {
  unsigned id;
  eng_lock(); resetchannels(); eng_unlock();
  if (loaded && pos > 0) eng_seek((unsigned long)(pos / 1000));      /* below 0: it has not started yet */
  thread = (HANDLE)_beginthreadex(NULL, 0, f, NULL, 0, &id);
  SetThreadPriority(thread, prio);
}
const char *eng_open_midi(int dev) {
  MMRESULT r;
  closeout();
  r = midiOutOpen(&midi, (UINT)dev, 0, 0, CALLBACK_NULL);
  if (r) { midi = NULL; return r == MMSYSERR_ALLOCATED ? "This device is in use by another program" : "Cannot open this MIDI device"; }
  start(midithread, THREAD_PRIORITY_TIME_CRITICAL);
  return NULL;
}
/* reading a big file takes a while, any thread can do that part */
void *eng_read_sf(const char *file) { return tsf_load_filename(file); }
const char *eng_open_sf(void *read) {
  WAVEFORMATEX w; int i; tsf *t = read;
  if (!t) return "This is not a SoundFont (.sf2) file, or it cannot be read";
  closeout();
  sf = t;
  tsf_set_output(sf, TSF_STEREO_INTERLEAVED, RATE, 0.0f);
  tsf_set_max_voices(sf, 128);
  for (i = 0; i < 16; i++) tsf_channel_set_presetnumber(sf, i, 0, i == 9);
  memset(&w, 0, sizeof w);
  w.wFormatTag = WAVE_FORMAT_PCM; w.nChannels = 2; w.nSamplesPerSec = RATE; w.wBitsPerSample = 16; w.nBlockAlign = 4; w.nAvgBytesPerSec = RATE * 4;
  wake = CreateEvent(NULL, FALSE, FALSE, NULL);
  if (waveOutOpen(&wave, WAVE_MAPPER, &w, (DWORD)wake, 0, CALLBACK_EVENT)) { wave = NULL; closeout(); return "Cannot open the sound card"; }
  for (i = 0; i < NBUF; i++) {
    memset(&hdr[i], 0, sizeof(WAVEHDR)); hdr[i].lpData = (char *)pcm[i]; hdr[i].dwBufferLength = sizeof pcm[i];
    waveOutPrepareHeader(wave, &hdr[i], sizeof(WAVEHDR)); hdr[i].dwFlags |= WHDR_DONE;
  }
  fx_reset();
  start(wavethread, THREAD_PRIORITY_HIGHEST);
  return NULL;
}

/* ---------- loading ---------- */
static unsigned long be(const unsigned char *p, int n) { unsigned long v = 0; while (n--) v = (v << 8) | *p++; return v; }
typedef struct { unsigned char *p, *e, run; unsigned long tick; int alive; } TRK;
static unsigned long vlq(TRK *t) {
  unsigned long v = 0; unsigned char c;
  do { if (t->p >= t->e) { t->alive = 0; return v; } c = *t->p++; v = (v << 7) | (c & 127); } while (c & 128);
  return v;
}
static const char *fail(const char *s) { free(data); data = NULL; return s; }

const char *eng_load(const char *file) {
  FILE *fp; long size; unsigned char *d, *e, *p; TRK *trk; int n, i, sel, ppq; long cap = 4096;
  double us = 0, tempo = 500000, perq; unsigned long now = 0; struct midi_event_t le;

  eng_stop();
  free(data); data = NULL; free(ev); ev = NULL; nev = idx = 0;
  if ((fp = fopen(file, "rb")) == NULL) return "Cannot open this file";
  fseek(fp, 0, SEEK_END); size = ftell(fp); fseek(fp, 0, SEEK_SET);
  if (size < 22 || size > 32000000L || (data = malloc(size)) == NULL) { fclose(fp); return "This is not a MIDI file"; }
  i = fread(data, 1, size, fp) == (size_t)size; fclose(fp);
  if (!i) return fail("Cannot read this file");
  d = data; e = data + size;
  if (!memcmp(d, "RIFF", 4)) { for (p = d + 8; p < e - 14 && memcmp(p, "MThd", 4); p++) ; d = p; }
  if (e - d < 14 || memcmp(d, "MThd", 4)) return fail("This is not a MIDI file");
  n = (int)be(d + 10, 2); ppq = (int)be(d + 12, 2);
  if (ppq & 0x8000) { perq = 1e6 / ((256 - (ppq >> 8)) * (double)(ppq & 255 ? ppq & 255 : 1)); ppq = 0; }
  else if (ppq == 0) ppq = 96;
  p = d + 8 + be(d + 4, 4);
  trk = calloc(n + 1, sizeof(TRK));
  for (i = 0; i < n && p >= d && p + 8 <= e; ) {
    unsigned long l = be(p + 4, 4);
    if (!memcmp(p, "MTrk", 4)) {
      trk[i].p = p + 8; trk[i].e = (l > (unsigned long)(e - p - 8)) ? e : p + 8 + l; trk[i].alive = 1;
      trk[i].tick = vlq(&trk[i]); i++;
    }
    if (l > (unsigned long)(e - p - 8)) break;
    p += 8 + l;
  }
  n = i;
  memset(&track, 0, sizeof track);
  ev = malloc(cap * sizeof(EV));
  loud_reset();
  for (;;) {
    TRK *t; unsigned char c; EV v; double dt;
    for (sel = -1, i = 0; i < n; i++) if (trk[i].alive && (sel < 0 || trk[i].tick < trk[sel].tick)) sel = i;
    if (sel < 0) break;
    t = &trk[sel];
    if (t->p >= t->e) { t->alive = 0; continue; }
    if (t->tick > now) {
      dt = (double)(t->tick - now) * (ppq ? tempo / ppq : perq); us += dt; now = t->tick;
      if (us > 4.2e9) break;
      while (dt > 1e9) { loud_time(1000000000ul); dt -= 1e9; }
      loud_time((unsigned long)dt);
    }
    memset(&v, 0, sizeof v); v.t = (unsigned long)us;
    c = *t->p;
    if (c == 0xFF) {
      unsigned long l; int ty;
      if (t->p + 2 > t->e) { t->alive = 0; continue; }
      ty = t->p[1]; t->p += 2; l = vlq(t);
      if (l > (unsigned long)(t->e - t->p)) { t->alive = 0; continue; }
      if (ty == 0x51 && l == 3) { tempo = be(t->p, 3); if (tempo < 1) tempo = 500000; }
      if (ty == 0x2F) { t->alive = 0; continue; }
      t->p += l;
    } else if (c == 0xF0 || c == 0xF7) {
      unsigned long l; unsigned char *s = t->p; t->p++; l = vlq(t);
      if (l > (unsigned long)(t->e - t->p)) { t->alive = 0; continue; }
      if (c == 0xF0 && l > 0 && l < 8192) {       /* F0 goes right before the data, over the last byte of the length */
        v.st = 0xF0; v.sx = (t->p - 1) - data; v.sxlen = l + 1; (void)s;
        t->p[-1] = 0xF0;
      }
      t->p += l; t->run = 0;
    } else {
      int k;
      if (c & 0x80) { t->run = c; t->p++; }
      if (t->run < 0x80 || t->run >= 0xF0) { t->alive = 0; continue; }
      k = ((t->run >> 4) == 12 || (t->run >> 4) == 13) ? 1 : 2;
      if (t->p + k > t->e) { t->alive = 0; continue; }
      v.st = t->run; v.a = t->p[0] & 127; v.b = k == 2 ? t->p[1] & 127 : 0; t->p += k;
      memset(&le, 0, sizeof le); le.type = EVENT_NONE;
      switch (v.st >> 4) {
        case 9: if (v.b) { track.channelsusage |= 1 << (v.st & 15); le.type = EVENT_NOTEON; le.data.note.velocity = v.b; } else le.type = EVENT_NOTEOFF;
                le.data.note.note = v.a; le.data.note.chan = v.st & 15; break;
        case 8: le.type = EVENT_NOTEOFF; le.data.note.note = v.a; le.data.note.chan = v.st & 15; break;
        case 11: le.type = EVENT_CONTROL; le.data.control.id = v.a; le.data.control.chan = v.st & 15; le.data.control.val = v.b; break;
      }
      loud_event(&le);
    }
    if (v.st) {
      if (nev == cap) { cap *= 2; ev = realloc(ev, cap * sizeof(EV)); }
      ev[nev++] = v;
    }
    t->tick += vlq(t);
  }
  free(trk);
  if (nev == 0) return fail("There is no music in this file");
  i = loud_get(); gaindb = i > 0 ? 40 - i : 0;
  if (gaindb < -16) gaindb = -16;
  if (gaindb > 6) gaindb = 6;
  while (gaindb > 0 && loud_maxvol() * pow(10, gaindb / 40.0) > 127) gaindb--;
  endpos = ev[nev - 1].t; track.totlen = endpos / 1000000;
  eng_lock();
  ui_resetmeters(); resetchannels();
  pos = -300000; idx = 0; paused = 0; loaded = 1;     /* a short silence first */
  eng_unlock();
  return NULL;
}

void eng_stop(void) {
  eng_lock();
  if (loaded) { notesoff(); loaded = 0; }
  eng_unlock();
}
void eng_pause(int on) { eng_lock(); if (loaded) { paused = on; if (on) notesoff(); } eng_unlock(); }
unsigned long eng_pos(void) { double p; eng_lock(); p = pos; eng_unlock(); return p > 0 ? (unsigned long)(p / 1000) : 0; }
int eng_finished(void) { return loaded && !paused && idx >= nev && pos > endpos + 1200000.0; }

/* jumps to a place of the song: all that was set until there has to be set again */
void eng_seek(unsigned long ms) {
  static short cc[16][128]; short prog[16], pitch[16]; int c, i; double to = ms * 1000.0;
  eng_lock();
  if (loaded) {
    notesoff(); resetchannels();
    for (c = 0; c < 16; c++) { prog[c] = pitch[c] = -1; for (i = 0; i < 128; i++) cc[c][i] = -1; }
    for (idx = 0; idx < nev && ev[idx].t < to; idx++) {
      EV *e = &ev[idx]; c = e->st & 15;
      if (e->st == 0xF0) continue;
      if (e->st >> 4 == 12) prog[c] = e->a;
      else if (e->st >> 4 == 14) pitch[c] = e->a | (e->b << 7);
      else if (e->st >> 4 == 11) {
        if (e->a == 6 || e->a == 38 || (e->a >= 96 && e->a <= 101)) out(e->st, e->a, e->b);   /* these only make sense in order */
        else if (e->a < 120) cc[c][e->a] = e->b;
        else if (e->a == 121) { cc[c][1] = 0; cc[c][11] = 127; cc[c][64] = 0; pitch[c] = 8192; }
      }
    }
    for (c = 0; c < 16; c++) {
      for (i = 0; i < 120; i++) if (cc[c][i] >= 0) { if (i == 7) { setvol(c, cc[c][7]); ui_chanvol(c, cc[c][7]); } else out(0xB0 | c, i, cc[c][i]); }
      if (prog[c] >= 0) { out(0xC0 | c, prog[c], 0); track.chanprogs[c] = (unsigned char)prog[c]; }
      if (pitch[c] >= 0) out(0xE0 | c, pitch[c] & 127, pitch[c] >> 7);
    }
    pos = to; eng_progs = 1;
  }
  eng_unlock();
}

static void revolume(void) { int c; for (c = 0; c < 16; c++) setvol(c, chanvol[c]); }
void eng_setvolume(int p) { eng_lock(); volume = p; revolume(); eng_unlock(); }
void eng_setgain(int on) { eng_lock(); gainon = on; revolume(); eng_unlock(); }
void eng_setfx(int on) { eng_lock(); if (on && !fxon) fx_reset(); fxon = on; eng_unlock(); }
void eng_init(void) { InitializeCriticalSection(&cs); timeBeginPeriod(1); }
void eng_done(void) { eng_stop(); closeout(); timeEndPeriod(1); }
