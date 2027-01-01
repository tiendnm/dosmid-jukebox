/* Songs, categories and playlists. Same files as the MS-DOS version:
 * JUKEBOX.INI, SONGS.TXT in each folder, and M3U playlists */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "app.h"

SONG *song; int nsong; static int capsong;
CAT *cat; int ncat;
int *view, nview;
long viewsecs;
static char (*dirs)[MAX_PATH]; static int ndir;
static char MUSIC[MAX_PATH], LISTS[MAX_PATH], FAVFILE[MAX_PATH];
static char DOSMUSIC[MAX_PATH];                 /* the same folder, as the INI file names it */
#define MAXKEY 200
static struct { char key[64]; char text[LW]; } label[MAXKEY], list[MAXKEY];
static int nlabel, nlist;

static void chomp(char *s) { int n = strlen(s); while (n && (unsigned char)s[n-1] <= ' ') s[--n] = 0; }
static char *trim(char *p) { while (*p == ' ' || *p == '\t') p++; chomp(p); return p; }
static void copy(char *d, const char *t, int size) { strncpy(d, t, size - 1); d[size - 1] = 0; }
static void join(char *out, const char *a, const char *b) {
  int n; copy(out, a, MAX_PATH); n = strlen(out);
  if (n && out[n-1] != '\\' && n < MAX_PATH - 1) strcpy(out + n++, "\\");
  copy(out + n, b, MAX_PATH - n);
}

/* The INI file of a card made for a DOS machine says C:\..., but here the card
 * can be any drive. If the music folder is the same but for the drive (or for
 * the folder it is in), do the same change to the other folders */
static void translate(char *path) {
  int a = strlen(DOSMUSIC), b = strlen(MUSIC), n; char t[MAX_PATH];
  while (a && b && toupper(DOSMUSIC[a-1]) == toupper(MUSIC[b-1])) a--, b--;
  if (a == 0 || strnicmp(path, DOSMUSIC, a)) return;
  n = strlen(path + a);
  if (b + n >= MAX_PATH) return;
  memcpy(t, MUSIC, b); strcpy(t + b, path + a); strcpy(path, t);
}

static int load_ini(const char *path) {
  char line[400], *k, *v; FILE *fp = fopen(path, "rt");
  if (!fp) return 0;
  while (fgets(line, sizeof line, fp)) {
    k = trim(line);
    if (*k == ';' || (v = strchr(k, '=')) == NULL) continue;
    *v++ = 0; v = trim(v); chomp(k);
    if (!stricmp(k, "music")) copy(DOSMUSIC, v, MAX_PATH);
    else if (!stricmp(k, "lists")) copy(LISTS, v, MAX_PATH);
    else if (!stricmp(k, "favorites")) copy(FAVFILE, v, MAX_PATH);
    else if (!strnicmp(k, "label ", 6) && nlabel < MAXKEY) { copy(label[nlabel].key, trim(k + 6), 64); copy(label[nlabel++].text, v, LW); }
    else if (!strnicmp(k, "list ", 5) && nlist < MAXKEY) { copy(list[nlist].key, trim(k + 5), 64); copy(list[nlist++].text, v, LW); }
  }
  fclose(fp);
  return 1;
}

static int cmpsong(const void *a, const void *b) { return stricmp(((SONG *)a)->file, ((SONG *)b)->file); }
static int rank(const char *d) { int i; for (i = 0; i < nlabel; i++) if (!stricmp(d, label[i].key)) return i; return 9999; }
static int cmpdir(const void *a, const void *b) { int x = rank(a), y = rank(b); return x != y ? x - y : stricmp(a, b); }

/* file names can have accents, the screen cannot: Vietnamese and other Latin
 * letters lose theirs. Windows gives names in the code page of the system */
static void plain(const char *in, char *out, int size) {
  WCHAR w[MAX_PATH], f[MAX_PATH * 3]; int n, i, o = 0;
  n = MultiByteToWideChar(CP_ACP, 0, in, -1, w, MAX_PATH);
  if (n > 0 && (i = FoldStringW(MAP_COMPOSITE, w, n, f, MAX_PATH * 3)) > 0) n = i;
  else if (n > 0) memcpy(f, w, n * sizeof(WCHAR));
  for (i = 0; i < n && f[i] && o < size - 1; i++) {
    if (f[i] < 128) out[o++] = (char)f[i];
    else if (f[i] == 0x111) out[o++] = 'd';
    else if (f[i] == 0x110) out[o++] = 'D';
    else if (f[i] < 0x300 || f[i] > 0x36F) out[o++] = '?';
  }
  out[o] = 0;
}

static int ismidi(const char *n) {
  const char *p = strrchr(n, '.');
  return p && (!stricmp(p, ".mid") || !stricmp(p, ".kar") || !stricmp(p, ".rmi") || !stricmp(p, ".midi"));
}

static SONG *addsong(void) {
  if (nsong == capsong) { capsong = capsong ? capsong * 2 : 512; song = realloc(song, capsong * sizeof(SONG)); }
  memset(&song[nsong], 0, sizeof(SONG));
  return &song[nsong++];
}

static void load_dir(int d) {
  char path[MAX_PATH], folder[MAX_PATH], line[400], *p, *q, *e;
  WIN32_FIND_DATA f; HANDLE h; FILE *fp; int first = nsong, i, n; SONG *s;
  join(folder, MUSIC, dirs[d]); join(path, folder, "*.*");
  if ((h = FindFirstFile(path, &f)) != INVALID_HANDLE_VALUE) {
    do {
      if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !ismidi(f.cFileName)) continue;
      s = addsong();
      s->file = strdup(f.cFileName); s->dir = d;
      strcpy(line, f.cFileName); *strrchr(line, '.') = 0;
      plain(line, s->title, TITLEW + 1);
    } while (FindNextFile(h, &f));
    FindClose(h);
  }
  qsort(song + first, nsong - first, sizeof(SONG), cmpsong);
  join(path, folder, "SONGS.TXT");
  if ((fp = fopen(path, "rt")) == NULL) { join(path, folder, "BAIHAT.TXT"); if ((fp = fopen(path, "rt")) == NULL) return; }
  while (fgets(line, sizeof line, fp)) {
    chomp(line); for (p = line; *p == ' '; p++) ;
    for (e = p; *e && *e != ' '; e++) ;
    if (e == p) continue;
    if (*e) *e++ = 0;
    while (*e == ' ') e++;
    if ((q = strrchr(p, '.')) != NULL) *q = 0;
    n = strlen(p);
    for (i = first; i < nsong; i++) if (!strnicmp(song[i].file, p, n) && song[i].file[n] == '.') {
      if (isdigit(*e)) {
        for (q = e; isdigit(*q); q++) ;
        if (*q == ':' && isdigit(q[1])) {
          song[i].secs = atoi(e) * 60 + atoi(q + 1);
          for (e = q + 1; isdigit(*e); e++) ;
          while (*e == ' ') e++;
        }
      }
      if (*e) copy(song[i].title, e, TITLEW + 1);
      break;
    }
  }
  fclose(fp);
}

#define EXTERNAL -9            /* song.dir of a file that is not in the music folder, file has the full name */

/* a song of the music folder. Only the folder and the file name count: a list made on another machine works too */
static int find_song(const char *name) {
  char path[MAX_PATH], *f, *d; int i;
  copy(path, name, MAX_PATH);
  if ((f = strrchr(path, '\\')) == NULL) return -1;
  *f++ = 0;
  d = strrchr(path, '\\'); d = d ? d + 1 : path;
  for (i = 0; i < nsong; i++) if (song[i].dir >= 0 && !stricmp(song[i].file, f) && (!stricmp(dirs[song[i].dir], d) || !dirs[song[i].dir][0])) return i;
  return -1;
}
static int isfile(const char *p) { DWORD a = GetFileAttributes(p); return a != 0xFFFFFFFFul && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static int isdir(const char *p) { DWORD a = GetFileAttributes(p); return a != 0xFFFFFFFFul && (a & FILE_ATTRIBUTE_DIRECTORY); }

/* any file: a song of the music folder, or a new one from elsewhere. -1 if there is no such file */
static int any_song(const char *path) {
  int i, n = strlen(MUSIC); SONG *s; char t[MAX_PATH]; const char *b;
  if (!isfile(path)) return find_song(path);
  if (n && !strnicmp(path, MUSIC, n) && (i = find_song(path)) >= 0) { lib_path(i, t); if (!stricmp(t, path)) return i; }
  for (i = 0; i < nsong; i++) if (song[i].dir == EXTERNAL && !stricmp(song[i].file, path)) return i;
  if (!ismidi(path)) return -1;
  s = addsong(); s->file = strdup(path); s->dir = EXTERNAL;
  b = strrchr(path, '\\'); copy(t, b ? b + 1 : path, MAX_PATH);
  *strrchr(t, '.') = 0; plain(t, s->title, TITLEW + 1);
  return nsong - 1;
}

typedef struct { int *id, n, cap; } IDS;
static void addid(IDS *l, int id) {
  if (id < 0) return;
  if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 256; l->id = realloc(l->id, l->cap * sizeof(int)); }
  l->id[l->n++] = id;
}
static IDS rd, opened;         /* what read_m3u has read; what the user has opened */
static void add_m3u(IDS *l, const char *name) {
  char line[MAX_PATH * 2], t[MAX_PATH * 3], *p, *q; FILE *fp = fopen(name, "rt");
  if (!fp) return;
  while (fgets(line, sizeof line, fp)) {
    p = line; if (!memcmp(p, "\xEF\xBB\xBF", 3)) p += 3;
    p = trim(p);
    if (!*p || *p == '#') continue;
    for (q = p; *q; q++) if (*q == '/') *q = '\\';
    if (strlen(p) >= MAX_PATH) continue;
    if (p[0] != '\\' && p[1] != ':') {       /* a name that starts from the folder of the list */
      copy(t, name, MAX_PATH); q = strrchr(t, '\\'); if (q) q[1] = 0; else t[0] = 0;
      strcat(t, p); if (strlen(t) >= MAX_PATH) continue;
      strcpy(line, t); p = line;
    }
    addid(l, any_song(p));
  }
  fclose(fp);
}
static int read_m3u(const char *name) { rd.n = 0; add_m3u(&rd, name); return rd.n; }

static void addcat(const char *text, const char *file, int dir) {
  CAT *c; cat = realloc(cat, (ncat + 1) * sizeof(CAT)); c = &cat[ncat++];
  plain(text, c->label, LW); copy(c->file, file, MAX_PATH); c->dir = dir;
}
static const char *labelof(int d) {
  int j; if (!dirs[d][0]) return "Music";
  for (j = 0; j < nlabel; j++) if (!stricmp(label[j].key, dirs[d])) return label[j].text;
  return dirs[d];
}
const char *lib_dirlabel(int id) {
  static char b[LW]; char t[MAX_PATH], *p;
  if (song[id].dir == EXTERNAL) {            /* the folder it is in */
    copy(t, song[id].file, MAX_PATH); if ((p = strrchr(t, '\\')) != NULL) *p = 0;
    p = strrchr(t, '\\'); plain(p ? p + 1 : t, b, LW);
  } else plain(labelof(song[id].dir), b, LW);
  return b;
}
void lib_path(int id, char *out) { char t[MAX_PATH]; if (song[id].dir == EXTERNAL) { strcpy(out, song[id].file); return; } join(t, MUSIC, dirs[song[id].dir]); join(out, t, song[id].file); }

int lib_load(const char *music) {
  char path[MAX_PATH], exe[MAX_PATH], *p; WIN32_FIND_DATA f; HANDLE h; int i, n, cap = 0;
  for (i = 0; i < nsong; i++) free(song[i].file);
  nsong = ncat = ndir = nlabel = nlist = nview = 0; opened.n = 0;
  copy(MUSIC, music, MAX_PATH); n = strlen(MUSIC); if (n > 3 && MUSIC[n-1] == '\\') MUSIC[n-1] = 0;
  strcpy(DOSMUSIC, MUSIC); LISTS[0] = FAVFILE[0] = 0;
  /* settings: next to the program, or next to the music (the card of a DOS machine) */
  GetModuleFileName(NULL, exe, MAX_PATH); if ((p = strrchr(exe, '\\')) != NULL) *p = 0;
  join(path, MUSIC, "..\\JUKEBOX\\JUKEBOX.INI");
  if (load_ini(path)) {                     /* but not if it is about some other music */
    char *a = strrchr(DOSMUSIC, '\\'), *b = strrchr(MUSIC, '\\');
    if (!a || !b || stricmp(a, b)) { nlabel = nlist = 0; LISTS[0] = FAVFILE[0] = 0; strcpy(DOSMUSIC, MUSIC); }
  } else { join(path, exe, "JUKEBOX.INI"); load_ini(path); }
  n = strlen(DOSMUSIC); if (n > 3 && DOSMUSIC[n-1] == '\\') DOSMUSIC[n-1] = 0;
  if (LISTS[0]) translate(LISTS); else strcpy(LISTS, MUSIC);
  if (FAVFILE[0]) translate(FAVFILE); else join(FAVFILE, LISTS, "FAVORITE.M3U");

  join(path, MUSIC, "*.*");
  dirs = realloc(dirs, MAX_PATH); cap = 1; dirs[0][0] = 0; ndir = 1;       /* songs out of any folder */
  if ((h = FindFirstFile(path, &f)) != INVALID_HANDLE_VALUE) {
    do {
      if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || f.cFileName[0] == '.') continue;
      if (ndir == cap) { cap *= 2; dirs = realloc(dirs, cap * MAX_PATH); }
      strcpy(dirs[ndir++], f.cFileName);
    } while (FindNextFile(h, &f));
    FindClose(h);
  }
  qsort(dirs, ndir, MAX_PATH, cmpdir);
  for (i = 0; i < ndir; i++) load_dir(i);
  read_m3u(FAVFILE);
  for (i = 0; i < rd.n; i++) song[rd.id[i]].fav = 1;
  addcat("Favorites", FAVFILE, -1);
  for (i = 0; i < nlist; i++) { join(path, LISTS, list[i].key); if (read_m3u(path)) addcat(list[i].text, path, -1); }
  if (nlist == 0) {                         /* no list in the settings: take what is there */
    join(path, LISTS, "*.m3u");
    if ((h = FindFirstFile(path, &f)) != INVALID_HANDLE_VALUE) {
      do {
        join(path, LISTS, f.cFileName);
        if (!stricmp(path, FAVFILE)) continue;
        if ((p = strrchr(f.cFileName, '.')) != NULL) *p = 0;
        if (read_m3u(path)) addcat(f.cFileName, path, -1);
      } while (FindNextFile(h, &f));
      FindClose(h);
    }
  }
  addcat("", "", -2);
  for (i = 0; i < ndir; i++) {
    for (n = 0; n < nsong && song[n].dir != i; n++) ;
    if (n < nsong) addcat(labelof(i), "", i);
  }
  return nsong;
}

static void setview(IDS *l) { view = realloc(view, (l->n + 1) * sizeof(int)); nview = l->n; if (nview) memcpy(view, l->id, nview * sizeof(int)); }

void lib_view(int c, const char *find) {
  int i, j; char a[TITLEW + 1], b[40];
  nview = 0; viewsecs = 0;
  if (c < 0 || c >= ncat) return;
  if (find[0]) {
    copy(b, find, sizeof b); strlwr(b); rd.n = 0;
    for (i = 0; i < nsong; i++) { strcpy(a, song[i].title); strlwr(a); if (strstr(a, b)) addid(&rd, i); }
    setview(&rd);
  } else if (cat[c].dir == -3) setview(&opened);
  else if (cat[c].dir == -1) { read_m3u(cat[c].file); setview(&rd); }
  else { rd.n = 0; for (i = 0; i < nsong; i++) if (song[i].dir == cat[c].dir) addid(&rd, i); setview(&rd); }
  for (j = 0; j < nview; j++) viewsecs += song[view[j]].secs;
}

/* ---------- files that the user drops on the window or opens from elsewhere ---------- */
static int cmpname(const void *a, const void *b) { return stricmp(*(char **)a, *(char **)b); }
static void add_path(const char *path, int depth) {
  const char *e; char t[MAX_PATH], **name = NULL; int n = 0, cap = 0, i; WIN32_FIND_DATA f; HANDLE h;
  if (isdir(path)) {                         /* all that is inside, in order of name */
    if (depth > 12 || opened.n > 20000) return;
    join(t, path, "*.*");
    if ((h = FindFirstFile(t, &f)) == INVALID_HANDLE_VALUE) return;
    do {
      if (f.cFileName[0] == '.' || (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !ismidi(f.cFileName))) continue;
      if (strlen(path) + strlen(f.cFileName) + 2 > MAX_PATH) continue;
      if (n == cap) { cap = cap ? cap * 2 : 64; name = realloc(name, cap * sizeof(char *)); }
      name[n++] = strdup(f.cFileName);
    } while (FindNextFile(h, &f));
    FindClose(h);
    if (n) qsort(name, n, sizeof(char *), cmpname);
    for (i = 0; i < n; i++) { join(t, path, name[i]); add_path(t, depth + 1); free(name[i]); }
    free(name);
    return;
  }
  e = strrchr(path, '.');
  if (e && (!stricmp(e, ".m3u") || !stricmp(e, ".m3u8"))) add_m3u(&opened, path);
  else addid(&opened, any_song(path));
}
int lib_open(char **path, int n, int append) {
  int i; CAT c; IDS old = opened;
  if (!append) { memset(&opened, 0, sizeof opened); }
  if (n > 1) qsort(path, n, sizeof(char *), cmpname);
  for (i = 0; i < n; i++) add_path(path[i], 0);
  if (opened.n == 0) { opened = old; return -1; }        /* nothing to play there: keep what was open */
  if (!append) free(old.id);
  for (i = 0; i < ncat; i++) if (cat[i].dir == -3) return i;
  addcat("Opened files", "", -3);            /* its place is after the favorites */
  i = ncat > 1 ? 1 : 0;
  c = cat[ncat - 1]; memmove(&cat[i + 1], &cat[i], (ncat - 1 - i) * sizeof(CAT)); cat[i] = c;
  return i;
}
int lib_catindex(int c) {                    /* as if there were no opened files, for the settings */
  int i;
  for (i = 0; i < ncat; i++) if (cat[i].dir == -3) return c == i ? 0 : c > i ? c - 1 : c;
  return c;
}

int lib_togglefav(int id) {
  int i; FILE *fp; SONG *s; char t[MAX_PATH * 2];
  read_m3u(FAVFILE);
  if ((fp = fopen(FAVFILE, "wt")) == NULL) return 0;
  if (!song[id].fav) addid(&rd, id);
  for (i = 0; i < rd.n; i++) {              /* paths as the DOS version wants them */
    if (song[id].fav && rd.id[i] == id) continue;
    s = &song[rd.id[i]];
    if (s->dir == EXTERNAL) { lib_path(rd.id[i], t); fprintf(fp, "%s\n", t); }
    else if (dirs[s->dir][0]) fprintf(fp, "%s\\%s\\%s\n", DOSMUSIC, dirs[s->dir], s->file); else fprintf(fp, "%s\\%s\n", DOSMUSIC, s->file);
  }
  fclose(fp);
  song[id].fav = !song[id].fav;
  return 1;
}
