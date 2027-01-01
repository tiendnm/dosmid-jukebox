/* DOSMid Jukebox for Windows: the window, the list screen and the controls.
 * The player screen is ui.c, the same file as in the MS-DOS version */
#include <windows.h>
#include <mmsystem.h>
#include <process.h>
#include <shlobj.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include "app.h"
#include "textscr.h"

#define A_TEXT 0x07
#define A_DIM  0x08
#define A_HI   0x0F
#define A_SEL  0x70
#define A_SEL2 0x0F
#define TOP  3
#define ROWS 19
/* icons, see ui.c */
#define G_PREV  "\xC0\x80"
#define G_PLAY  "\xC1\x81"
#define G_PAUSE "\xA0\x82"
#define G_NEXT  "\xC2\x83"
#define G_SHUF  "\xDF\xA4"

#ifndef WM_MOUSEWHEEL
#define WM_MOUSEWHEEL 0x020A
#endif

static HWND wnd;
static char exedir[MAX_PATH], cfgfile[MAX_PATH], music[MAX_PATH], sffile[MAX_PATH], mididev[40];
static enum { LIST, PLAYER, SOUND } screen;
static int pane, cc, sc, stop_, ctop, shuffle, loop, gain = 1, fx = 1, volume = 100;
static char find[24], typed[24]; static int typing;
static char msg[90];
static int *queue, nqueue, qpos, cur = -1, paused;     /* cur: the song that plays, -1 = none */
static unsigned short flags, chans;
static int scale = 1, ox, oy, dirty = 1;
#define PAD 8                 /* black frame around the picture, when the desktop has room for it */
static char sounddev[40] = "No sound";

/* ---------- settings ---------- */
static void settings(int save) {
  char l[MAX_PATH + 20], *v; FILE *fp = fopen(cfgfile, save ? "wt" : "rt");
  if (!fp) return;
  if (save) {
    fprintf(fp, "music=%s\nsoundfont=%s\nmidi=%s\nshuffle=%d\nloop=%d\ngain=%d\nreverb=%d\nvolume=%d\ncategory=%d\nsong=%d\npane=%d\n",
            music, sffile, mididev, shuffle, loop, gain, fx, volume, lib_catindex(cc), sc, pane);
  } else while (fgets(l, sizeof l, fp)) {
    l[strcspn(l, "\r\n")] = 0;
    if ((v = strchr(l, '=')) == NULL) continue;
    *v++ = 0;
    if (!strcmp(l, "music")) { strncpy(music, v, MAX_PATH - 1); }
    else if (!strcmp(l, "soundfont")) { strncpy(sffile, v, MAX_PATH - 1); }
    else if (!strcmp(l, "midi")) { strncpy(mididev, v, sizeof mididev - 1); }
    else if (!strcmp(l, "shuffle")) shuffle = atoi(v) != 0;
    else if (!strcmp(l, "loop")) { loop = atoi(v); if (loop < 0 || loop > 2) loop = 0; }
    else if (!strcmp(l, "gain")) gain = atoi(v) != 0;
    else if (!strcmp(l, "reverb")) fx = atoi(v) != 0;
    else if (!strcmp(l, "volume")) { volume = atoi(v); if (volume < 0 || volume > 100) volume = 100; }
    else if (!strcmp(l, "category")) cc = atoi(v);
    else if (!strcmp(l, "song")) sc = atoi(v);
    else if (!strcmp(l, "pane")) pane = atoi(v) != 0;
  }
  fclose(fp);
}

static const char *basename_(const char *p) { const char *q = strrchr(p, '\\'); return q ? q + 1 : p; }
static const char *shorttime(unsigned long s) { static char b[2][16]; static int n; n = !n; sprintf(b[n], "%lu:%02lu", s / 60, s % 60); return b[n]; }

/* ---------- playback ---------- */
static void title(void) {
  char t[120];
  if (cur >= 0) { sprintf(t, "%s - DOSMid Jukebox", song[cur].title); SetWindowText(wnd, t); }
  else SetWindowText(wnd, "DOSMid Jukebox");
}
static void songinfo(void) {
  if (cur < 0) return;
  ui_setsong(song[cur].title, lib_dirlabel(cur), qpos + 1, nqueue,
             loop == 1 ? song[cur].title : qpos + 1 < nqueue ? song[queue[qpos + 1]].title : (loop == 0 && nqueue > 1) ? song[queue[0]].title : "");
  ui_setmode(shuffle, loop, gain);
}
static void redraw(void) { flags = UI_REFRESH_ALL; dirty = 1; }

static int startsong(void) {
  char path[MAX_PATH * 2]; const char *e;
  lib_path(queue[qpos], path);
  e = eng_load(path);
  if (e) { sprintf(msg, "%-.30s: %-.50s", song[queue[qpos]].title, e); cur = -1; return 0; }
  cur = queue[qpos]; paused = 0;
  track.elapsedsec = 0;
  songinfo(); ui_setpause(&track, 0); title(); redraw();
  return 1;
}
static void stopsong(void) { eng_stop(); cur = -1; paused = 0; title(); if (screen == PLAYER) screen = LIST; redraw(); }

/* next (+1) or previous (-1) song of the list. Files that cannot be played are skipped */
static void step(int d) {
  int n;
  if (!nqueue) return;
  for (n = 0; n < nqueue; n++) {
    qpos += d;
    if (qpos >= nqueue) { if (loop == 2) { qpos = nqueue - 1; stopsong(); return; } qpos = 0; }
    if (qpos < 0) qpos = nqueue - 1;
    if (startsong()) return;
  }
  stopsong();
}

/* songs after this one in any order, or in the order of the list again */
static int *orig;
static void reorder(void) {
  int i, j, t, id;
  if (!nqueue) return;
  id = queue[qpos];
  memcpy(queue, orig, nqueue * sizeof(int));
  for (qpos = 0; qpos < nqueue - 1 && queue[qpos] != id; qpos++) ;
  if (shuffle) {
    queue[qpos] = queue[0]; queue[0] = id; qpos = 0;
    for (i = nqueue - 1; i > 1; i--) { j = 1 + rand() % i; t = queue[i]; queue[i] = queue[j]; queue[j] = t; }
  }
}
static void play(void) {
  int id, old = cur;
  if (!nview) return;
  id = view[sc];
  nqueue = nview;
  queue = realloc(queue, nqueue * sizeof(int)); orig = realloc(orig, nqueue * sizeof(int));
  memcpy(orig, view, nqueue * sizeof(int)); memcpy(queue, view, nqueue * sizeof(int));
  qpos = sc;
  reorder();
  screen = PLAYER;
  if (id == old) { songinfo(); redraw(); return; }       /* it is playing already: only the list changes */
  if (!startsong()) { screen = LIST; title(); redraw(); }
}
static void dopause(void) {
  if (cur < 0) return;
  paused = !paused; eng_pause(paused);
  eng_lock(); if (screen == PLAYER) ui_setpause(&track, paused); eng_unlock();
  redraw();
}
static void setvolume(int v) { volume = v < 0 ? 0 : v > 100 ? 100 : v; eng_setvolume(volume); flags |= UI_REFRESH_VOLUME; }
static void setshuffle(void) { shuffle = !shuffle; reorder(); songinfo(); redraw(); }
static void setloop(void) { loop = (loop + 1) % 3; songinfo(); redraw(); }
static void setgain(void) { gain = !gain; eng_setgain(gain); songinfo(); redraw(); }

/* ---------- sound output ---------- */
#define MAXOUT 64
static struct { char name[70]; char file[MAX_PATH]; int dev; } outp[MAXOUT];   /* dev: MIDI device, -1 SoundFont, -2 open a file */
static int nout, osel;

static void addsf(const char *file) {
  int i;
  for (i = 0; i < nout; i++) if (!stricmp(outp[i].file, file)) return;
  if (nout >= MAXOUT - 1) return;
  strcpy(outp[nout].file, file); sprintf(outp[nout].name, "%-.60s", basename_(file)); outp[nout++].dev = -1;
}
static void listout(void) {
  MIDIOUTCAPS c; UINT i, n = midiOutGetNumDevs(); WIN32_FIND_DATA f; HANDLE h; char p[MAX_PATH * 2];
  nout = 0;
  memset(outp, 0, sizeof outp);
  for (i = 0; i < n && nout < 30; i++) if (!midiOutGetDevCaps(i, &c, sizeof c)) { strcpy(outp[nout].name, c.szPname); outp[nout++].dev = i; }
  sprintf(p, "%s\\*.sf2", exedir);
  if ((h = FindFirstFile(p, &f)) != INVALID_HANDLE_VALUE) {
    do { sprintf(p, "%s\\%s", exedir, f.cFileName); addsf(p); } while (FindNextFile(h, &f));
    FindClose(h);
  }
  if (sffile[0]) addsf(sffile);
  strcpy(outp[nout].name, "Open a SoundFont file (.sf2)..."); outp[nout++].dev = -2;
}
static int isactive(int i) { return outp[i].dev == -1 ? sffile[0] && !stricmp(outp[i].file, sffile) : outp[i].dev >= 0 && !sffile[0] && !strcmp(outp[i].name, mididev); }

static void flush(void);
/* at the start, this is done while the window already works */
#define WM_SOUNDREADY (WM_USER + 1)
static volatile int loading; static int chosen;      /* chosen: by the user, not at the start */
static char readname[MAX_PATH]; static void *readsf;
static unsigned __stdcall soundthread(void *x) {
  midiOutGetNumDevs();                   /* Windows looks for its devices the first time, this can take seconds */
  if (readname[0]) readsf = eng_read_sf(readname);
  PostMessage(wnd, WM_SOUNDREADY, 0, 0);
  return 0;
}
static int loadsound(void) {
  HANDLE h; unsigned id;
  loading = dirty = 1;
  if ((h = (HANDLE)_beginthreadex(NULL, 0, soundthread, NULL, 0, &id)) == 0) { loading = 0; return 0; }
  CloseHandle(h);
  return 1;
}
static int useout(int i) {
  const char *e; HCURSOR old;
  if (outp[i].dev == -1) {
    sprintf(msg, "Loading %-.60s ...", outp[i].name); dirty = 1; flush();
    old = SetCursor(LoadCursor(NULL, IDC_WAIT));
    if (readsf && !stricmp(readname, outp[i].file)) { e = eng_open_sf(readsf); readsf = NULL; }
    else e = eng_open_sf(eng_read_sf(outp[i].file));
    SetCursor(old); msg[0] = 0;
    if (!e) { strcpy(sffile, outp[i].file); mididev[0] = 0; sprintf(sounddev, "%-.18s", outp[i].name); }
  } else {
    e = eng_open_midi(outp[i].dev);
    if (!e) { strcpy(mididev, outp[i].name); sffile[0] = 0; sprintf(sounddev, "%-.18s", outp[i].name); }
  }
  if (e) strcpy(msg, e);
  redraw();
  return e == NULL;
}
static void chooseout(void) {
  if (outp[osel].dev == -2) {
    OPENFILENAME o; char file[MAX_PATH] = "";
    memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o; o.hwndOwner = wnd; o.lpstrFile = file; o.nMaxFile = MAX_PATH;
    o.lpstrFilter = "SoundFont (*.sf2)\0*.sf2\0All files\0*.*\0"; o.lpstrTitle = "Open SoundFont";
    o.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileName(&o)) return;
    nout--; addsf(file);
    for (osel = 0; osel < nout && stricmp(outp[osel].file, file); osel++) ;
    if (osel == nout) { listout(); osel = 0; return; }
    strcpy(outp[nout].name, "Open a SoundFont file (.sf2)..."); outp[nout].file[0] = 0; outp[nout++].dev = -2;
  }
  if (outp[osel].dev == -1) {            /* a big file takes a while: the music goes on with the old sound until it is ready */
    strcpy(readname, outp[osel].file); chosen = 1;
    if (loadsound()) return;
  }
  if (useout(osel)) { sprintf(msg, "Sound: %-.60s", outp[osel].name); settings(1); }
}
static void firstout(void) {
  int i, want = -1;
  listout();
  for (i = 0; i < nout; i++) if (isactive(i)) want = i;
  if (want >= 0 && useout(want)) return;
  for (i = nout - 1; i >= 0; i--) if (outp[i].dev == -1 && i != want && useout(i)) return;      /* a SoundFont sounds better */
  for (i = 0; i < nout; i++) if (outp[i].dev >= 0 && i != want && useout(i)) { if (want < 0) msg[0] = 0; return; }
  strcpy(msg, "No MIDI device here. Press D and open a SoundFont file");
}

static void startsound(void) {
  WIN32_FIND_DATA f; HANDLE h; char p[MAX_PATH * 2];
  if (sffile[0]) strcpy(readname, sffile);
  else if (!mididev[0]) {
    sprintf(p, "%s\\*.sf2", exedir);
    if ((h = FindFirstFile(p, &f)) != INVALID_HANDLE_VALUE) { sprintf(p, "%s\\%s", exedir, f.cFileName); strcpy(readname, p); FindClose(h); }
  }
  if (!loadsound()) firstout();
}
/* the thread is done */
static void soundready(void) {
  int i;
  loading = 0; dirty = 1;
  if (!chosen) { firstout(); return; }
  chosen = 0;
  if (!readsf) { strcpy(msg, "This is not a SoundFont (.sf2) file, or there is not enough memory"); return; }
  for (i = 0; i < nout && stricmp(outp[i].file, readname); i++) ;
  if (i < nout && useout(i)) { sprintf(msg, "Sound: %-.60s", outp[i].name); settings(1); }
}

/* ---------- list ---------- */
static void build(void) { lib_view(cc, find); if (sc >= nview) sc = nview - 1; if (sc < 0) sc = 0; dirty = 1; }
static void loadmusic(void) {
  stopsong(); nqueue = 0;
  find[0] = 0; typing = 0;
  lib_load(music);
  if (cc < 0 || cc >= ncat || cat[cc].dir == -2) cc = sc = 0;
  build();
  if (!nview && cc == 0) { for (cc = 0; cc < ncat - 1 && (cat[cc].dir == -2 || !nview); ) { cc++; build(); } if (!nview) { cc = 0; build(); } }
}
/* files from the Explorer. When several are chosen there, Windows can send them one by one */
static void openfiles(char **path, int n) {
  static DWORD last; static int any; int c, append = any && GetTickCount() - last < 1500;
  HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
  c = lib_open(path, n, append);
  SetCursor(old);
  typing = 0; msg[0] = 0;
  if (c < 0) { strcpy(msg, "No MIDI files there"); if (screen == PLAYER) screen = LIST; redraw(); return; }
  last = GetTickCount(); any = 1;
  find[0] = 0; cc = c; pane = 1;
  if (append && cur >= 0) {                  /* more songs for the list that plays */
    int id = cur;
    build(); for (sc = 0; sc < nview - 1 && view[sc] != id; sc++) ;
  } else { sc = stop_ = 0; build(); }
  play();
}
#define OPENMAGIC 0x444A4B42ul               /* between two copies of this program */
static void opentext(char *t, unsigned long len) {     /* names one after another, each ends with 0 */
  char *name[256]; int n = 0; char *e = t + len;
  for (; t < e && *t && n < 256; t += strlen(t) + 1) name[n++] = t;
  if (n) openfiles(name, n);
}
static char *cmdfiles(unsigned long *len) {
  static char b[16384]; char p[MAX_PATH], *f; int i;
  *len = 0;
  for (i = 1; i < __argc; i++) if (GetFullPathName(__argv[i], MAX_PATH, p, &f) && *len + strlen(p) + 2 < sizeof b) { strcpy(b + *len, p); *len += strlen(p) + 1; }
  b[*len] = 0;
  return b;
}

static int CALLBACK browsecb(HWND h, UINT m, LPARAM l, LPARAM d) {
  if (m == BFFM_INITIALIZED && music[0]) SendMessage(h, BFFM_SETSELECTION, TRUE, (LPARAM)music);
  return 0;
}
static void choosemusic(void) {
  BROWSEINFO b; LPITEMIDLIST id; char p[MAX_PATH], old[MAX_PATH]; IMalloc *m;
  memset(&b, 0, sizeof b);
  b.hwndOwner = wnd; b.pszDisplayName = p; b.ulFlags = BIF_RETURNONLYFSDIRS; b.lpfn = browsecb;
  b.lpszTitle = "Choose the music folder. Each folder inside of it becomes a category.";
  if ((id = SHBrowseForFolder(&b)) == NULL) return;
  if (SHGetPathFromIDList(id, p)) {
    strcpy(old, music); strcpy(music, p); cc = sc = pane = 0;
    loadmusic();
    if (!nsong) sprintf(msg, "No MIDI files in %-.60s", p);
    settings(1);
  }
  if (SHGetMalloc(&m) == NOERROR) { m->lpVtbl->Free(m, id); m->lpVtbl->Release(m); }
}
static void movecat(int d) {
  int n = cc + d;
  if (!ncat) return;
  if (n < 0) n = 0;
  if (n >= ncat) n = ncat - 1;
  if (cat[n].dir == -2) n += d < 0 ? -1 : 1;
  if (n >= ncat) n = ncat - 1;
  if (n < 0) n = 0;
  if (n != cc || find[0]) { cc = n; find[0] = 0; sc = stop_ = 0; build(); }
}
static void movesong(int d) { sc += d; if (sc >= nview) sc = nview - 1; if (sc < 0) sc = 0; }

static void clearfind(void) { find[0] = 0; sc = stop_ = 0; build(); }
static void favorite(void) {
  int id;
  if (!nview) return;
  id = view[sc];
  if (!lib_togglefav(id)) { strcpy(msg, music[0] ? "Cannot write the favorites list" : "Favorites need a music folder. Press O to choose one"); return; }
  sprintf(msg, "%s: %s", song[id].fav ? "Added to favorites" : "Removed from favorites", song[id].title);
  build();
}

/* ---------- drawing of the list and sound screens ---------- */
static void hline(int y) { char b[81]; memset(b, 0xC4, 80); b[80] = 0; scr_put(0, y, b, 80, A_DIM); }

/* keys bright, actions grey. What is under the mouse is found again from these places */
static struct { int x, w, key; } hot[10]; static int nhot;
static int keys(int x, const char *k, const char *t, int key) {
  hot[nhot].x = x; hot[nhot].w = strlen(k) + 1 + strlen(t); hot[nhot++].key = key;
  scr_put(x, 24, k, strlen(k), A_HI); x += strlen(k) + 1;
  scr_put(x, 24, t, strlen(t), A_TEXT);
  return x + strlen(t) + 3;
}

static void draw_playing(void) {       /* line 23: the song that plays, while you look for another */
  char b[90]; int p = (int)(eng_pos() / 1000);
  scr_put(0, 23, "", 80, A_TEXT);
  if (typing) { sprintf(b, "Find title: %s_", typed); scr_put(2, 23, b, 78, A_HI); return; }
  if (msg[0]) { scr_put(2, 23, msg, 78, A_HI); return; }
  if (loading) { scr_put(2, 23, "Loading the sound of the instruments ...", 60, A_DIM); return; }
  if (cur < 0) { sprintf(b, "Sound: %s", sffile[0] ? basename_(sffile) : mididev[0] ? mididev : "none"); scr_put(2, 23, b, 60, A_DIM); return; }
  scr_put(2, 23, paused ? G_PAUSE : G_PLAY, 2, A_HI);
  scr_put(5, 23, song[cur].title, strlen(song[cur].title), A_HI);
  sprintf(b, "%s / %s", shorttime(p), shorttime(track.totlen));
  scr_put(53, 23, b, strlen(b), A_TEXT);
  scr_put(69, 23, G_PREV, 2, A_TEXT); scr_put(73, 23, paused ? G_PLAY : G_PAUSE, 2, A_TEXT); scr_put(77, 23, G_NEXT, 2, A_TEXT);
}
static void draw_list(void) {
  int i, k, a, d, x, m = (int)(viewsecs / 60); char b[120]; SONG *s;
  scr_put(0, 0, "", 80, A_TEXT); scr_put(0, 1, "", 80, A_TEXT);
  scr_put(2, 1, "DOSMID JUKEBOX", 14, A_HI);
  if (find[0]) sprintf(b, "Find \"%s\": %d song%s", find, nview, nview == 1 ? "" : "s");
  else sprintf(b, "%s: %d song%s", ncat ? cat[cc].label : "", nview, nview == 1 ? "" : "s");
  if (m >= 60) sprintf(b + strlen(b), ", %d h %d min", m / 60, m % 60); else if (m) sprintf(b + strlen(b), ", %d min", m);
  if (nsong) scr_put(78 - strlen(b), 1, b, strlen(b), A_TEXT);
  hline(2); hline(22);
  if (cc < ctop) ctop = cc;
  if (cc >= ctop + ROWS) ctop = cc - ROWS + 1;
  if (sc < stop_) stop_ = sc;
  if (sc >= stop_ + ROWS) stop_ = sc - ROWS + 1;
  if (stop_ < 0) stop_ = 0;
  for (i = 0; i < ROWS; i++) {
    k = ctop + i;
    if (nsong && k < ncat) sprintf(b, "  %-.17s", cat[k].label); else b[0] = 0;
    a = A_TEXT;
    if (nsong && k == cc && !find[0]) a = pane == 0 ? A_SEL : A_SEL2;
    scr_put(0, TOP + i, b, LW, a);
    scr_put(LW, TOP + i, "\xB3", 1, A_DIM);
    k = stop_ + i; a = A_TEXT; d = A_DIM;
    if (k < nview) {
      s = &song[view[k]];
      if (k == sc) { a = pane == 1 ? A_SEL : A_SEL2; d = pane == 1 ? A_SEL : A_DIM; }
      if (view[k] == cur) { scr_put(LW + 1, TOP + i, "  " G_PLAY, 5, pane == 1 && k == sc ? A_SEL : A_HI); }
      else { sprintf(b, " %3d", k + 1); scr_put(LW + 1, TOP + i, b, 5, d); }
      scr_put(LW + 6, TOP + i, s->title, TITLEW, a);
      scr_put(LW + 6 + TITLEW, TOP + i, s->fav ? " *" : "", 2, a);
      if (s->secs) sprintf(b, "%5s", shorttime(s->secs)); else b[0] = 0;
      scr_put(LW + 8 + TITLEW, TOP + i, b, 5, d);
      scr_put(LW + 13 + TITLEW, TOP + i, "", 80 - (LW + 13 + TITLEW), k == sc && pane == 1 ? A_SEL : A_TEXT);
    } else {
      b[0] = 0;
      if (!nsong && i == 1) strcpy(b, "   No songs yet. Press O and choose your music folder");
      else if (!nsong && i == 3) strcpy(b, "   Each folder inside of it becomes a category");
      else if (!nsong && i == 5) strcpy(b, "   Or drop MIDI files, folders or playlists (.m3u) here");
      else if (nsong && nview == 0 && i == 1)
        strcpy(b, find[0] ? "   No songs found" : cc == 0 ? "   No favorites yet. Select a song and press F" : "   Empty");
      scr_put(LW + 1, TOP + i, b, 79 - LW, A_DIM);
    }
  }
  draw_playing();
  scr_put(0, 24, "", 80, A_TEXT); nhot = 0;
  x = keys(2, "Enter", "play", 13); x = keys(x, "F", "favorite", 'F'); x = keys(x, "/", "find", '/');
  scr_put(x, 24, G_SHUF, 2, shuffle ? A_HI : A_DIM); scr_put(x + 3, 24, "S", 1, A_HI);
  hot[nhot].x = x; hot[nhot].w = 4; hot[nhot++].key = 'S'; x += 7;
  x = keys(x, "D", "sound", 'D'); x = keys(x, "O", "folder", 'O');
  if (find[0] || cur >= 0) keys(find[0] ? 69 : 68, "Esc", find[0] ? "clear" : "player", 27);
}
static void draw_sound(void) {
  int i; char b[100];
  for (i = 0; i < 25; i++) scr_put(0, i, "", 80, A_TEXT);
  scr_put(2, 1, "SOUND OUTPUT", 12, A_HI); hline(2); hline(22);
  for (i = 0; i < nout && i < ROWS; i++) {
    sprintf(b, "  %s  %-.60s", isactive(i) ? "*" : " ", outp[i].name);
    scr_put(0, TOP + i, b, 68, i == osel ? A_SEL : A_TEXT);
    scr_put(68, TOP + i, outp[i].dev >= 0 ? "MIDI" : outp[i].dev == -1 ? "SoundFont" : "", 12, i == osel ? A_SEL : A_DIM);
  }
  if (loading) scr_put(2, 23, "Loading the sound of the instruments ...", 76, A_HI);
  else if (msg[0]) scr_put(2, 23, msg, 78, A_HI);
  else scr_put(2, 23, "Copy .sf2 files next to this program to see them here", 77, A_DIM);
  nhot = 0; i = keys(2, "Enter", "choose", 13);
  if (sffile[0]) keys(i, "R", fx ? "reverb and chorus: on" : "reverb and chorus: off", 'R'); keys(70, "Esc", "back", 27);
}

/* ---------- window ---------- */
static void flush(void) {
  int a, b; RECT r;
  static int shownsec = -1;
  if (screen == PLAYER && cur >= 0) {
    unsigned long t = eng_pos() / 1000;
    eng_lock();
    if (t > track.totlen) t = track.totlen;
    if (t != track.elapsedsec) { track.elapsedsec = t; flags |= UI_REFRESH_TIME; }
    if (eng_progs) { eng_progs = 0; flags |= UI_REFRESH_PROGS; }
    if (flags) ui_draw(&track, &flags, &chans, sounddev, 0, volume);
    while (ui_tick(&track, timeGetTime() * 1000ul)) ;
    eng_unlock();
  } else if (dirty) { if (screen == SOUND) draw_sound(); else draw_list(); }
  else if (screen == LIST && cur >= 0 && (int)(eng_pos() / 1000) != shownsec) { shownsec = (int)(eng_pos() / 1000); draw_playing(); }
  dirty = 0;
  if (scr_update(&a, &b)) {
    r.left = ox; r.right = ox + SCR_W * scale; r.top = oy + a * 16 * scale; r.bottom = oy + b * 16 * scale;
    InvalidateRect(wnd, &r, FALSE); UpdateWindow(wnd);
  }
}


static void command(int k) {     /* letters and control characters */
  int old = screen;
  k = toupper(k);
  if (typing) {
    int n = strlen(typed);
    if (k == 27) typing = 0;
    else if (k == 13) { typing = 0; strcpy(find, typed); sc = stop_ = 0; if (find[0]) pane = 1; build(); }
    else if (k == 8) { if (n) typed[n-1] = 0; }
    else if (k >= ' ' && k < 127 && n < 22) { typed[n] = (char)k; typed[n+1] = 0; }
    dirty = 1;
    return;
  }
  msg[0] = 0; dirty = 1;
  switch (k) {
    case ' ': dopause(); return;
    case '+': case '=': setvolume(volume + 5); if (screen != PLAYER) sprintf(msg, "Volume %d%%", volume); return;
    case '-': setvolume(volume - 5); if (screen != PLAYER) sprintf(msg, "Volume %d%%", volume); return;
    case 'S': setshuffle(); return;
  }
  if (screen == SOUND) {
    if (k == 27) { screen = LIST; }
    else if (k == 13) { if (!loading) chooseout(); }
    else if (k == 'R') { fx = !fx; eng_setfx(fx); settings(1); }
  } else if (screen == PLAYER) switch (k) {
    case 27: screen = LIST; break;
    case 13: case 'N': step(1); break;
    case 8: case 'P': step(-1); break;
    case 'L': setloop(); break;
    case 'G': setgain(); break;
  } else switch (k) {
    case 9: pane = !pane; break;
    case 13: if (nsong) play(); break;
    case 'F': favorite(); break;
    case '/': if (nsong) { typing = 1; typed[0] = 0; } break;
    case 'D': if (loading) break;
              listout(); for (osel = nout - 1; osel > 0 && !isactive(osel); osel--) ; screen = SOUND; break;
    case 'O': choosemusic(); break;
    case 'L': setloop(); sprintf(msg, "Loop: %s", loop == 0 ? "all songs of the list" : loop == 1 ? "one song" : "off"); break;
    case 'G': setgain(); sprintf(msg, "Gain: %s", gain ? "on, all songs about as loud" : "off"); break;
    case 27: if (find[0]) clearfind(); else if (cur >= 0) screen = PLAYER; break;
  }
  if (screen != old) redraw();
}
static int navkey(int k) {
  if (typing) return 0;
  if (screen == PLAYER) {
    unsigned long p = eng_pos();
    if (k == VK_LEFT) eng_seek(p > 5000 ? p - 5000 : 0);
    else if (k == VK_RIGHT) { if (p / 1000 + 5 < track.totlen) eng_seek(p + 5000); }
    else if (k == VK_UP) setvolume(volume + 5);
    else if (k == VK_DOWN) setvolume(volume - 5);
    else return 0;
    return 1;
  }
  if (screen == SOUND) {
    if (k == VK_UP && osel > 0) osel--;
    else if (k == VK_DOWN && osel < nout - 1) osel++;
    else return 0;
  } else switch (k) {
    case VK_UP: if (pane) movesong(-1); else movecat(-1); break;
    case VK_DOWN: if (pane) movesong(1); else movecat(1); break;
    case VK_PRIOR: if (pane) movesong(-ROWS); else movecat(-ROWS); break;
    case VK_NEXT: if (pane) movesong(ROWS); else movecat(ROWS); break;
    case VK_HOME: if (pane) movesong(-nsong); else movecat(-ncat); break;
    case VK_END: if (pane) movesong(nsong); else movecat(ncat); break;
    case VK_LEFT: pane = 0; break;
    case VK_RIGHT: pane = 1; break;
    default: return 0;
  }
  msg[0] = 0; dirty = 1;
  return 1;
}

static int in(int x, int a, int b) { return x >= a && x <= b; }
static void click(int px, int py, int dbl) {
  int x, y, i;
  px -= ox; py -= oy;
  if (px < 0 || py < 0) return;
  x = px / (8 * scale); y = py / (16 * scale);
  if (x > 79 || y > 24) return;
  if (screen == PLAYER) {
    if (y == 21 && in(x, 12, 71)) { eng_seek((unsigned long)((px / (double)scale - 96) / 480 * track.totlen * 1000)); return; }
    if (y == 23) {
      if (in(x, 2, 5)) command('S'); else if (in(x, 24, 30)) command(8); else if (in(x, 36, 43)) command(' ');
      else if (in(x, 49, 56)) command(13); else if (in(x, 73, 78)) command('L');
    } else if (y == 24) {
      if (in(x, 2, 5)) command('+'); else if (in(x, 6, 7)) command('-'); else if (in(x, 38, 41)) command('G'); else if (in(x, 70, 77)) command(27);
    }
    return;
  }
  if (typing) command(27);
  if (y == 24) { for (i = 0; i < nhot; i++) if (in(x, hot[i].x, hot[i].x + hot[i].w - 1)) { command(hot[i].key); return; } return; }
  if (screen == SOUND) {
    if (y >= TOP && y - TOP < nout) { osel = y - TOP; msg[0] = 0; dirty = 1; if (dbl && !loading) chooseout(); }
    return;
  }
  if (y == 23 && cur >= 0 && !msg[0]) {
    if (in(x, 68, 71)) step(-1); else if (in(x, 72, 75)) dopause(); else if (in(x, 76, 79)) step(1);
    else if (x < 66) command(27);
    dirty = 1;
    return;
  }
  msg[0] = 0; dirty = 1;
  if (y < TOP || y >= TOP + ROWS || !nsong) return;
  if (x < LW) {
    i = ctop + y - TOP;
    if (i < ncat && cat[i].dir != -2) { pane = 0; if (i != cc || find[0]) { cc = i; find[0] = 0; sc = stop_ = 0; build(); } }
  } else if (x > LW) {
    i = stop_ + y - TOP;
    if (i < nview) { pane = 1; sc = i; if (dbl) command(13); }
  }
}
static void wheel(int up) {
  if (screen == PLAYER) setvolume(volume + (up ? 5 : -5));
  else if (screen == LIST && !typing) {
    POINT p; GetCursorPos(&p); ScreenToClient(wnd, &p);
    if ((p.x - ox) / (8 * scale) < LW) movecat(up ? -1 : 1); else { pane = 1; movesong(up ? -3 : 3); }
    msg[0] = 0; dirty = 1;
  }
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  PAINTSTRUCT ps; RECT r;
  switch (m) {
    case WM_TIMER:
      if (eng_finished()) { if (loop == 1) startsong(); else step(1); }
      flush();
      return 0;
    case WM_DROPFILES: {
      HDROP d = (HDROP)w; static char names[256][MAX_PATH]; char *p[256]; int i, n = DragQueryFile(d, 0xFFFFFFFFul, NULL, 0);
      if (n > 256) n = 256;
      for (i = 0; i < n; i++) { DragQueryFile(d, i, names[i], MAX_PATH); p[i] = names[i]; }
      DragFinish(d); SetForegroundWindow(h);
      if (n) openfiles(p, n);
      flush();
      return 0;
    }
    case WM_COPYDATA: {
      COPYDATASTRUCT *c = (COPYDATASTRUCT *)l; static char b[16386];
      if (c->dwData != OPENMAGIC || c->cbData > 16384) return 0;
      memcpy(b, c->lpData, c->cbData); b[c->cbData] = b[c->cbData + 1] = 0;
      opentext(b, c->cbData); flush();
      return 1;
    }
    case WM_SOUNDREADY: soundready(); flush(); return 0;
    case WM_PAINT: BeginPaint(h, &ps); scr_paint(ps.hdc, ox, oy, scale); EndPaint(h, &ps); return 0;
    case WM_ERASEBKGND:          /* only what is around the picture */
      GetClientRect(h, &r); ExcludeClipRect((HDC)w, ox, oy, ox + SCR_W * scale, oy + SCR_H * scale);
      FillRect((HDC)w, &r, GetStockObject(BLACK_BRUSH)); SelectClipRgn((HDC)w, NULL);
      return 1;
    case WM_SIZE:
      if (w == SIZE_MINIMIZED) return 0;
      scale = LOWORD(l) / SCR_W; if (HIWORD(l) / SCR_H < scale) scale = HIWORD(l) / SCR_H;
      if (scale < 1) scale = 1;
      ox = ((int)LOWORD(l) - SCR_W * scale) / 2; oy = ((int)HIWORD(l) - SCR_H * scale) / 2;
      if (ox < 0) ox = 0;
      if (oy < 0) oy = 0;
      InvalidateRect(h, NULL, TRUE);
      return 0;
    case WM_GETMINMAXINFO:
      r.left = r.top = 0; r.right = SCR_W; r.bottom = SCR_H; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
      ((MINMAXINFO *)l)->ptMinTrackSize.x = r.right - r.left; ((MINMAXINFO *)l)->ptMinTrackSize.y = r.bottom - r.top;
      return 0;
    case WM_KEYDOWN: if (navkey((int)w)) { flush(); return 0; } break;
    case WM_CHAR: command((int)w & 255); flush(); return 0;
    case WM_LBUTTONDOWN: click((short)LOWORD(l), (short)HIWORD(l), 0); flush(); return 0;
    case WM_LBUTTONDBLCLK: click((short)LOWORD(l), (short)HIWORD(l), 1); flush(); return 0;
    case WM_MOUSEWHEEL: wheel((short)HIWORD(w) > 0); flush(); return 0;
    case WM_DESTROY: KillTimer(h, 1); eng_done(); settings(1); PostQuitMessage(0); return 0;
  }
  return DefWindowProc(h, m, w, l);
}

int PASCAL WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show) {
  WNDCLASS c; MSG m; RECT r, d; char *p; int s; HMODULE u;
  typedef BOOL (WINAPI *DPI)(void); DPI dpi;
  unsigned long flen; char *fnames = cmdfiles(&flen);
  if ((wnd = FindWindow("DOSMidJukebox", NULL)) != NULL) {       /* it is open already: that one plays the files */
    COPYDATASTRUCT cd; cd.dwData = OPENMAGIC; cd.cbData = flen; cd.lpData = fnames;
    if (IsIconic(wnd)) ShowWindow(wnd, SW_RESTORE);
    SetForegroundWindow(wnd);
    if (flen) SendMessage(wnd, WM_COPYDATA, 0, (LPARAM)&cd);
    return 0;
  }
  GetModuleFileName(NULL, exedir, MAX_PATH); if ((p = strrchr(exedir, '\\')) != NULL) *p = 0;
  sprintf(cfgfile, "%s\\DOSMidJukebox.cfg", exedir);
  u = GetModuleHandle("USER32"); dpi = (DPI)GetProcAddress(u, "SetProcessDPIAware"); if (dpi) dpi();
  SetErrorMode(SEM_FAILCRITICALERRORS);        /* a playlist can name a drive that has no disk */
  srand((unsigned)time(NULL));
  settings(0);
  scr_init(); ui_init();
  eng_init(); eng_setvolume(volume); eng_setgain(gain); eng_setfx(fx);

  memset(&c, 0, sizeof c);
  c.style = CS_DBLCLKS; c.lpfnWndProc = proc; c.hInstance = inst; c.hCursor = LoadCursor(NULL, IDC_ARROW);
  c.hIcon = LoadIcon(inst, MAKEINTRESOURCE(1)); c.lpszClassName = "DOSMidJukebox";
  RegisterClass(&c);
  SystemParametersInfo(SPI_GETWORKAREA, 0, &d, 0);
  for (s = 4; s > 1; s--) {              /* the biggest picture that leaves some room on the desktop */
    r.left = r.top = 0; r.right = (SCR_W + 2 * PAD) * s; r.bottom = (SCR_H + 2 * PAD) * s; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    if ((r.right - r.left) * 10 <= (d.right - d.left) * 9 && (r.bottom - r.top) * 10 <= (d.bottom - d.top) * 9) break;
  }
  r.left = r.top = 0; r.right = (SCR_W + 2 * PAD) * s; r.bottom = (SCR_H + 2 * PAD) * s; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
  r.right -= r.left; r.bottom -= r.top;
  if (r.right > d.right - d.left) r.right = d.right - d.left;
  s = d.left + (d.right - d.left - r.right) / 2; if (s < d.left) s = d.left;
  r.left = d.top + (d.bottom - d.top - r.bottom) / 2; if (r.left < d.top) r.left = d.top;
  wnd = CreateWindow("DOSMidJukebox", "DOSMid Jukebox", WS_OVERLAPPEDWINDOW, s, r.left, r.right, r.bottom, NULL, NULL, inst, NULL);
  if (!wnd) return 1;
  if (music[0]) loadmusic();
  ShowWindow(wnd, show); flush();
  startsound();
  SetTimer(wnd, 1, 15, NULL);
  DragAcceptFiles(wnd, TRUE);
  if (flen) { opentext(fnames, flen); flush(); }
  else if (!music[0]) choosemusic();
  while (GetMessage(&m, NULL, 0, 0)) { TranslateMessage(&m); DispatchMessage(&m); }
  return 0;
}
