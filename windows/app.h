/* Things shared by the parts of DOSMid Jukebox for Windows */
#ifndef app_h_sentinel
#define app_h_sentinel
#include <windows.h>

void scr_paint(HDC dc, int x, int y, int scale);

/* ---------- library.c: songs, categories, playlists ---------- */
#define TITLEW  45
#define LW      20          /* width of the left column */
typedef struct { char *file; char title[TITLEW + 1]; int secs; int dir; int fav; } SONG;
typedef struct { char label[LW]; char file[MAX_PATH]; int dir; } CAT;   /* dir: folder, -1 = playlist, -2 = gap, -3 = opened files */
extern SONG *song;
extern int nsong;
extern CAT *cat;
extern int ncat;
extern int *view, nview;       /* songs of the category that is on screen */
extern long viewsecs;
int lib_load(const char *music);                     /* returns the number of songs */
void lib_view(int c, const char *find);              /* fills view[] */
void lib_path(int id, char *out);                    /* full name of a song */
const char *lib_dirlabel(int id);
/* files, folders or playlists from anywhere go to a category of their own. Returns its number, -1 if there is no music */
int lib_open(char **path, int n, int append);
int lib_catindex(int c);                             /* number of a category without that one */
int lib_togglefav(int id);                           /* returns 0 on failure */

/* ---------- engine.c: playback ---------- */
#include "ui.h"
extern struct trackinfodata track;                   /* what the player screen shows */
extern volatile int eng_progs;                       /* set when an instrument has changed */
void eng_init(void);
void eng_done(void);
void eng_lock(void);
void eng_unlock(void);
const char *eng_open_midi(int dev);                  /* -1 = MIDI Mapper. returns NULL or an error */
void *eng_read_sf(const char *file);                 /* the slow part, NULL if it fails */
const char *eng_open_sf(void *read);
const char *eng_load(const char *file);              /* loads and plays a song */
void eng_stop(void);
void eng_pause(int on);
void eng_seek(unsigned long ms);
unsigned long eng_pos(void);                         /* ms */
int eng_finished(void);
void eng_setvolume(int percent);
void eng_setgain(int on);
void eng_setfx(int on);          /* reverb and chorus of the SoundFont synthesizer */
#endif
