DOSMid Jukebox 1.0 for MS-DOS
=============================

Plays MIDI files from a menu. Based on DOSMid by Mateusz Viste.
A 386 or better with VGA is recommended.


Installing
----------
1. Copy LISTEN.BAT and the JUKEBOX folder to the root of drive C:
2. Edit C:\JUKEBOX\JUKEBOX.INI and set music= to your MIDI folder.
   Each folder inside of it becomes a category.
3. The batch file is made for Sound Blaster AWE32 and AWE64 cards at
   port 620. For other cards, change /AWE=620 in LISTEN.BAT.
   C:\JUKEBOX\PLAYER.EXE /? shows the options.
4. Type LISTEN

LISTEN C:\PATH\LIST.M3U plays a playlist.


Menu                            Player
----                            ------
Enter     play                  Enter, Right   next song
Tab       switch column         Bksp, Left     previous song
F         favorite              Space          pause
S         shuffle               + -            volume
/         find a title          S              shuffle
Esc       quit                  L              loop: all, one, off
                                G              same loudness for all songs
                                Esc            back to the menu

Song titles: put a file SONGS.TXT in a music folder, one line for each song,
with the file name without extension, the length and the title:

    ENTERTNR   3:12  THE ENTERTAINER - Scott Joplin

Home page: https://github.com/tiendnm/dosmid-jukebox
Licence: see C:\JUKEBOX\LICENSE.TXT
