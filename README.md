# DOSMid Jukebox

A keyboard-driven MIDI jukebox for MS-DOS and Windows, built on top of [DOSMid](https://mateusz.fr/dosmid/) by Mateusz Viste.
On MS-DOS, DOSMid plays the music; this project adds a song browser and a new playback screen.

![Playback screen](docs/player.png)
![Song browser](docs/menu.png)

There is also a [version for Windows](windows/DOSMidJukebox/README.txt) with the same look, in `windows`.

![Windows version](docs/windows-player.png)

> This is an unofficial derivative. Please do not report its bugs to the DOSMid author.

## Download

Get the latest version from the [releases page](https://github.com/tiendnm/dosmid-jukebox/releases/latest):
one file for MS-DOS and one for Windows. The Windows one comes with the GeneralUser GS SoundFont and needs no installation.

## What it adds

- Song browser with real titles, categories, favourites, search and shuffle
- One level meter per instrument, with pixel-art icons
- A piano that lights up in the colour of the instrument playing
- Song gain: songs play at about the same loudness (like ReplayGain, estimated from the notes)
- Drawing happens only between notes and gives way to the next MIDI event

Everything runs in 80x25 text mode with redefined VGA characters.

## Status

Written for and tested on one machine: Am5x86-133, Sound Blaster AWE64, Cirrus Logic VLB, MS-DOS 6.22.
In DOSBox (sound disabled, 20000 cycles) notes stay within 1 ms of schedule, up to 3000 notes per second.
Real synthesizers run out of voices long before that.

Music files are not included, and SoundFonts are not in this repository. The Windows version plays through a Windows MIDI device, or through any `.sf2` file:
[GeneralUser GS](https://github.com/mrbumpy409/GeneralUser-GS) is a good start. Put it next to `DOSMidJukebox.exe`.

## Installing

1. Copy the contents of `bin` to the root of drive C:. The batch file expects `C:\JUKEBOX`.
2. Edit `C:\JUKEBOX\JUKEBOX.INI` and set `music=` to your MIDI folder. Each subfolder becomes a category.
3. For cards other than the AWE32/AWE64, change `/AWE=620` in `LISTEN.BAT`. Run `PLAYER /?` for the options.
4. Type `LISTEN`.

`LISTEN C:\PATH\LIST.M3U` plays a playlist directly. A 386 or better with VGA is recommended.

## Keys

| Browser | | Player | |
|---|---|---|---|
| Enter | play from this song | Enter, Right | next song |
| Tab | switch column | Bksp, Left | previous song |
| F | favorite | Space | pause |
| P | DOSMid or Open Cubic Player | +, -, Up, Down | volume |
| S | shuffle | S | shuffle |
| | | L | loop: all, one, off |
| | | G | song gain on/off |
| / | find | Esc | back to the browser |

## Song titles

Each category folder may hold a `SONGS.TXT` with one line per song: file name without extension, length, title.

    ENTERTNR   3:12  THE ENTERTAINER - Scott Joplin

Songs that are not listed are shown by file name.

## Building

Open Watcom, from a DOS or Windows prompt:

    cd menu
    wcl -cc -bt=dos -mc -0 -os -wx -k4096 jukebox.c -fe=JUKEBOX.EXE

    cd player
    wcl -cc -bt=dos -zp2 -lr -d0 -0 -s -ms -wx -DOPL -DSBAWE -fe=PLAYER.EXE *.c rawe32s.lib

Windows version, with Open Watcom v2 and `OW` set to its folder (the script is for a Unix shell):

    cd windows
    sh build.sh

The Windows version is tested on Windows 11 with SoundFont output. Its MIDI output was tested with a simulated device,
not with a real one. It is built for Windows 95 and later, but the old ones are not tested yet.

## Layout

| Folder | Contents |
|---|---|
| `menu` | Song browser, written for this project |
| `player` | DOSMid 0.9.8 source. `icons.h`, `loud.c` and `loud.h` are new; `ui.c` is rewritten; `dosmid.c`, `ui.h` and the `midi`, `fio` and `mem` files are modified |
| `bin` | Files to copy to the root of drive C: |
| `windows` | Windows version. Uses `ui.c`, `icons.h`, `gm.h` and `loud.c` of `player`. `DOSMidJukebox` inside is ready to run |
| `tools` | Generator for dense test files |

## Licence

DOSMid is Copyright (C) 2014-2024 Mateusz Viste, BSD 2-clause. The additions use the same licence. See `LICENSE`.
`player/rawe32s.lib` and `player/awe32/ctaweapi.h` are Copyright (C) Creative Technology Ltd. and are not covered by it.
They come with the DOSMid sources and are here only to build the player. They will be removed if the owner asks for it.
`windows/tsf.h` is TinySoundFont, Copyright (C) Bernhard Schelling, MIT licence. `windows/font8x16.h` is made from unscii-16, public domain.
