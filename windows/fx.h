/* Reverb and chorus, for 44100 Hz */
#ifndef fx_h_sentinel
#define fx_h_sentinel
void fx_reset(void);
/* adds the reverb of rev[] and the chorus of cho[] (one channel each) to out[] (stereo) */
void fx_run(const float *rev, const float *cho, float *out, int n);
#endif
