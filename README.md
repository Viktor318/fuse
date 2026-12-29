# Fuse – Hungarian Windows edition

**English** | [Magyar](README.hu.md)

This is a fork of [Fuse](https://fuse-emulator.sourceforge.net/), the Free
Unix Spectrum Emulator (version 1.10.2), made for using it on Windows with
its native Windows interface, in Hungarian or English. It adds a Hungarian
user interface and keyboard support, typing BASIC programs as text, an AY
music player with a playlist, integer-scaled full screen, and several
fixes, mostly to the Windows sound output.

The emulation itself is the original Fuse; this fork changes the Windows
user interface around it. The original Fuse documentation is in
[README](README) and the original change log in [ChangeLog](ChangeLog).
The changes of this fork are listed in [CHANGELOG-fork.md](CHANGELOG-fork.md).


## Download

Download `Fuse-1.10.2-hu.1-windows.zip` from the
[Releases](https://github.com/Viktor318/fuse/releases) page, unpack it into a
folder of your choice and start `fuse.exe`. Nothing has to be installed.

There are two programs in the package, with the same settings:

- `fuse.exe` uses WASAPI, the sound system of today's Windows: lower
  latency, and the sound is fed from a thread of its own.
- `fuse-directsound.exe` uses the older DirectSound, as a fallback if the
  sound doesn't work well with WASAPI on a computer.

The `doc` folder has the Fuse manual and the descriptions of this edition
(this README and the change log) as web pages; *Help > Manual* and *Help >
What's new in this edition* open them in the browser.

## What this edition adds

### Hungarian or English user interface

- **Options > General > Language**: *Automatic* (follows the Windows display
  language), *English* or *Magyar*. The change takes effect at once for the
  menus; windows already open show the new language when opened again.
- Every menu, dialog, option and message is translated. The dialogs grow
  where the Hungarian texts are longer.

### Keyboard

- **Type using the Windows keyboard layout** (Options > General; on by
  default when the interface is Hungarian, off when it is English, until
  you set it): what you type is what appears on the Spectrum, whatever the
  layout of your keyboard. On a Hungarian keyboard Shift+2 types `"`,
  AltGr+V types `@`, and so on. Accented letters are typed without the
  accent. Symbols that need the extended mode (`[ ] { } \ | ~ ©`) are typed
  with the right key sequence automatically.
- **Use left Alt as Caps Shift with number keys** (on by default): left
  Alt + 0–9 gives Caps Shift + number (EDIT, the cursor keys, DELETE...).
  Otherwise Alt keeps its Windows meaning (menus, Alt+F4). The numeric
  keypad always gives digits and `+ - * / .`.
- **Read the keyboard when the program does** (on by default): keys pressed
  while Fuse runs a frame reach the Spectrum program at its next keyboard
  read, not only at the start of the next frame (as in the SDL 2 version of
  upstream Fuse).
- **Spectrum 128 keypad** (Options > Peripherals > General, off by
  default): the keypad of the Spectrum 128, plugged in. The 128 BASIC
  editor has editing functions only on the keypad; the editing keys of the
  PC give them on the 128 and the +2 (the +2A and +3 ROMs don't use the
  keypad):

  | Key | 128 BASIC editor |
  |---|---|
  | Home / End | start / end of the line |
  | Ctrl + Home / End | first / last line of the program |
  | Ctrl + ← / → | previous / next word |
  | Page Up / Page Down | 10 lines up / down |
  | Delete | delete the character under the cursor |
  | Ctrl + Backspace / Delete | delete to the start / end of the word |
  | Shift + Backspace / Delete | delete to the start / end of the line |
  | Insert | the Options menu (CMND) |
  | Ctrl + Insert | switch between the upper and lower screen (TOGGLE) |

  Insert and Delete are then shortcuts for the RZX menu items only while
  an RZX file is being recorded.
- **Help > Keyboard**: a high resolution picture of the Spectrum keyboard. It
  stays above Fuse without taking the focus, so you can keep typing. It has
  five sizes, 100% to 200% (200% is the picture's own resolution, so it is
  always sharp): a double click on the picture goes to the next one, and
  dragging the frame snaps to the nearest one; sizes that don't fit the
  screen are skipped. It remembers its place and size. With the Spectrum
  128 keypad on (128 and +2), the keypad is shown right of the keyboard,
  with the PC keys that give its functions in grey under the keys.
- **Autofire** (*Options > Joysticks > Joystick 1 / Joystick 2 /
  Keyboard...*): while fire is held, the Spectrum sees it pressed and
  released in turn, 3 frames each (about 8 shots a second), whatever the
  joystick type (Kempston, Sinclair, Cursor, Fuller, Timex).

### BASIC programs as text

- **File > Load BASIC text...** reads a BASIC program from a text file
  (zmakebas style escapes, BASin `.bas` files, UTF-8 or Windows-1250) and
  puts it into memory in place of the current program. Lines without numbers
  are numbered 10, 20, 30...; accented letters are replaced and reported. If
  a program is running, Fuse asks and resets the machine first.
- **File > Save BASIC as text...** writes the program in memory as text.

### Memory browser

- **Machine > Memory Browser** can change memory too: double-click a byte
  (or press Enter on a row), type the new value in hexadecimal (`$3A`,
  `3Ah`) or decimal and press *OK*. ROM is written only with *Options >
  General > Allow writes to ROM* on.

### AY music player


Plays `.ay` (ZXAYEMUL) music files – the music of many Spectrum games and
demos –, tracker modules (Pro Tracker 1–3, Vortex Tracker II and its text
modules, Sound Tracker and Sound Tracker Pro, ASC Sound Master,
SQ-Tracker, Pro Sound Creator and Maker, Sound Tracker 1 and 3, Global
Tracker, Fast Tracker), register dumps (PSG, YM, VTX) and **TurboSound**
music on two or three AY chips (`.ts`, 6 or 9 channels). An `.ay` song runs on a Z80 of its own
(the [chips](https://github.com/floooh/chips) Z80 by Andre Weissflog) with an
AY sound generator of its own, apart from the emulated machine.

- **Opening**: *Media > AY music player...* opens the player without playing
  anything; *File > Open* (or dragging a file onto Fuse) adds the songs of an
  `.ay` file to the end of the playlist and plays the first one.
- **TurboSound player** (*Media > TurboSound player...*): music on two or
  three AY chips (`.ts` files, Pro Tracker 3 modules with TurboSound inside,
  Vortex Tracker text files with two modules) opens in a player window of
  its own, with its own playlist (and `.m3u`): file, author, format (e.g.
  "TurboSound – PT3 + PT3 (2 AY, 6 channels)"), position, the same buttons
  and play modes, without level meters. One player plays at a time; `.ay`
  files always stay in the AY player. Both playlists show the channels of
  each song (*Ch.*: 6 or 9; in the AY list 3, or 6 for an `.ay` song that
  turns out to use a second AY when it is measured).
- **TurboSound mixer** (*Mixer...* in the TurboSound player, or *Options >
  TurboSound mixer...*): master volume, one stereo mode for all chips, and
  for each channel of each chip a panorama, an on/off tick box, a level
  meter and a volume; two or three chip groups, as the song has. Its
  settings are its own (the AY mixer does not act on TurboSound songs),
  and its `.mix` files keep all nine channels; an AY mixer `.mix` file
  gives its A, B and C to every chip.
- **The emulated machine is left alone**: the program that was running goes
  on, and its sound is heard together with the music.
- **Playlist window**: songs of any number of files; Add (several files at
  once), Add folder, Remove (also the Delete key), Clear list, Up/Down, Load
  and Save list (`.m3u`), dragging files, folders or lists from Explorer.
  Double click or Enter plays a song. The window can be resized and remembers
  its place, size and column widths; the list is kept for the next start.
- **Play**: *1 song* or *Whole list*, and *Repeat* (the song or the whole
  list). Previous / Pause / Stop / Next (Pause stops the music only), and a
  slider to seek in the song (at once, in either direction).
- **Song lengths are measured**: the lengths written in `.ay` files are often
  wrong or missing. The first time a song is played (or with *Measure lengths*
  in the playlist window), it is run in the background, without sound, until
  the music repeats, and its exact length is kept (in well under a second);
  the music goes on meanwhile. Songs that never repeat get 5 minutes. A song that goes round fades out in
  3 seconds when the player moves on.
- **Levels and sound**: level meters of the three AY channels (in the order
  of the stereo mode), a tick box to mute each channel, volume, and stereo
  mode (ABC, ACB, BAC, BCA, CBA, CAB, Mono and Custom) – all changed at once
  while playing.
- **AY mixer** (*Mixer...* in the player, or *Options > AY mixer...*): the
  stereo mode, the places of the channels in the Custom mode, and the volume
  and panorama of each channel, in the order of the stereo mode. Games hear
  them too. *Reset* sets the volumes to 100% and the panoramas where the
  stereo mode puts the channels; changing the mode does that for the
  panoramas.
- **Mixer settings of a song**: *Save...* in the mixer writes them into a
  `.mix` text file next to the song (`Song.mix`; `Song.3.mix` for song 3 of
  a file, used before `Song.mix`; in `%APPDATA%\Fuse\mix` if the folder of
  the song cannot be written). With *Load the mixer settings of the songs
  automatically* ticked in the player, a song with a `.mix` file is played
  with it; the next song without one gets your own settings back. A `.mix`
  file never changes the saved settings.
- The music goes on while a menu or a dialog box is open, while a window is
  moved or when Fuse is minimized. With WASAPI (`fuse.exe`) the music has a
  sound stream of its own and does not need the emulation at all; with
  DirectSound it is mixed into the sound of the emulator, which keeps
  running in menus, while a window is moved and in the dialog boxes which
  don't stop it (see *Window and sound*).

### Window and sound

- **Full screen** (F11, *Options > Full screen*): borderless and integer
  scaled, taken over from the unofficial
  [jfroco/fuse](https://github.com/jfroco/fuse) fork.
- **Resume last session** (Options > General): the machine, with the
  inserted tape, its position and the disks, is saved when Fuse exits and restored at the
  next start.
- The main window, the keyboard picture and the AY player windows open where
  they were last time.
- **The emulation goes on in menus and dialogs**: the picture and the
  sound don't stop while a menu is open, while a window is moved or
  resized, or while a dialog of the *Options* menu is open (its changes
  take effect with *OK*). Choosing a file, the questions, *Machine > Pause*
  and the debugger still stop it.
- **Turbo** (F12, *Machine > Turbo*): the emulation runs as fast as it
  can, without sound (as when fastloading a tape); F12 again goes back to
  the normal speed. The status bar shows the speed. It is not saved.
- **Recent files** (*File > Recent files*): the last 10 files opened (with
  *File > Open*, by dragging onto Fuse, on the command line, or from the
  *Media* menus), newest first, to open again with a click or 1–9, 0. A file
  that is not there any more is taken off the list. The list is kept in
  `fuse.cfg`.
- **Confirm on exit** (Options > General, on by default).
- The peripheral options grey out what the emulated machine can't have.
- The menu bar is drawn with a clearly visible selection.
- Sound output: WASAPI (`fuse.exe`) or DirectSound (`fuse-directsound.exe`).
  With DirectSound no old sound is played again after a hold-up, no clicks.
- **Sound settings** (*Options > Sound*): a mixer window, like the Sound
  settings of EightyOne. At the top *Sound enabled*, *Loading sound*, the
  AY stereo mode, the speaker type and *Reset*; below them a column for the
  master volume and for the AY, beeper, µSpeech, SpecDrum and Covox, each
  with a fader, a level meter, the volume in percent and *Mute* (the AY
  column also has a *Mixer* button for the AY mixer). Changes are heard at
  once and saved like the other settings; there is no Cancel. The window
  doesn't stop the emulation, the meters move with the sound. A double
  click sets a fader to its default; the mouse wheel and the arrow keys
  move it by 1%, with Shift by 10%. The columns of peripherals which are
  not on are greyed out. The master volume acts on everything Fuse plays,
  the AY and TurboSound players too (the TurboSound mixer's master volume
  comes before it), but not on movie recordings.

### Movies

- **File > Movie > Record...** records the screen and the sound to an
  `.fmf` file (Fuse's own movie format). `fmfconv.exe`, next to `fuse.exe`,
  converts it to a video or sound file that other programs can play; in a
  command prompt in the Fuse folder:

  ```
  fmfconv film.fmf film.avi     (video with sound, uncompressed)
  fmfconv film.fmf film.wav     (only the sound)
  fmfconv film.fmf film.png     (the frames as pictures)
  ```

  `fmfconv -h` lists the other formats and options. The AVI is large: a
  video editor or ffmpeg can compress it.

### Where Fuse keeps its files

Everything is kept in the **Fuse folder of your Roaming folder**: type
`%APPDATA%\Fuse` into the address bar of Explorer (or Win+R). It holds:

| File | Content |
|---|---|
| `fuse.cfg` | the settings (saved with *Options > Save* or at exit when *Options > General > Auto-save settings* is on) |
| `fuse-windows.ini` | the places and sizes of the windows |
| `fuse-ay-playlist.m3u` | the AY playlist |
| `fuse-ts-playlist.m3u` | the TurboSound playlist |
| `fuse_ay_lengths.txt` | the measured lengths of AY songs |
| `fuse-last-session*.*` | the last session (with *Resume last session*) |

Files of earlier versions in your user folder are moved there at the first
start.

## Building from source

The Windows program is built on Linux or in WSL (Windows Subsystem for
Linux) with MinGW-w64:

```
sudo apt install gcc-mingw-w64-x86-64 binutils-mingw-w64-x86-64 \
     libz-mingw-w64-dev autoconf automake libtool pkg-config flex bison \
     perl zip git
sudo apt install pandoc     # optional, for the doc folder
./build-windows-cross.sh
```

The script fetches and builds libspectrum, libpng and bzip2 as static
libraries, `fmfconv.exe` from the Fuse utilities (at a fixed commit), and then Fuse with the Win32
user interface twice (WASAPI: `fuse.exe`, DirectSound:
`fuse-directsound.exe`), and packages them with the two DLLs they need
(`zlib1.dll`, `libwinpthread-1.dll`), the ROMs and data files
into `~/fuse-windows/Fuse-windows-<branch>.zip`. With pandoc it also
converts the manual (`man/fuse.1`), the READMEs and the change logs to HTML
in `doc`; without it, `doc` is left out with a warning. `FUSE_AUDIO_DRIVERS=wasapi`
builds only one of them. It works on a copy of the
source tree. Settings for building from VS Code connected to WSL are in
`.vscode` (Ctrl+Shift+B).

## Licence

Fuse is free software under the GNU General Public License, version 2 or
later (see [COPYING](COPYING)). The AY player starts songs the way the
ZEsarUX emulator does (`ayplayer.c`, based on ZEsarUX by César Hernández
Bañó, GPL version 3 or later), so this edition as a whole is distributed
under the GNU GPL version 3 or later.

## Thanks

- Philip Kendall, Fredrick Meunier and everyone who made
  [Fuse](https://fuse-emulator.sourceforge.net/).
- César Hernández Bañó for [ZEsarUX](https://github.com/chernandezba/zesarux).
- jfroco for the integer-scaled full screen of
  [jfroco/fuse](https://github.com/jfroco/fuse).
