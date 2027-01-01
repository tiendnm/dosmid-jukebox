DOSMid Jukebox for Windows
==========================

Same look and same music folder as the MS-DOS version.

Runs on Windows 11. It is made for Windows 95 and later, but the old ones are
not tested yet. There is nothing to install: start DOSMidJukebox.exe.


First start
-----------
Choose your music folder. Each folder inside of it becomes a category.
Folders deeper than that are not looked into.
If you have a card made for the MS-DOS version, choose the NHAC folder of that
card: its categories, playlists and favorites appear here too.


Files from anywhere
-------------------
You do not need a music folder. Drop MIDI files, folders or playlists (.m3u) on
the window and they play. "Open with" in the Explorer works too, and so does

    DOSMidJukebox.exe file.mid

They go to the category "Opened files". A folder that is dropped is read with
all the folders inside of it. If the program is open already, it takes the new
files. The category is empty again the next time you start the program.

Sound (press D in the list)
---------------------------
  MIDI       a sound card or synthesizer with a Windows MIDI driver
  SoundFont  the program plays the instruments of a .sf2 file by itself.
             It needs a fairly modern computer

With a SoundFont there is also reverb and chorus, as much as each song asks
for. On the sound screen press R to turn them on or off.

Copy .sf2 files next to the program to see them in the list, or open them from
any other folder. On an old computer with a good sound card (AWE32, AWE64,
SB Live!) use MIDI, and leave the .sf2 file out when you copy this folder.


Keys in the list                     Keys in the player
----------------                     ------------------
Arrows, PgUp, PgDn   move            Space       pause
Enter                play            Enter       next song
Esc                  player          Backspace   previous song
/                    find a title    Left Right  5 seconds back or ahead
F                    favorite        + -         volume
D                    sound output    S           shuffle
O                    music folder    L           loop: all, one (L1), off
S L G Space + -      as in player    G           same loudness for all songs
                                     Esc         list, music keeps playing

The mouse works as well: double click plays a song, a click on the time line
jumps to that place, and the wheel scrolls the list or changes the volume.

Settings are kept in DOSMidJukebox.cfg, next to the program.


Credits
-------
Player screen based on DOSMid, Copyright (C) Mateusz Viste
SoundFont synthesizer: TinySoundFont, Copyright (C) Bernhard Schelling, MIT
Font: unscii-16 by Viznut, public domain
GeneralUser GS SoundFont by S. Christian Collins, see GeneralUser-LICENSE.txt
