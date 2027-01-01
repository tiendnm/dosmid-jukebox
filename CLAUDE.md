# DOSMid Jukebox: notes for Claude Code

MIDI jukebox with the same look on MS-DOS and Windows, based on DOSMid by Mateusz Viste.
Read `README.md` first. This file holds what is not obvious from the code.

## Working with the owner

- Talk to the owner in Vietnamese. Everything in the program, the README files and the commits is in English.
- Ask before you push, tag, publish or edit a release, answer an issue, or rewrite history. Never force push.
- `music/`, `release/`, `*.sf2` and `*.cfg` exist only on the owner's computer and are ignored by git.
  Never delete them: no `git clean -x`, no fresh clone over the folder.
- Never add music, game files or SoundFonts to the repository.

## Layout

| Path | What it is |
|---|---|
| `player/ui.c`, `ui.h`, `icons.h`, `gm.h`, `loud.c`, `loud.h` | **Shared** by the DOS player and the Windows version. A change here changes both: build and test both |
| `player/` (the rest) | DOS player, DOSMid 0.9.8 with changes. `dosmid.c` is the main file |
| `menu/jukebox.c` | DOS song browser |
| `windows/main.c` | Windows: window, list screen, keys, mouse, settings |
| `windows/library.c` | Windows: folders, `SONGS.TXT`, `JUKEBOX.INI`, playlists, favorites, opened files |
| `windows/engine.c` | Windows: MIDI file loader, sequencer, output to a MIDI device or to the synthesizer |
| `windows/tsf.h` | TinySoundFont, **modified**. Changes are marked `DOSMid Jukebox`. Do not replace it with a new upstream copy |
| `windows/fx.c` | Reverb and chorus for the synthesizer |
| `windows/textscr.c` | Draws the 80x25 text screen to a window |
| `bin/`, `windows/DOSMidJukebox/` | Built programs as they are released. Update them together with the source |

## Building

Open Watcom v2. The commands for the DOS programs are in `README.md`. Output goes to
`bin/JUKEBOX/JUKEBOX.EXE` and `bin/JUKEBOX/PLAYER.EXE`. W303 warnings in `player` are harmless.

Windows version: `windows/build.sh`, with `OW` set to the Watcom folder. It needs a Unix shell, and has only been
run on Linux. Notes on its flags:

- `-za99` is needed by `tsf.h`, `-bm` for threads. W202 "not referenced" warnings are harmless.
- The program must stay a 32-bit one that Windows 95 can load. Do not link to functions that Windows 95 lacks:
  use `GetProcAddress`, as `SetProcessDPIAware` does.
- `app.manifest` sets the code page to UTF-8. That is how the ANSI functions open Vietnamese file names on Windows 10 and 11.

## How the DOS player works

- It must run on a 486, so nothing may delay a note. `ui_tick()` does one small piece of drawing, then gives control back.
  Nothing else may draw while a song plays.
- Text mode has two colours for each cell. Icons and the piano are redefined characters.
- Codes in use: `codeL`, `CODER` and `codeK` in `ui.c`. Halves of icons that touch must be in C0-DF, where VGA repeats
  the 8th dot in the 9th column. Check for clashes before you add a character.
- DOSBox does not emulate the AWE synthesizer. Use `/NOSOUND` instead of `/AWE=620` there. Sound can only be checked on
  the real machine.
- Each song starts with the same controllers (volume, expression, reverb 40, chorus 0), so that nothing stays from the last one.

## Shared files of the two versions

- `PLAYER.CFG` (DOS only) is four characters: `G`, gain, shuffle, loop (0 all, 1 one, 2 off).
- A line of `QUEUE.TXT` that ends with `|*` is the song to start with.
- Songs are matched by folder and file name, so the playlists of a DOS card work when the card is another drive in Windows.
  The Windows version writes favorites with the paths that the DOS version expects.

## Things that broke before

- `textscr.c` draws the line between two piano keys of different colours itself. It looks for character 0x98 and for
  row 20. If you move the piano or change `codeK` in `ui.c`, change it there too.
- `engine.c`: `pos` is negative during the short silence before a song. Do not cast it to unsigned.
- "Reset all controllers" (121) must not change the volume. The original TinySoundFont did that.
- Large SoundFonts (500 MB) have to work: samples stay 16-bit in memory and files are read in another thread.
- Everything that the sequencer thread touches needs `eng_lock()`.

## Decided, do not bring back

- No themes and no night mode. Black background, pastel colours.
- On MS-DOS, a lit white key hides the line next to it. Four other ways to draw it were shown and turned down.
- Folders are read one level deep: each folder is a category. Anything else can be dropped on the window.
- There is one SoundFont in the release, GeneralUser GS. The AWE ROM SoundFont must not be distributed.

## Not tested yet

- The Windows version on anything older than Windows 11, and with a real MIDI device.
- Ideas for later: a 16-bit version for Windows 3.1, lyrics.

## Making a release

1. Build everything, copy the programs to `bin/` and `windows/DOSMidJukebox/`, commit.
2. `dosmid-jukebox-X.Y-dos.zip`: the contents of `bin/`, without a folder around them.
3. `dosmid-jukebox-X.Y-windows.zip`: the folder `windows/DOSMidJukebox` with the program, the text files and
   `GeneralUser-GS.sf2`. Leave out the `.cfg` file and every other SoundFont.
4. Text files in both need CRLF line ends.
5. Unpack both in empty folders and try them as a new user: no settings, no playlists.
6. With the owner's yes: `gh release create vX.Y` with both files.
