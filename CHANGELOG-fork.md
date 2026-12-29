# Changes of the Hungarian Windows edition

**English** | [Magyar](CHANGELOG-fork.hu.md)

Changes of this fork on top of Fuse 1.10.2 (until v1.10.1-hu.4:
1.10.1, until v1.10.0-hu.1: 1.10.0).
The changes of Fuse itself are in [ChangeLog](ChangeLog).

## Unreleased

### Display

- The window keeps its size when switching to a Timex machine (TC2048,
  TC2068, TS2068) or the Spectrum SE and back. The scaling used to be reset
  to 2x on these and to 1x on the others. Switching back also restores the
  graphics filter used before (e.g. PAL TV).

### Resume last session

- The disks are kept until the next start too, with their unsaved changes;
  *Save* still writes the original file.
- The tape is not lost at exit: *File > Exit* and closing the window used to
  eject it before Fuse saved the session.
- Fuse still asks at exit whether to save a modified tape or disk. If not,
  the file is unchanged, but the changes are there after resuming.

### Upstream Fuse

From upstream `master` (up to `3b51cf56`):

- SZX snapshots include the inserted +3, Beta, +D and Opus disks, with
  their unsaved changes. Can be turned off in *Options > Media* ("Include
  supported disks in snapshots").
- The tape can be included too, with the selected block ("Include tape in
  snapshots", off by default).
- If a snapshot being loaded has a tape or a disk and the current one has
  been modified, Fuse asks whether to keep or save it.
- The initial snapshot of an RZX recording always includes the tape and the
  disks.
- Saving as `.dsk` writes an extended DSK if the plain format is not enough:
  a new, unformatted +3 disk and disks with weak sectors can now be saved.
  The upstream code would refuse disks formatted on the +3; that is fixed in
  this edition.
- The disk controller of the +3 handles oversized sectors.

This edition only warns of losses that matter when saving (e.g. the tape or
a disk was in use), and says if the requested tape was left out of a `.z80`
or `.sna` file.

## v1.10.2-hu.1 – 2026-12-27

Now based on Fuse 1.10.2 (its changes are in [ChangeLog](ChangeLog)), with
the later fixes of `master`.

### Hungarian translation

- Words made the same as in the shared glossary of the Hungarian editions
  of the ZX emulators (Fuse, ZEsarUX, EightyOne, ZXTune):
  - *Stop* is „Leállítás” (it was „Megállítás”) in the *File > Recording*,
    *AY Logging* and *Movie* menus and in *Machine > Profiler*; *Media >
    Tape > Record Stop* is „Felvétel leállítása” (was „Felvétel
    megállítása”);
  - the *Mute* boxes of the Sound settings are „Némítás” (were „Néma”);
  - RZX playback is „lejátszás” in the messages (was „visszajátszás”).
- The menu letters don't clash: Leállí**t**ás (L is taken by Lejátszás),
  Felvétel leállítá**s**a.

### Upstream Fuse

- From upstream `master`: if writing the tape to a file fails (also when
  Fuse asks whether to save a changed tape), the tape is kept and not
  treated as saved; ROM load errors and failed snapshot saves are reported
  as errors; a failed machine reset during tape autoload stops the
  loading; a failed start of DivIDE, DivMMC, ZXCF and the like releases
  what it took; truncated UDI disk images are refused.
- From upstream `master`: Fuse reads and writes every file through the
  shared file layer of the newest libspectrum (the build script fetches
  it), and has an internal interface for driving the emulator, with many
  new tests. Nothing else changes for users.
- From upstream `master`, on the way to Fuse 1.10.2: the emulator core is
  built apart from the user interface and can be driven by another
  program (machine, input, tapes, disks, Microdrives, IDE/MMC, RZX,
  snapshots, pokes, debugger, screenshots, movies); settings file
  handling is a module of its own; the core returns its questions (save
  the changed tape or disk?) instead of asking them itself. For users of
  this edition nothing changes.
- Fix from upstream `master`: the debugger no longer uses freed memory
  when the commands of a breakpoint remove a breakpoint (itself, the next
  one or all of them).
- From upstream `master`: the DivMMC and ZXMMC interfaces share their
  card handling code, and replacing the card image keeps the selected
  card.
- From upstream `master` (Fuse 1.10.2): with the DISCiPLE on, the ZX
  Printer doesn't answer on the ports they share (as with the +D before);
  a changed printer output file takes effect at once; the manual
  documents `--disciple-inhibit`.
- From upstream `master`: a machine reset no longer power-cycles the SD
  card of the DivMMC/ZXMMC, as on the real interface (after a reset
  esxDOS sometimes gave "ESXDOS error #06"); loading a snapshot restarts
  the card. With Interface 1 and Interface 2 together, the Interface 2
  cartridge ROM survives a reset.
- From upstream `master`: the "snow" of the ULA (a picture fault of the
  real machine, when the I register of the Z80 points to contended
  memory) on the 48K and 128K machines; Nemo IDE for the Scorpion and
  the Pentagon 1024; more exact flags of the repeating Z80 instructions
  and HALT address; a Microdrive cartridge keeps its file name after the
  first save; the SZX snapshots of the clones contain the ROMs. In this
  edition saving a clone in `.sna` or `.z80` doesn't warn about these
  supplied ROMs, only about really custom ones; the warning knows the
  Nemo IDE, whose menus are in Hungarian too.

## v1.10.1-hu.4 – 2026-11-17

### Sound settings

- **New Sound settings window** (*Options > Sound*), in place of the
  dialog with percentage boxes: at the top *Sound enabled*, *Loading
  sound*, the AY stereo mode, the speaker type and *Reset*; below them, in
  the *Mixing* group, a column for the **master volume** and for each
  source – AY, beeper, µSpeech, SpecDrum, Covox – with a fader, a level
  meter beside it (green, yellow, red; -40 dB to full scale, after the
  volume of the source), the volume in percent and a *Mute* box. The *Mixer*
  button under the AY column opens the AY mixer.
- Every change is heard at once, also while dragging a fader; there is no
  Cancel, *OK* (or Esc, or closing the window) just closes it. The window
  doesn't stop the emulation, so the meters move with the sound; it
  remembers its place (`fuse-windows.ini`, `[sound]`).
- Faders: dragging shows the percentage above the thumb; a double click
  sets the default value; the mouse wheel (over any fader, whichever
  control has the keyboard focus) and the arrow keys move it by 1%, with
  Shift by 10% (Page Up / Down: 10%, Home / End: 100% / 0%).
- The columns of the peripherals which are not on (µSpeech, SpecDrum,
  Covox) are greyed out, with a dark meter, and follow the changes of the
  peripherals and the machine at once. Without sound the faders can still
  be set and the meters stay dark.
- *Reset*: every volume to its default (master 100%, the others 50%;
  these are the defaults of a new installation too), nothing muted, the stereo mode and
  the speaker type to their defaults; the two check boxes stay.
- The bottom line shows the sound output (WASAPI in `fuse.exe`,
  DirectSound in `fuse-directsound.exe`) and its real sample rate.
- The AY volume and the stereo mode are the same as in the AY player and
  the AY mixer: a change in any of them is shown in the others at once.
- New settings in `fuse.cfg`: `volumemaster` (default 100) and the mute
  switches `mutemaster`, `muteay`, `mutebeeper`, `muteuspeech`,
  `mutespecdrum`, `mutecovox` (default off); also on the command line
  (`--volume-master`, `--mute-ay`...). The beeper, SpecDrum, Covox and
  µSpeech volumes now change while playing (before only after closing the
  dialog).
- The **master volume** is the last stage: it scales everything Fuse plays
  – the emulation, the AY player and the TurboSound player – but not
  movie recordings. The TurboSound mixer's own master volume stays the
  volume of the TurboSound player's music (as the AY volume is that of the
  AY player's), so its songs are heard at the TurboSound master times the
  Fuse master; the AY fader and its *Mute* don't change them.
- The GTK, SDL and widget user interfaces keep the old dialog.

### Emulation in menus and dialogs

- The emulation (the picture and the sound) **goes on while a menu is
  open** (the menu bar or the window menu), while the main window or
  another Fuse window is moved or resized, and while a dialog of the
  *Options* menu is open (General, Media, Peripherals, RZX, Movie,
  Joysticks, Machine ROMs / Peripheral ROMs). Until now these stopped it.
  While Windows runs a loop of its own, a timer runs the frames at the
  speed of the machine (in turbo and when fastloading, as fast as they
  can), and doesn't try to catch up after a hold-up.
- A change in an *Options* dialog takes effect with *OK*, as before; the
  sound output is then opened again with the new settings. *Cancel*
  leaves the emulation alone.
- These stop the emulation as before: choosing a file (*File > Open*,
  saving, the ROM file in the ROM dialogs...), the questions, *Machine >
  Pause* (it stays paused in the menus too), the debugger, the memory
  browser, *Poke Memory*, *Tape > Browse*, the machine and the filter
  selectors. While an error message is shown, no frames are run.
- This replaces the AY player's own timer (for DirectSound, in menus and
  while moving a window); with DirectSound its music now goes on in the
  *Options* dialogs too.

### User interface

- *Help > About* and `fuse --version` show the version of this edition
  ("Fuse 1.10.1-hu.4"), not only that of the Fuse it is based on; so does
  the version information of `fuse.exe`.
- **Recent files** (*File > Recent files*): the last 10 files opened, newest
  first, numbered 1–9, 10, long paths shortened in the middle; *Clear list*
  under them. Files opened with *File > Open*, by dragging onto Fuse, on the
  command line, or with *Media > Tape > Open*, *Media > Disk > Insert* and
  the cartridge menus are listed; they are opened again as with *File >
  Open*. A file that is not there any more is taken off the list with a
  message. The list is kept in `fuse.cfg` (`recentfiles`, the paths apart by
  `|`) and written at each change, without the other settings.
- **Turbo** (F12, *Machine > Turbo*, ticked while on): the emulation runs
  as fast as it can, as when fastloading a tape (the same mechanism),
  without sound; the status bar shows the speed (thousands of percent).
  F12 again goes back to the speed set in the options and the sound comes
  back. It is not a setting: Fuse always starts at normal speed. Changing
  the machine meanwhile doesn't turn the sound on.
- **Manual and description in the package**: the `doc` folder has the Fuse
  manual (from `man/fuse.1`), the READMEs and the change logs of this
  edition as web pages. *Help > Manual* opens the manual, *Help > What's
  new in this edition* the README (Hungarian with the Hungarian interface)
  in the browser; a missing file gives a message. `build-windows-cross.sh`
  makes them with pandoc, and leaves them out with a warning without it.

### Keyboard

- *Type using the Windows keyboard layout* is on by default when the
  interface is Hungarian (*Language* Magyar, or Automatic on a Hungarian
  Windows) and off otherwise, as the READMEs said; it was always off. Once
  set in the options, in `fuse.cfg` (`windowslayout`) or on the command
  line (`--windows-layout`, `--no-windows-layout`), the setting stays as
  set; until then it follows the language and is not saved.
- **Keyboard picture** (*Help > Keyboard*): five sizes, 100%, 125%, 150%,
  175% and 200%, where 200% is the picture's own resolution (1336 × 584)
  and 100% half of it, so it is only ever made smaller and stays sharp. A
  double click on the picture goes to the next size (after 200% 100%);
  dragging the frame snaps to the nearest size, the side dragged moving
  and the opposite side staying. Sizes that don't fit the work area of the
  monitor are skipped. The size is kept in `fuse-windows.ini` (`step`)
  with the place; a size saved by an earlier version gives the nearest
  step. The first time it opens at 200%, or the largest size that fits.
- **Spectrum 128 keypad in the keyboard picture**: on the 128 and the +2
  with the *Spectrum 128 keypad* on, the keypad is drawn right of the
  keyboard, at the same height and in the same sizes, with the PC keys
  that give its functions in grey under the keys. It comes and goes as the
  machine or the option changes, the left side of the window staying. The
  picture is drawn for this edition (`lib/keypad.png`, made from
  `data/keypad.svg`).

### Spectrum 128 keypad

- The rest of the keypad's editing functions: Ctrl + Home / End go to the
  first / last line of the program, Ctrl + Backspace / Delete delete to
  the start / end of the word, Ctrl + Insert switches between the upper
  and lower screen (TOGGLE). Deleting to the start / end of the line moved
  to Shift + Backspace / Delete (it was Ctrl + Backspace / Delete).

### Joysticks

- **Autofire**: an *Autofire* box in the settings of Joystick 1, Joystick 2
  and the keyboard joystick (*Options > Joysticks*). While fire is held,
  the Spectrum sees it pressed and released in turn, 3 frames each (about 8
  shots a second), with every joystick type (Kempston, Sinclair 1 and 2,
  Cursor, Fuller, Timex 1 and 2). Kept in `fuse.cfg`
  (`joystick1autofire`, `joystick2autofire`, `joystickkeyboardautofire`).

### Memory browser

- *Machine > Memory Browser* can change memory: double-click a byte (or
  press Enter on a row for its first byte), type the new value in
  hexadecimal (`$3A`, `#3A`, `0x3A`, `3Ah`) or decimal, *OK*. The address
  can be changed there too. ROM is written only with *Options > General >
  Allow writes to ROM* on; otherwise Fuse says so.

### Movies

- **`fmfconv.exe` in the package**, from the Fuse utilities: it converts the
  movies recorded with *File > Movie > Record...* (`.fmf`) to AVI (with
  sound), WAV or pictures, e.g. `fmfconv film.fmf film.avi`. Until now the
  movies could not be played on Windows. `build-windows-cross.sh` builds it
  statically from a fixed commit of fuse-utils; if that fails, the package
  is made without it, with a warning.

### Upstream Fuse

- Fix from upstream `master`: the motor of a floppy drive turns whether a
  disk is in it or not; inserting or ejecting a disk only starts or stops
  the index pulses. On the +D, DISCiPLE and Opus one motor line drives
  both drives, on the Beta 128 all four, as on the real hardware; a reset
  of the WD1770/1772 stops the motor; the DISCiPLE sets the density
  (DDEN) of the disk controller.
- From upstream `master`: **Reverse up/down axis** for each PC joystick
  (*Options > Joysticks > Joystick 1 / 2*), for gamepads whose vertical
  axis works the other way round.
- Fixes from upstream `master`: a loader whose acceleration is already on
  is not detected again at each pattern (faster accelerated loading);
  screenshots of the Timex hi-res modes use a buffer of the right size.
- From upstream `master`: internal restructuring of how Fuse starts up and
  shuts down, with the emulator core built as an internal library. Nothing
  changes for users.
- From upstream `master`: the floating bus unit test no longer needs GLib
  (it checks its files with the CRC32 of zlib), so this edition's own
  workaround for it is gone. Nothing changes for users.

## v1.10.1-hu.3 – 2026-11-09

### TurboSound

- **TurboSound music** on two or three AY chips: `.ts` files (two or three
  modules of any tracker with a `02TS` / `03TS` footer, as made by Vortex
  Tracker, ZXTune and, with three chips and 9 channels, for the ZX
  Spectrum Next), Pro Tracker 3 modules with TurboSound inside (the second
  AY plays the mirrored patterns, as in ZXTune), Vortex Tracker text files
  with two modules, and `.ay` files that select the second AY (FEh on
  port FFFDh). With two chips each is at 2/3, with three at 1/2 of the
  level, so the sum stays in range. The texts of the modules are shown
  once if they agree, else joined with "/"; the length and loop are those
  of the first module, as in ZXTune.
- **TurboSound player** (*Media > TurboSound player...*, below the AY music
  player), with its own playlist window, saved list
  (`fuse-ts-playlist.m3u`) and window places. It shows the file, author,
  format ("TurboSound – PT3 + PT3 (2 AY, 6 channels)"; a Pro Tracker 3
  module with TurboSound inside: "TurboSound – PT3 (2 AY, 6 channels)") and
  misc lines, the song and its position, Previous / Pause / Stop / Next,
  *List* and *Mixer...*, and play modes of its own (1 song / whole list,
  repeat). The list and the mixer are minimized and closed with it, and
  they open again at start (standing on the last song) with *Resume last
  session*, like the AY player.
- **Opening**: `.ts` files, Pro Tracker 3 modules with TurboSound inside
  and Vortex Tracker text files with two modules open in the TurboSound
  player (*File > Open*, dragging onto Fuse, command line); `.ay` files
  always open in the AY player, also those using a second AY. Each list
  takes only its own kind: a file added one by one to the other list is
  refused with a message; the files of a folder are left out quietly.
  One player plays at a time: starting a song in one stops the other.
- **Channels column** (*Ch.*) in both playlists: 6 or 9 in the TurboSound
  list; 3 in the AY list, or 6 for an `.ay` song that turns out to use the
  second AY when its length is measured (kept with the length; lengths
  measured earlier count as 3).
- **TurboSound mixer** (*Mixer...* in the TurboSound player, or *Options >
  TurboSound mixer...*): a master volume, one stereo mode for all the
  chips, and a group for each AY chip with a column for each channel – its
  panorama, its letter, a tick box to switch it off, its level meter
  (green, yellow, red) beside its volume, and the volume in percent. It
  shows as many chips as the song has, getting narrower or wider on the
  right; the title names the song, the bottom line the settings in use
  ("Settings: Song.mix", or "Default"). A stereo mode other than *Custom*
  puts the channels A, B and C of every chip where the AY mixer puts them;
  in *Custom* the nine panoramas can be set one by one.
- The TurboSound songs are heard with the TurboSound mixer's settings only
  (kept in `fuse.cfg` apart from those of the AY mixer): the AY mixer, the
  AY player's volume and its channel tick boxes don't act on them, and the
  TurboSound mixer doesn't act on the AY player's songs or on games.
- **`.mix` files of the TurboSound mixer** keep the master volume and every
  channel of the three chips (whether it is heard, its volume and
  panorama); the keys of the first chip are those of the AY mixer, which
  reads them (with the stereo mode) and leaves the rest. A `.mix` file of
  the AY mixer gives its A, B and C to every chip. With *Load the mixer
  settings of the songs automatically*, a TurboSound song is played with
  its `.mix` file, found as for the AY player.

### AY player

- In Hungarian, the level meter of channel C showed "K" in mono mode; it
  shows "C" again.

### Snapshots

- Saving a snapshot in a format that can't keep everything (`.sna`,
  `.z80`) now says what is missing, after the file was saved: "The state
  of the SpecDrum and the Beta 128 can't be saved in a .z80 file.", or "The
  machine type (Spectrum 128K) can't be saved in a .sna file: it loads as a
  Pentagon 128K.", then "To keep everything, save in SZX format." It used
  to say that the snapshot probably won't work, as if the file were bad.
  Small losses that don't matter in practice (the T-state count, a HALT)
  are no longer mentioned.

## v1.10.1-hu.2 – 2026-11-07

### ROMs

- The ROMs of the Pentagon (`128p-0.rom`, `128p-1.rom`, `gluck.rom`), the
  Scorpion ZS 256 (`256s-0.rom`...`256s-3.rom`), TR-DOS (`trdos.rom`) and
  the Interface 1 (`if1-1.rom`, `if1-2.rom`) are included, so 128K `.sna`
  snapshots (loaded as Pentagon 128K), the Pentagon and Scorpion machines,
  the Beta 128 disk interface and the Interface 1 work out of the box.
  Upstream Fuse doesn't include them; see `roms/README.copyright`.

### File dialogs

- The save dialogs list only the types they can write, one by one, and a
  name typed without an extension (or with one of another kind of file)
  gets the extension of the type chosen, or the default one: snapshots
  `.szx` (also `.z80`, `.sna`), tapes `.tzx` (also `.tap`, `.pzx`, `.csw`),
  disks the type of the drive (+3 `.dsk`, Beta `.trd`, +D and DISCiPLE
  `.mgt`, Opus `.opd`, Didaktik `.d80`, all also `.udi`; a disk saved again
  is offered in its own type), Microdrive `.mdr`, screenshots `.scr`,
  `.mlt`, `.png`, `.svg`, RZX `.rzx`, movies `.fmf`, AY logs `.psg`,
  profile data `.txt`, BASIC text `.bas` (or `.txt`). *All Files* stays at
  the end of the list; binary data is saved as named.
- The open dialogs preselect the type that fits: tapes, snapshots, RZX
  recordings, disks, Microdrive cartridges, Dock (`.dck`), Interface 2 and
  ROMs (`.rom`, a new type in the list), hard disks (`.hdf`), screenshots.
  *File > Open* shows every supported file, as before.
- Each dialog remembers the type chosen last (while Fuse runs).

### AY stereo default

- The AY stereo mode defaults to ABC (it was Mono). An explicit choice in
  `fuse.cfg` stays; *Reset* in the Sound settings sets ABC.

### Keyboard

- **Read the keyboard when the program does** (*Options > General*, on by
  default): as the SDL 2 version of upstream Fuse does now, the Windows
  version also handles the waiting key presses and releases of the main
  window when the Spectrum program reads its keyboard (at the first read of
  a frame, then at most every 5 ms), not only once at the start of a frame.
  A key pressed while a frame runs gets there sooner. Menus, accelerator
  keys (F2...F11, Insert, Delete, Pause), Alt combinations, mouse messages
  and keys meant for other windows are still handled at the start of the
  next frame, in their order. With this switched off, the keyboard is read
  once a frame, as before.
- **Spectrum 128 keypad** (*Options > Peripherals > General*, off by
  default), on the 128 and the +2: the editing keys of the PC give the
  editing functions of the 128 BASIC editor that only the keypad had. Home
  / End: start / end of the line; Ctrl + Left / Right: previous / next
  word; Page Up / Page Down: 10 lines up / down; Delete: the character under
  the cursor; Ctrl + Delete / Ctrl + Backspace: delete to the end / start of
  the line; Insert: the Options menu (CMND). The keypad protocol follows
  EightyOne's emulation, with longer timeouts between bits (the ROM may be
  interrupted there). While it is plugged in, Insert and Delete are
  shortcuts for the RZX menu items only during RZX recording. On the other
  machines the option is greyed out. It is saved with the settings, and
  loading a snapshot (which can't record it) leaves it plugged in.

### AY mixer

- New **AY mixer** window (*Mixer...* in the AY player, *Options > AY
  mixer...*): the stereo mode, the places of the channels in the Custom mode
  (shown greyed out in the other modes), and the volume and **panorama** of
  each channel, in the order of the stereo mode. The panorama works as a
  balance: in the middle both sides are at full level, towards one side the
  other side gets quieter; where the stereo mode puts a channel it sounds as
  before. Games and the AY player hear these settings. *Reset*: volumes 100%,
  panoramas where the mode puts the channels (changing the mode does that
  too). Settings that can be changed in more than one window follow each
  other at once.
- **`.mix` files**: *Save...* in the mixer writes the mixer settings into a
  text file next to the song (`Song.mix`, or `Song.3.mix` for song 3 of a
  file; in `%APPDATA%\Fuse\mix` if the folder cannot be written). With *Load
  the mixer settings of the songs automatically* in the AY player, a song is
  played with its `.mix` file, until a song without one; the saved settings
  of Fuse are not changed by them. The mixer title shows the file in use.
- The *Mixer...* button of the AY player opens the mixer, or closes it if
  it is open. Loading the `.mix` files automatically is on by default.
- The AY stereo mode is in *Options > Sound* again (as in Fuse, now with
  all eight modes); it follows the mixer and the AY player at once, and
  *Cancel* restores it.
- The AY player window is as narrow as it was before the channel volumes
  (they are in the mixer now), with longer level meters; the *Mixer...*
  button is beside the stereo mode.
- *Options > Sound* keeps only the AY volume and the stereo mode of the AY
  settings; the places and the channel volumes are in the mixer.

### AY music formats

- **PSG files** (`.psg`, AY register recordings of emulators) play in the
  AY player: their length is known exactly, the song ends there. They can
  be opened like the other music files, added to the playlist (also with
  a folder), and are in the file filters (*AY Music Files
  (\*.ay;\*.pt3;\*.psg)*). A PSG file has no title or author: the file
  name is shown.
- **YM files** (`.ym`: YM2!, YM3!, YM3b, YM5!, YM6!, the ST-Sound format
  of the Atari ST, usually packed into an LHA archive) and **VTX files**
  (`.vtx`, Vortex) play in the AY player too, with their title, author
  and comment, exact length and loop. Their frames are played at 50 Hz
  and the periods are converted from the clock of their chip (Atari ST:
  2 MHz, Amstrad CPC: 1 MHz...) to the Spectrum's AY. The digital drums
  and special effects of YM5/YM6 are not played (the music is). For these
  Fuse has its own LHA (-lh5-) decompressor (after the method of lhasa and
  ar002).
- **Vortex Tracker II text modules** (`.vt2`, and `.txt` files that start
  with `[Module]`) play in the AY player like `.pt3` modules, with their
  title and author. Other `.txt` files are not taken for music. Of a
  TurboSound text module (two modules) the first one is played, as with
  `.pt3`.
- **Tracker modules** of twelve more trackers play in the AY player:
  **Sound Tracker** (`.stc`), **Sound Tracker Pro** (`.stp`), **Pro
  Tracker 1** (`.pt1`) and **2** (`.pt2`), **ASC Sound Master** (`.asc`,
  and its first version `.as0`), **SQ-Tracker** (`.sqt`), **Pro Sound
  Creator** (`.psc`), **Pro Sound Maker** (`.psm`), **Sound Tracker 1**
  and **3** (`.st1`, `.st3`), **Global Tracker** (`.gtr`) and **Fast
  Tracker** (`.ftc`), with their titles (and authors, where the format has
  them). The players are ports of ZXTune's;
  on ZXTune's sample modules every AY register of every frame matches a
  ZXTune build, and so do the lengths and loop points.
- The length of tracker modules (also `.pt3` and Vortex text modules) is
  now taken from the module, as ZXTune does: up to the end of its last
  position, going on from its loop position. It was measured from the
  sound before, which could find the repetition earlier (e.g. "Speccy 2"
  seemed 7 seconds shorter). Lengths measured before are measured again
  when the song is played or with *Measure lengths*.
- The formats of the AY player share one interface inside Fuse, so new
  ones can be added one by one. The file dialogs list them as *AY Music
  Files (\*.ay;\*.pt3;\*.stc;\*.ym;...)*.
- The stereo layout stored in a VTX file (Mono, ABC, ACB, BAC, BCA, CAB,
  CBA) is shown in the *Misc* line of the player ("Stereo: ACB"). With
  *Load the mixer settings of the songs automatically* it is also used
  while the song plays, as a `.mix` file would be (with the user's
  volumes; the mixer title shows the file and the mode); a `.mix` file of
  the song comes first. The saved settings do not change.

### AY player windows

- When Fuse exits, all its windows (AY player, playlist, mixer, keyboard)
  disappear at once. The mixer could stay on the screen for a moment
  sometimes, until Fuse had closed its sound and saved its settings.
- The *List* and *Mixer...* buttons bring a minimized window back to the
  front (instead of closing it); a shown window is closed, a closed one
  opened.
- The mixer goes with the player like the list: it is minimized, restored
  and closed with it. Without the player (*Options > AY mixer...*) it can
  still be opened by itself, e.g. for the music of a game.
- As the player is closed, it remembers whether the playlist and the mixer
  were open with it; the next time the same ones open with it (the list
  used to open every time). The first time the list opens, the mixer
  doesn't.
- The places of the AY player, the playlist, the mixer and the keyboard
  picture (*Help > Keyboard*) are kept all the time, and which of them
  were open as Fuse exits. With *Resume last session* on, the same
  ones open at the next start (each on its own, always in normal size);
  the player stands on the last song, without playing.
- The length of digital AY songs (playing samples) can be measured too:
  they never repeat exactly, so Fuse compares how the volumes of the
  channels go (e.g. KDF Soft's "AY Megademo Digital Part 2": 1:47). The
  digital part may also start in the middle of the song (X-agon of
  Phantasy's "Digitune 1": 1:42). Songs that could not be measured before
  are measured again.
- The length measuring takes a volume left standing without tone and
  noise as silence: songs that end so end there instead of repeating
  their silence.
- Lengths measured by earlier versions are kept and shown, but measured
  again when the song is played or with *Measure lengths* (the new
  measuring may be more exact).
- New *Measure again* button in the playlist (under *Measure lengths*,
  never greyed): measures the selected songs again, or with none
  selected the current one, also if their lengths are known. *Stop
  measuring* stops it. The smallest height of the window grew with it.
- Digital songs that write their samples with `OUT (FDh),A` are no longer
  muted after their first moments (X-agon of Phantasy's "Digitune 1" and
  "Digitune 2"): a sample value of F0h or more made the player take the
  write for the TurboSound chip select and leave the AY chip. Now only FEh
  and FFh select a TurboSound chip; other values of 16 or more select no
  register, as on the AY itself. "Digitune 2" now lasts 2:16.
- The length measuring of digital songs no longer takes the silence after
  them for a short loop.
- The level meters show digital songs too (without tone and noise: how
  much the volume changes).
- The dash (–) of the player's song line and the » of the playlist's
  number show correctly on any code page.

### Files and screenshots

- *File > Screenshot > Save Screen as PNG...*: the screen can be saved as a
  PNG file too (with the chosen filter).
- `.bz2` compressed files (e.g. `game.tzx.bz2`) can be opened.
- Both are built into the exe; no further DLLs are needed.
- The titles of the filter and machine selection windows are translated
  too.

### Unicode user interface

- Every text of the user interface (window titles, menus, dialogs) and the
  file names go to Windows as UTF-8 (Windows 10 1903 and later), so
  Hungarian "ő" and "ű" show correctly on a non-Hungarian Windows too,
  instead of "o" and "u", and file names in any language can be opened.
  On a Hungarian Windows nothing looks different.
- Accented paths saved before (in `fuse.cfg` and the AY player's saved
  list) are converted automatically; `.m3u` lists and the titles and
  authors of music files in an old code page show correctly too.
- Where Windows doesn't use the process UTF-8 code page, Fuse passes the
  text as Unicode: the column titles and rows of lists (e.g. the AY
  playlist), the status bar, the file and folder selection windows, the
  names of dropped files and the owner drawn menu bar.
- Menu items are enabled and greyed in the Hungarian user interface too
  (the translated menu items weren't found before).

### SpecDrum and Covox

- The emulator no longer crashes when, with the SpecDrum or Covox switched
  on, a program writes to the device's port while the sound is off (during
  fastloading, or with the sound disabled), as the SpecDrum *KIT EDITOR*
  loader does. The bug is in upstream Fuse as well.

### Snapshots

- Loading a snapshot keeps the devices switched on in *Peripherals: sound*
  (Fuller Box, Melodik, SpecDrum, Covox, uSpeech). Most formats can't
  record them (`.z80` has no SpecDrum, for example), so loading used to
  switch them off. A device the snapshot itself asks for is still switched
  on.
- `.z80` files with junk after the last memory block (e.g. 64 stray bytes
  at the end of the SpecDrum kit snapshots) now load. They used to fail
  with "read_v2_block: not enough data in buffer"; the junk is now left
  out.

### Upstream Fuse

- Fix from upstream `master`: loading a snapshot now releases the joystick
  buttons (Kempston, Timex, Fuller), so fire or a direction no longer stays
  stuck (this also covers the program restored when the AY player closes).
- Fix from upstream `master`: FDI disk images are read more safely. Sectors
  marked as having no data (the UnrealSpeccy extension) and sectors with a
  bad data CRC are told apart, damaged headers no longer read past the end
  of the file, and an image whose sector data runs past the end of the file
  is still loaded, with a warning (translated) about the sectors left
  without data.
- From upstream `master`: the **floating bus of the +2A/+3** is emulated
  (bug #360), so games that read it (e.g. for synchronising with the
  screen) run on these machines too.
- From upstream `master`: **EmuZWin snapshots** (`.ezx`) can be opened
  (read only), and are in the file selector filters.
- From upstream `master`: the **SDL 2** version also reads the keyboard
  when the Spectrum program reads its keys (at the first read of a frame,
  then at most every 5 ms), not only once a frame, so keys reach the
  program sooner. Typing with the Windows keyboard layout works with it too.
  (The Windows version does the same now, see *Keyboard* above.)
- From upstream `master`: the **printers** have two switches in
  *Options > Peripherals > General*: *Serial/parallel printer connected* and
  *ZX Printer connected* (bug #277). The parallel port of the +3 is always
  there; the switch only says whether a printer is on it.
- From upstream `master`: **EDSK disk images** (`.dsk`) are read more
  safely, and oversized tracks are rebuilt from the sector offsets, so some
  +3 disks that loaded wrongly now work (bug #473).
- From upstream `master`: DirectSound releases its object when it can't be
  initialised. Audio is delivered in parts of a frame only by the outputs
  made for it; in this edition DirectSound and WASAPI stay among them, so
  the sound timing is unchanged.

## v1.10.1-hu.1 – 2026-10-30

Now based on Fuse 1.10.1 (its changes are in [ChangeLog](ChangeLog)).

### Sound

- WASAPI sound output (from the upstream `feature/wasapi-audio` branch):
  `fuse.exe` now uses it. Lower latency; the sound is fed from a thread of
  its own.
- WASAPI follows the Windows default output: when it is changed, or the
  device in use is unplugged, the sound moves to the new default device
  without restarting Fuse.
- `fuse-directsound.exe`: the same program with DirectSound, as a fallback.
  Both use the same settings.
- AY stereo modes: new **BCA** and **CAB**; the list is now ABC, ACB, BAC,
  BCA, CBA, CAB, Mono, Custom. *None* is called **Mono** (`--separation
  mono`; `none` and settings saved with *None* still work, and the names
  are accepted in any case).
- New AY stereo modes: **CBA** (ABC mirrored) and **Custom**: in *Options >
  Sound* (or with `--ay-channel-a/b/c Left/Centre/Right`) each channel can be
  on the left, in the centre or on the right, so two channels can be on the
  same side too.
- *Options > Sound* and the AY player show the same AY settings and follow
  each other at once (stereo mode, places of the channels, AY volume);
  *Cancel* restores them. The places of the channels can be set only in the
  Custom mode.

### AY music player

- Songs play apart from the emulated machine: a Z80 of its own (the chips
  Z80 by Andre Weissflog, zlib license) runs the player of the `.ay` file,
  with an AY sound generator of its own. The machine is no longer taken over
  (no +2A, no snapshot): the program that was running goes on and is heard
  together with the music. Pause stops the music only.
- With WASAPI (`fuse.exe`) the music has a sound stream of its own, fed by a
  thread: it plays on during menus, dialog boxes and window moves, with the
  emulation paused as usual, and follows the default output device too.
  With DirectSound it is mixed into the sound of the emulator, frame by
  frame (300 ms of sound kept ahead, as before).
- Song lengths are measured in the background, in a thread, while the song
  plays (no restart when the length is found); *Measure lengths* in the
  playlist window no longer stops the song playing. Lengths that the earlier
  version gave up on are measured again. Seeking is instant in both
  directions.
- The measured lengths are found at once (a hash table in memory), also in
  long playlists; when a song is in the lengths file more than once, the
  file is written again at the next start with one line for each song.
- Pro Tracker 3 modules (`.pt3`, also from Vortex Tracker II) can be played
  too: no Z80 player runs, the AY registers of every frame are worked out
  from the module (the player is a C port of ZXTune's, checked frame by
  frame against Sergey Bulba's Z80 player and against ZXTune). Title and
  author come from the module; the playlist, length measurement, seeking,
  level meters, stereo and channel muting work as for `.ay` files. Of
  TurboSound modules only the first AY is played for now.
- Volume of each channel: a slider beside each level meter (0-100%; the
  percent is shown above the thumb while moving it, and in a tooltip),
  *Reset* sets all three back to 100%. The meters show the levels after
  these volumes. The volumes are kept, and are also in *Options > Sound*;
  both windows show changes at once. The window is a little wider.
- While paused, the level meters stay where the music stopped and go on
  with the music.
- Measuring the lengths in the playlist window can be stopped: *Measure
  lengths* becomes *Stop measuring* while measuring (the length of the song
  being measured is still kept).
- Files of the saved playlist that are not there any more (moved, deleted,
  on a drive not connected) are left out without error messages; a list
  loaded by the user gives one message with the number of files left out.

### Other

- *Help > About* no longer pauses the emulation (the music no longer jumps).

## v1.10.0-hu.1 – 2026-10-25

The first release of the fork.

### Hungarian user interface

- English or Hungarian user interface: *Options > General > Language* (or
  `--language`). *Automatic* follows the Windows display language. The menus
  change at once; dialogs are translated when they are opened, messages when
  they are shown.
- Every menu, option, dialog and message is translated (the translation was
  reviewed text by text). Internal developer messages stay in English.
- Dialogs are widened where the Hungarian texts are longer: labels, check
  boxes, drop-down lists, buttons and the dialog itself; the fields beside
  labels move to the right.
- Drop-down list items, list headers, file selector titles and file types
  are translated too.
- The translation is kept in `translations/hu.tsv`; `i18n_hu.c` is generated
  from it by `translations/make_table.py`, which also checks that the printf
  conversions of every translation match the English text.
- Hungarian terms: *kazetta* for the tape, *Microdrive-kazetta* for the
  Microdrive cartridge.
- The menu bar items are measured again after a language change, so longer
  names are not cut off.

### Keyboard

- **Type using the Windows keyboard layout** (`--windows-layout`, on by
  default): typing follows the characters the Windows keyboard layout gives,
  not the positions of the keys, so any layout works.
  - Lower case letters and digits: the key itself; upper case letters:
    Caps Shift + letter; symbols: Symbol Shift + key.
  - Hungarian accented vowels are typed without the accent.
  - The extended mode symbols `[ ] { } \ | ~` and `©` are typed with a timed
    key sequence (in the 48K and 128K editors); keys typed meanwhile are
    queued to keep their order.
  - Characters with no Spectrum equivalent are ignored.
  - Keys without a character (cursors, Enter, function keys), Ctrl and Alt,
    joystick keys and the menus work as before.
  - The earlier option name `--hungarian-keyboard` is still accepted.
- **Use left Alt as Caps Shift with number keys** (on by default): left Alt +
  0–9 of the main block gives Caps Shift + number (EDIT, cursors, DELETE...).
  Alt keeps its Windows meaning otherwise (menus, Alt+F4); the menu letters are
  not underlined after Alt was used with a number.
- The numeric keypad (Num Lock on) gives digits and `+ - * / .` in every
  typing mode; keypad keys are released by their physical key.
- Digits on other keys (the 0 of the Hungarian layout) are digits too.
- AltGr no longer leaves Symbol Shift held (Windows sends AltGr as Ctrl + Alt).

### Keyboard picture (Help > Keyboard)

- A high resolution picture (`lib/keyboard.jpg`), decoded with GDI+ (JPEG,
  PNG, GIF, BMP), with `keyboard.scr` as the last fallback.
- The window stays above Fuse without taking the focus, so typing goes on;
  it can be resized (down to a quarter), scaled with halftone stretching, and
  opens scaled down if it would not fit on the screen.
- It remembers its place and size.

### BASIC programs as text

- **File > Load BASIC text...**: reads a BASIC program from a text file and
  puts it into memory, replacing the current one.
  - zmakebas style escapes for block graphics, UDGs and other codes; BASin
    `.bas` files (header lines skipped, `\#nnn`, `` \` `` and colour control
    escapes such as `\{f1}`); UTF-8 or Windows-1250.
  - Lines without numbers are numbered 10, 20, 30...; accented letters are
    replaced and reported.
  - In 48K BASIC the program is listed after the confirmation is closed; the
    128K editor is left and entered again so it lists the new program.
  - If a program is running, Fuse asks and resets the machine first.
- **File > Save BASIC as text...**: writes the program in memory as text.

### AY music player

- Plays `.ay` (ZXAYEMUL) music files on a Spectrum +2A with all-RAM special
  paging and the player stub of the format specification. Songs are started
  as ZEsarUX does (registers, player stub, blocks); songs without an init
  routine call their first block, as the format describes (ZEsarUX started
  the processor there, so such songs stayed silent).
- **Opening**: *Media > AY music player...* opens the player without playing;
  *File > Open*, dragging a file onto Fuse or the command line adds the songs
  of the file to the end of the playlist and plays the first one.
- **The running program is kept**: the first song played takes a snapshot of
  the machine; closing the player or Fuse brings it back, so the session
  saved at exit keeps it too.
- **Player window**: file information, the song being played, elapsed time
  and length, a slider to seek (forwards the emulation runs without sound,
  screen drawing or waiting; backwards the song starts again),
  Previous / Pause (real pause) / Stop / Next, List.
- **Play**: *1 song* or *Whole list*, and *Repeat*:
  - 1 song: stop at the end; with Repeat the song again (a song whose music
    goes round just goes on, the elapsed time back to where the round
    starts).
  - Whole list: the next song; at the end of the list stop, or with Repeat
    the first song again.
  - Kept in the settings.
- **Playlist window**: songs of any number of files; Add (several files),
  Add folder, Remove (also the Delete key), Clear list, Up / Down, Load and
  Save list (`.m3u`, lines `path::AY,song` as NEZplug, plain paths add every
  song of a file), Measure lengths, dragging files, folders or lists from
  Explorer; double click or Enter plays; the song being played in bold.
  Resizable (the list follows, the buttons keep their size), with its place,
  size and column widths remembered. The list is kept in
  `fuse-ay-playlist.m3u`.
- **Song lengths are measured**: the first time a song is played, it runs
  without sound, waiting or screen drawing while the AY registers of every
  frame are kept, until the music repeats (the smallest period repeating for
  at least a minute, then back to where the repetition starts). The song
  lasts until the end of the first round; if what repeats is silence, until
  the music stopped. At most 15 seconds; songs that do not repeat get
  5 minutes. A line at the bottom of the window shows the measuring. Lengths
  and the places where the songs go round are kept by file checksum in
  `fuse_ay_lengths.txt`, and override the lengths in the files ("(measured)",
  "(default)").
- *Measure lengths* measures the songs of the list not measured yet, also
  while a song plays (it goes on afterwards where it was).
- **Fading**: a song that goes round fades out in 3 seconds when the player
  leaves it (5 seconds for the 5 minute default length); songs whose music
  ends do not fade.
- **Level meters** of the three AY channels (envelope included), in the order
  of the stereo mode, with a tick box to mute each channel (the meter goes
  on in grey; closing the player turns every channel on again).
- **Volume** and **stereo mode** in the player window, applied at once while
  playing.
- The music goes on while a menu is open, while a window is moved or resized
  (from the click on), while a list opens, and when Fuse is minimized: a timer
  runs the frames when the main loop is held up, and the sound output keeps
  about 300 ms ahead while the player plays.

### Sound

- New AY stereo mode **BAC** (Options > Sound, `--separation bac`).
- The AY volume and the stereo mode can be changed while playing, without
  restarting the sound (the volume scales the amplitudes, a change between
  stereo modes only routes the channels again).
- DirectSound:
  - no old audio played again after an underrun (key clicks were heard twice);
  - data is always written beyond the write cursor; an underrun fades to
    silence in about 2 ms instead of holding the last sample;
  - a buffer of one second: games keep their low latency, the AY player keeps
    about 300 ms ahead.
- No AY register writes are queued while the sound is off, and the AY sound
  generator starts from the AY's current registers when the sound starts again
  (before, notes could stay on after the sound had been off).

### Window and settings

- **Full screen** (F11, *Options > Full screen*, `--full-screen`):
  borderless, integer scaled and centred, taken over from
  [jfroco/fuse](https://github.com/jfroco/fuse); per-monitor DPI awareness.
  The SDL 2 version also gets F11.
- **Resume last session** (*Options > General*, `--resume-last-session`):
  the machine, with the inserted tape and its position, is saved on exit and
  restored at the next start (unless a file to open is given), keeping the
  chosen peripherals.
- **Confirm on exit** (on by default; greyed out while confirmations are off).
- The peripheral options grey out what the emulated machine can't have.
- The menu bar is drawn by Fuse: the selected item on a darker grey, with the
  access letters while it is used from the keyboard.
- Information messages appear without the Windows sound.
- The main window, the keyboard picture and the AY player windows open where
  they were last time (if still on a screen).
- Everything Fuse keeps is in `%APPDATA%\Fuse`: `fuse.cfg`,
  `fuse-windows.ini` (places of the windows), `fuse-ay-playlist.m3u`,
  `fuse_ay_lengths.txt` and the last session. Files of earlier versions are
  moved there at the first start.

### Building

- `build-windows-cross.sh`: builds the Windows Fuse (Win32 user interface,
  DirectSound) from Linux or WSL with MinGW-w64, with libspectrum built as a
  static library, and packages it with its DLLs, ROMs and data files.
- VS Code settings for building from WSL (Ctrl+Shift+B), starting the program
  and IntelliSense for the MinGW-w64 build.
