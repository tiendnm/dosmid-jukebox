/* Reverb and chorus for the built-in synthesizer of DOSMid Jukebox for Windows,
 * in the spirit of the "Hall 2" and "Chorus 3" that Sound Blaster AWE cards use by default.
 * The reverb is the well known Schroeder/Moorer network of comb and allpass filters */
#include <math.h>
#include <string.h>
#include "fx.h"

#define COMBS 8
#define ALLS  4
#define MAXLEN 1700
#define PRE  1024                 /* ring for the delay before the reverb starts */
#define PREDELAY 882              /* 20 ms */
#define CHLEN 2048

static const int comblen[COMBS] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
static const int alllen[ALLS] = {556, 441, 341, 225};
static float comb[2][COMBS][MAXLEN], low[2][COMBS], all[2][ALLS][600], pre[PRE], ch[CHLEN];
static int cpos[2][COMBS], apos[2][ALLS], ppos, chpos;
static double phase;

void fx_reset(void) {
  memset(comb, 0, sizeof comb); memset(low, 0, sizeof low); memset(all, 0, sizeof all);
  memset(pre, 0, sizeof pre); memset(ch, 0, sizeof ch);
}

void fx_run(const float *rev, const float *cho, float *out, int n) {
  int i, s, k;
  /* chorus: two copies whose delay goes slowly up and down, a quarter of a turn apart */
  double w = 2 * 3.14159265 * 0.45 / 44100;
  float d[2], dd[2];
  d[0] = (float)(620 + 260 * sin(phase)); d[1] = (float)(620 + 260 * cos(phase));
  phase += w * n; if (phase > 6.28318531) phase -= 6.28318531;
  dd[0] = (float)((620 + 260 * sin(phase)) - d[0]) / n; dd[1] = (float)((620 + 260 * cos(phase)) - d[1]) / n;
  for (i = 0; i < n; i++) {
    float c[2], in, v, y;
    for (s = 0; s < 2; s++) {
      int di = (int)d[s]; float f = d[s] - di;
      c[s] = ch[(chpos - di) & (CHLEN - 1)] * (1 - f) + ch[(chpos - di - 1) & (CHLEN - 1)] * f;
      d[s] += dd[s];
      out[i * 2 + s] += c[s] * 0.7f;
    }
    ch[chpos] = cho[i] + (c[0] + c[1]) * 0.05f;
    chpos = (chpos + 1) & (CHLEN - 1);

    pre[ppos] = rev[i] + (c[0] + c[1]) * 0.1f + 1e-12f;   /* never exactly silent: tiny numbers are slow on a PC */
    in = pre[(ppos - PREDELAY) & (PRE - 1)] * 0.012f;
    ppos = (ppos + 1) & (PRE - 1);
    for (s = 0; s < 2; s++) {
      y = 0;
      for (k = 0; k < COMBS; k++) {
        float *p = &comb[s][k][cpos[s][k]];
        v = *p; y += v;
        low[s][k] = v * 0.72f + low[s][k] * 0.28f;         /* high notes fade sooner, as in a real hall */
        *p = in + low[s][k] * 0.88f;
        if (++cpos[s][k] >= comblen[k] + s * 23) cpos[s][k] = 0;
      }
      for (k = 0; k < ALLS; k++) {
        float *p = &all[s][k][apos[s][k]];
        v = *p; *p = y + v * 0.5f; y = v - y;
        if (++apos[s][k] >= alllen[k] + s * 23) apos[s][k] = 0;
      }
      out[i * 2 + s] += y;
    }
  }
}
