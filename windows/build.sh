#!/bin/sh
# needs OpenWatcom v2. ui.c and loud.c come from the MS-DOS player
P=${P:-../player}
[ -n "$OW" ] || OW=$WATCOM
export INCLUDE=$OW/h:$OW/h/nt
wrc -q -r -bt=nt app.rc -fo=app.res &&
wcl386 -q -bt=nt -bm -l=nt_win -5r -fp3 -ox -wx -wcd=303 -za99 -i=$P -i=. -fe=DOSMidJukebox.exe \
  main.c library.c engine.c fx.c textscr.c $P/ui.c $P/loud.c winmm.lib comdlg32.lib shell32.lib ole32.lib app.res
rm -f *.o *.obj
