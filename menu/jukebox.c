/* JUKEBOX - song browser of DOSMid Jukebox (MS-DOS)
 * LISTEN.BAT reads the exit code and starts the player:
 *   1 = PLAYER.EXE (DOSMid engine), 2 = Open Cubic Player, 0 = quit, 9 = error
 * Build: wcl -cc -bt=dos -mc -0 -os -wx -k4096 jukebox.c -fe=JUKEBOX.EXE
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dos.h>
#include <conio.h>
#include <time.h>
#include <i86.h>

static char home[80];                      /* folder of JUKEBOX.EXE, with trailing backslash */
static char MUSIC[64]   = "C:\\MIDI";      /* these four can be set in JUKEBOX.INI */
static char LISTS[64]   = "C:\\JUKEBOX";
static char FAVFILE[80] = "C:\\JUKEBOX\\FAVORITE.M3U";
static char OCPEXE[80]  = "C:\\OPENCP\\CP.EXE";
static char TMPLIST[96], TMPINFO[96], CFGFILE[96], PLAYER[96], PLAYCFG[96];

#define MAXLABEL 40
#define MAXLIST  10
#define MAXSONG 600
#define MAXDIR  32
#define MAXCAT  40
#define ROWS    19
#define TOP     3
#define LW      20          /* width of the left column */
#define TITLEW  45

#define A_TEXT  0x07
#define A_DIM   0x08
#define A_HI    0x0F
#define A_SEL   0x70
#define A_SEL2  0x0F

typedef struct { char file[13]; char title[TITLEW+1]; int secs; unsigned char dir; unsigned char fav; } SONG;
typedef struct { char label[LW]; char m3u[13]; int dir; int count; } CAT;

static SONG *song[MAXSONG];
static int nsong;
static char dirs[MAXDIR][13];
static int ndir;
static CAT cat[MAXCAT];
static int ncat;
static int view[MAXSONG], nview;
static long viewsecs;
static int cc, ctop, sc, stop_, pane = 0;
static int engine = 0, shuffle = 0;
static char find[24];
static char msg[80];
static char far *vram = (char far *)MK_FP(0xB800, 0);

static struct { char key[13]; char text[LW]; } label[MAXLABEL], list[MAXLIST];
static int nlabel, nlist;

/* ---------- screen ---------- */
static void put(int x, int y, const char *s, int w, int a) {
  char far *p = vram + (y * 80 + x) * 2;
  while (w-- > 0 && x++ < 80) { *p++ = *s ? *s++ : ' '; *p++ = (char)a; }
}
static void hline(int y) {
  char far *p = vram + y * 160; int i;
  for (i = 0; i < 80; i++) { *p++ = (char)0xC4; *p++ = A_DIM; }
}
static void screen_init(void) {
  union REGS r;
  r.w.ax = 0x0003; int86(0x10, &r, &r);
  r.w.ax = 0x0100; r.w.cx = 0x2000; int86(0x10, &r, &r);
}
static void screen_done(void) {
  union REGS r;
  r.w.ax = 0x0003; int86(0x10, &r, &r);
}

/* ---------- library ---------- */
static int exists(const char *f) {
  unsigned a; return _dos_getfileattr(f, &a) == 0;
}
static void chomp(char *s) {
  int n = strlen(s);
  while (n && (unsigned char)s[n-1] <= ' ') s[--n] = 0;
}
static char *trim(char *p) {
  while (*p == ' ' || *p == '\t') p++;
  chomp(p);
  return p;
}
static void copy(char *d, const char *t, int size) {
  strncpy(d, t, size - 1); d[size - 1] = 0;
}
/* JUKEBOX.INI: music=, lists=, favorites=, ocp=, label FOLDER=text, list FILE.M3U=text */
static void load_ini(void) {
  char path[128], line[128], *k, *v; FILE *fp;
  sprintf(path, "%sJUKEBOX.INI", home);
  if ((fp = fopen(path, "rt")) == NULL) return;
  while (fgets(line, sizeof line, fp)) {
    k = trim(line);
    if (*k == ';' || (v = strchr(k, '=')) == NULL) continue;
    *v++ = 0; v = trim(v); chomp(k);
    if (!stricmp(k, "music")) copy(MUSIC, strupr(v), sizeof MUSIC);
    else if (!stricmp(k, "lists")) copy(LISTS, strupr(v), sizeof LISTS);
    else if (!stricmp(k, "favorites")) copy(FAVFILE, strupr(v), sizeof FAVFILE);
    else if (!stricmp(k, "ocp")) copy(OCPEXE, strupr(v), sizeof OCPEXE);
    else if (!strnicmp(k, "label ", 6) && nlabel < MAXLABEL) {
      copy(label[nlabel].key, strupr(trim(k + 6)), 13); copy(label[nlabel++].text, v, LW);
    } else if (!strnicmp(k, "list ", 5) && nlist < MAXLIST) {
      copy(list[nlist].key, strupr(trim(k + 5)), 13); copy(list[nlist++].text, v, LW);
    }
  }
  fclose(fp);
}
static int cmpsong(const void *a, const void *b) {
  return strcmp((*(SONG **)a)->file, (*(SONG **)b)->file);
}
static int cmpdir(const void *a, const void *b) {
  int i, x = 99, y = 99;
  for (i = 0; i < nlabel; i++) {
    if (!strcmp((char *)a, label[i].key)) x = i;
    if (!strcmp((char *)b, label[i].key)) y = i;
  }
  return x != y ? x - y : strcmp((char *)a, (char *)b);
}
static void load_dir(int d) {
  char path[128], line[128], code[13], *p, *q;
  struct find_t f; FILE *fp; int first = nsong, i, n; SONG *s;
  sprintf(path, "%s\\%s\\*.*", MUSIC, dirs[d]);
  if (_dos_findfirst(path, _A_NORMAL | _A_RDONLY | _A_ARCH, &f) == 0) do {
    p = strrchr(f.name, '.');
    if (!p || (strcmp(p, ".MID") && strcmp(p, ".KAR") && strcmp(p, ".RMI"))) continue;
    if (nsong >= MAXSONG || (s = malloc(sizeof(SONG))) == NULL) break;
    memset(s, 0, sizeof(SONG));
    strcpy(s->file, f.name); strcpy(s->title, f.name);
    s->dir = (unsigned char)d; s->secs = 0;
    song[nsong++] = s;
  } while (_dos_findnext(&f) == 0);
  qsort(song + first, nsong - first, sizeof(SONG *), cmpsong);
  sprintf(path, "%s\\%s\\SONGS.TXT", MUSIC, dirs[d]);
  if ((fp = fopen(path, "rt")) == NULL) {
    sprintf(path, "%s\\%s\\BAIHAT.TXT", MUSIC, dirs[d]);   /* name used by the first version */
    if ((fp = fopen(path, "rt")) == NULL) return;
  }
  while (fgets(line, sizeof line, fp)) {
    chomp(line);
    for (p = line; *p == ' '; p++) ;
    for (n = 0; *p && *p != ' '; p++) if (n < 12) code[n++] = (char)toupper(*p);
    code[n] = 0;
    if ((q = strchr(code, '.')) != NULL) *q = 0;
    n = strlen(code);
    if (!n) continue;
    while (*p == ' ') p++;
    for (i = first; i < nsong; i++)
      if (!strncmp(song[i]->file, code, n) && song[i]->file[n] == '.') {
        if (isdigit(*p)) {                       /* 5:26 */
          for (q = p; isdigit(*q); q++) ;
          if (*q == ':' && isdigit(q[1])) {
            song[i]->secs = atoi(p) * 60 + atoi(q + 1);
            for (p = q + 1; isdigit(*p); p++) ;
            while (*p == ' ') p++;
          }
        }
        if (*p) { strncpy(song[i]->title, p, TITLEW); song[i]->title[TITLEW] = 0; }
        break;
      }
  }
  fclose(fp);
}
static int find_song(char *path) {
  char *f, *d; int i, k;
  chomp(path); strupr(path);
  if ((f = strrchr(path, '\\')) == NULL) return -1;
  *f++ = 0;
  if ((d = strrchr(path, '\\')) == NULL) return -1;
  *d++ = 0;
  if (strcmp(path, MUSIC)) return -1;
  for (i = 0; i < nsong; i++) {
    k = song[i]->dir;
    if (!strcmp(song[i]->file, f) && !strcmp(dirs[k], d)) return i;
  }
  return -1;
}
static int read_m3u(const char *name, int *out) {
  char line[128]; FILE *fp; int n = 0, i;
  if ((fp = fopen(name, "rt")) == NULL) return 0;
  while (fgets(line, sizeof line, fp)) {
    if (line[0] == '#') continue;
    i = find_song(line);
    if (i >= 0 && n < MAXSONG) out[n++] = i;
  }
  fclose(fp);
  return n;
}
static void addcat(const char *label, const char *m3u, int dir) {
  CAT *c;
  if (ncat >= MAXCAT) return;
  c = &cat[ncat++];
  strncpy(c->label, label, LW - 1); c->label[LW-1] = 0;
  strcpy(c->m3u, m3u); c->dir = dir; c->count = 0;
}
static const char *dirlabel(int d) {
  int j;
  for (j = 0; j < nlabel; j++) if (!strcmp(label[j].key, dirs[d])) return label[j].text;
  return dirs[d];
}
static void load_all(void) {
  struct find_t f; char path[128]; int i, n;
  sprintf(path, "%s\\*.*", MUSIC);
  if (_dos_findfirst(path, _A_SUBDIR, &f) == 0) do {
    if (!(f.attrib & _A_SUBDIR) || f.name[0] == '.' || ndir >= MAXDIR) continue;
    strcpy(dirs[ndir++], f.name);
  } while (_dos_findnext(&f) == 0);
  qsort(dirs, ndir, 13, cmpdir);
  for (i = 0; i < ndir; i++) load_dir(i);
  n = read_m3u(FAVFILE, view);
  for (i = 0; i < n; i++) song[view[i]]->fav = 1;

  addcat("Favorites", "*", -1);
  for (i = 0; i < nlist; i++) addcat(list[i].text, list[i].key, -1);
  addcat("", "", -2);
  for (i = 0; i < ndir; i++) addcat(dirlabel(i), "", i);
}
static void build_view(void) {
  int i, j; char buf[TITLEW+1]; char path[128]; CAT *c = &cat[cc];
  nview = 0;
  if (find[0]) {
    for (i = 0; i < nsong; i++) {
      strcpy(buf, song[i]->title); strupr(buf);
      if (strstr(buf, find)) view[nview++] = i;
    }
  } else if (c->m3u[0] == '*') {
    nview = read_m3u(FAVFILE, view);
  } else if (c->m3u[0]) {
    sprintf(path, "%s\\%s", LISTS, c->m3u);
    nview = read_m3u(path, view);
  } else {
    for (i = 0; i < nsong; i++) if (song[i]->dir == c->dir) view[nview++] = i;
  }
  viewsecs = 0;
  for (j = 0; j < nview; j++) viewsecs += song[view[j]]->secs;
  if (sc >= nview) sc = nview ? nview - 1 : 0;
}

/* ---------- drawing ---------- */
static void draw_cats(void) {
  int i, k, a; char b[LW + 2];
  if (cc < ctop) ctop = cc;
  if (cc >= ctop + ROWS) ctop = cc - ROWS + 1;
  for (i = 0; i < ROWS; i++) {
    k = ctop + i;
    if (k < ncat) sprintf(b, "  %-.17s", cat[k].label); else b[0] = 0;
    a = A_TEXT;
    if (k == cc && !find[0]) a = pane == 0 ? A_SEL : A_SEL2;
    put(0, TOP + i, b, LW, a);
    put(LW, TOP + i, "\xB3", 1, A_DIM);
  }
}
static void draw_songs(void) {
  int i, k, a, d; char b[84]; SONG *s;
  if (sc < stop_) stop_ = sc;
  if (sc >= stop_ + ROWS) stop_ = sc - ROWS + 1;
  if (stop_ < 0) stop_ = 0;
  for (i = 0; i < ROWS; i++) {
    k = stop_ + i; a = A_TEXT; d = A_DIM; b[0] = 0;
    if (k < nview) {
      s = song[view[k]];
      if (k == sc) { a = pane == 1 ? A_SEL : A_SEL2; d = pane == 1 ? A_SEL : A_DIM; }
      sprintf(b, " %3d", k + 1);
      put(LW + 1, TOP + i, b, 5, d);
      put(LW + 6, TOP + i, s->title, TITLEW, a);
      put(LW + 6 + TITLEW, TOP + i, s->fav ? " *" : "", 2, a);
      if (s->secs) sprintf(b, "%2d:%02d", s->secs / 60, s->secs % 60); else b[0] = 0;
      put(LW + 8 + TITLEW, TOP + i, b, 5, d);
      if (LW + 13 + TITLEW < 80) put(LW + 13 + TITLEW, TOP + i, "", 80 - (LW + 13 + TITLEW), k == sc && pane == 1 ? A_SEL : A_TEXT);
    } else {
      if (nview == 0 && i == 1)
        strcpy(b, find[0] ? "   No songs found" :
               cat[cc].m3u[0] == '*' ? "   No favorites yet. Select a song and press F" : "   Empty");
      put(LW + 1, TOP + i, b, 79 - LW, A_DIM);
    }
  }
}
static void draw_info(void) {
  char b[90]; int m = (int)(viewsecs / 60);
  if (msg[0]) { put(0, 23, "", 2, A_HI); put(2, 23, msg, 78, A_HI); return; }
  if (find[0]) sprintf(b, "  Find \"%s\": %d song%s", find, nview, nview == 1 ? "" : "s");
  else sprintf(b, "  %s: %d song%s", cat[cc].label, nview, nview == 1 ? "" : "s");
  if (m > 0) {
    if (m >= 60) sprintf(b + strlen(b), ", %d h %d min", m / 60, m % 60);
    else sprintf(b + strlen(b), ", %d min", m);
  }
  put(0, 23, b, 80, A_TEXT);
}
static void draw_head(void) {
  char b[60];
  put(0, 0, "", 80, A_TEXT);
  put(0, 1, "  DOSMID JUKEBOX", 40, A_HI);
  sprintf(b, "Order: %s    Player: %s", shuffle ? "shuffle" : "in order", engine ? "Open Cubic" : "DOSMid");
  put(40, 1, "", 40, A_TEXT);
  put(78 - strlen(b), 1, b, strlen(b), A_TEXT);
  hline(2);
}
static void draw_all(void) {
  draw_head(); draw_cats(); draw_songs();
  hline(22); draw_info();
  { static const char *f[] = {"Enter","play","Tab","switch","F","favorite","P","player","S","shuffle","/","find","Esc","quit",0};
    int i, x = 2;
    put(0, 24, "", 80, A_TEXT);
    for (i = 0; f[i]; i += 2) {        /* keys bright, actions grey */
      put(x, 24, f[i], strlen(f[i]), A_HI); x += strlen(f[i]) + 1;
      put(x, 24, f[i+1], strlen(f[i+1]), A_TEXT); x += strlen(f[i+1]) + 2;
    } }
}

/* the shuffle switch is shared with the player. PLAYER.CFG is 'G', then gain, shuffle, loop */
static void playcfg(int save) {
  char c[4]; FILE *fp;
  memcpy(c, "G100", 4);
  if ((fp = fopen(PLAYCFG, "rb")) != NULL) {
    int n = fread(c, 1, 4, fp);
    fclose(fp);
    if (n < 2 || c[0] != 'G') memcpy(c, "G100", 4);
    else if (n < 4) c[2] = c[3] = '0';
    else if (!save) shuffle = c[2] == '1';
  }
  if (save && (fp = fopen(PLAYCFG, "wb")) != NULL) {
    c[2] = '0' + shuffle;
    fwrite(c, 1, 4, fp); fclose(fp);
  }
}
static void cfg(int save) {
  FILE *fp = fopen(CFGFILE, save ? "wt" : "rt"); char l[40];
  if (!fp) return;
  if (save) fprintf(fp, "%d %d %d %d %d %d\n%s\n", engine, shuffle, pane, cc, sc, stop_, find);
  else {
    if (!fgets(l, sizeof l, fp) || sscanf(l, "%d %d %d %d %d %d", &engine, &shuffle, &pane, &cc, &sc, &stop_) != 6)
      engine = shuffle = pane = cc = sc = stop_ = 0;
    else if (fgets(l, 23, fp)) { chomp(l); strcpy(find, l); }
  }
  fclose(fp);
  engine = engine != 0; shuffle = shuffle != 0; pane = pane != 0;
  if (sc < 0) sc = 0;
  if (stop_ < 0) stop_ = 0;
}
/* ---------- playback ---------- */
static void putsong(FILE *fp, FILE *fi, int id, int start) {
  SONG *s = song[id];
  fprintf(fp, "%s\\%s\\%s\n", MUSIC, dirs[s->dir], s->file);
  if (fi) fprintf(fi, "%s\\%s\\%s|%s|%s%s\n", MUSIC, dirs[s->dir], s->file, s->title, dirlabel(s->dir), start ? "|*" : "");
}
/* JUKEBOX.EXE list.m3u: prepare QUEUE.M3U and QUEUE.TXT for that list */
static int prepare(const char *name) {
  char line[128], raw[128], *b; FILE *in, *fp, *fi; int i, n = 0;
  if ((in = fopen(name, "rt")) == NULL) { printf("Cannot open %s\n", name); return 9; }
  fp = fopen(TMPLIST, "wt"); fi = fopen(TMPINFO, "wt");
  if (!fp) { puts("Cannot write the temporary playlist"); return 9; }
  while (fgets(line, sizeof line, in)) {
    chomp(line);
    if (!line[0] || line[0] == '#') continue;
    strcpy(raw, line); n++;
    if ((i = find_song(line)) >= 0) { putsong(fp, fi, i, 0); continue; }
    b = strrchr(raw, '\\'); b = b ? b + 1 : raw;
    fprintf(fp, "%s\n", raw);
    if (fi) fprintf(fi, "%s|%s|\n", raw, b);
  }
  fclose(in); fclose(fp); if (fi) fclose(fi);
  return n ? 1 + engine : 9;
}
static void play(void) {
  static int ord[MAXSONG]; int i, j, t; FILE *fp, *fi;
  if (!nview) return;
  /* DOSMid gets the list as it is, with a mark where to start: it does the rest */
  for (i = 0; i < nview; i++) ord[i] = view[engine ? (sc + i) % nview : i];
  if (engine && shuffle) for (i = nview - 1; i > 1; i--) {
    j = 1 + rand() % i; t = ord[i]; ord[i] = ord[j]; ord[j] = t;
  }
  if ((fp = fopen(TMPLIST, "wt")) == NULL) { sprintf(msg, "Cannot write %s", TMPLIST); return; }
  fi = fopen(TMPINFO, "wt");
  for (i = 0; i < nview; i++) putsong(fp, fi, ord[i], !engine && i == sc);
  if (fi) fclose(fi);
  if (fclose(fp)) { strcpy(msg, "Disk full, cannot write the playlist"); return; }
  if (!exists(engine ? OCPEXE : PLAYER)) {
    sprintf(msg, "Cannot find %s", engine ? OCPEXE : PLAYER); return;
  }
  cfg(1); playcfg(1); screen_done();
  exit(1 + engine);                    /* LISTEN.BAT starts the player, then this menu again */
}
static void toggle_fav(void) {
  static int fav[MAXSONG]; int n, i, m = 0, id; FILE *fp;
  if (!nview) return;
  id = view[sc];
  n = read_m3u(FAVFILE, fav);
  for (i = 0; i < n; i++) if (fav[i] != id) fav[m++] = fav[i];
  if (!song[id]->fav && m < MAXSONG) fav[m++] = id;
  if ((fp = fopen(FAVFILE, "wt")) == NULL) { strcpy(msg, "Cannot write the favorites list"); return; }
  for (i = 0; i < m; i++)
    fprintf(fp, "%s\\%s\\%s\n", MUSIC, dirs[song[fav[i]]->dir], song[fav[i]]->file);
  fclose(fp);
  song[id]->fav = !song[id]->fav;
  sprintf(msg, "%s: %s", song[id]->fav ? "Added to favorites" : "Removed from favorites", song[id]->title);
}
static void do_find(void) {
  char b[24]; int n = 0, k; char line[60];
  b[0] = 0;
  for (;;) {
    sprintf(line, "  Find title: %s_", b);
    put(0, 23, line, 80, A_HI);
    k = getch();
    if (k == 0) { getch(); continue; }
    if (k == 27) return;
    if (k == 13) break;
    if (k == 8) { if (n) b[--n] = 0; }
    else if (k >= ' ' && k < 127 && n < 22) { b[n++] = (char)toupper(k); b[n] = 0; }
  }
  strcpy(find, b); sc = stop_ = 0;
  if (find[0]) pane = 1;
  build_view();
}
static void movecat(int d) {
  int n = cc + d;
  if (n < 0) n = 0;
  if (n >= ncat) n = ncat - 1;
  if (cat[n].dir == -2) n += d < 0 ? -1 : 1;
  if (n >= ncat) n = ncat - 1;
  if (n < 0) n = 0;
  if (n != cc || find[0]) { cc = n; find[0] = 0; sc = stop_ = 0; build_view(); }
}
static void movesong(int d) {
  sc += d;
  if (sc >= nview) sc = nview - 1;
  if (sc < 0) sc = 0;
}

int main(int argc, char **argv) {
  int k;
  char *p;
  strcpy(home, argv[0]);
  p = strrchr(home, '\\');
  if (p) p[1] = 0; else home[0] = 0;
  sprintf(TMPLIST, "%sQUEUE.M3U", home); sprintf(TMPINFO, "%sQUEUE.TXT", home);
  sprintf(CFGFILE, "%sJUKEBOX.CFG", home); sprintf(PLAYER, "%sPLAYER.EXE", home);
  sprintf(PLAYCFG, "%sPLAYER.CFG", home);
  load_ini();
  cfg(0); playcfg(0);
  srand((unsigned)time(NULL));
  load_all();
  if (!nsong) { printf("No songs found in %s\n", MUSIC); return 9; }
  if (argc > 1) return prepare(argv[1]);
  if (cc < 0 || cc >= ncat || cat[cc].dir == -2) cc = sc = 0;
  build_view();
  if (!nview && cc == 0 && ncat > 2) { cc = cat[1].dir == -2 ? 2 : 1; build_view(); }   /* -2: the empty line */
  screen_init();
  for (;;) {
    draw_all(); msg[0] = 0;
    k = getch();
    if (k == 0 || k == 0xE0) switch (getch()) {
      case 72: if (pane) movesong(-1); else movecat(-1); break;
      case 80: if (pane) movesong(1); else movecat(1); break;
      case 73: if (pane) movesong(-ROWS); else movecat(-ROWS); break;
      case 81: if (pane) movesong(ROWS); else movecat(ROWS); break;
      case 71: if (pane) movesong(-MAXSONG); else movecat(-MAXCAT); break;
      case 79: if (pane) movesong(MAXSONG); else movecat(MAXCAT); break;
      case 75: pane = 0; break;
      case 77: pane = 1; break;
    } else switch (toupper(k)) {
      case 9:  pane = !pane; break;
      case 13: play(); break;
      case 'F': toggle_fav(); build_view(); break;
      case 'P': engine = !engine;
                if (!exists(engine ? OCPEXE : PLAYER)) strcpy(msg, "This player is not installed");
                break;
      case 'S': shuffle = !shuffle; break;
      case '/': do_find(); break;
      case 27:
        if (find[0]) { find[0] = 0; sc = stop_ = 0; build_view(); break; }
        cfg(1); playcfg(1); screen_done(); return 0;
    }
  }
}
