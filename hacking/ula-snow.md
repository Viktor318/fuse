# ULA snow collision model

`peripherals/ula_snow.c` is a pure classifier, not yet connected to Z80 fetches
or the display. It changes no CPU state, RAM, timings, events or frame contents.
It is deliberately separate from the later refresh-hook and rendering work.

## Time convention

Pass the **start of the fourth T-state of the actual M1**, including any initial
contention delay. An exclusive M1-end timestamp must be reduced by one. Do not
pass the instruction start, uncontented schedule, or an ordinary memory read
sampling time. Do not add contention for the refresh address itself.

The ULA eight-T-state group origin comes from:

```c
machine_current->line_times[ DISPLAY_BORDER_HEIGHT ] +
  4 * DISPLAY_BORDER_WIDTH_COLS
```

`line_times[]` marks the left edge of Fuse's displayed **border**, not the first
active pixel. The expression above gives 14336 for early 48K and 14362 for early
128K/+2. Existing late timings add exactly one. Do not add another late-timing
correction. The contention origin is one T-state earlier and must not be used
as this group's origin.

The third T-state (zero-based phase 2) causes snow on the even column; the fifth
(zero-based phase 4) duplicates the even fetch into the odd column. Other phases,
borders and retrace produce no effect. A row has 16 groups, hence 128 active
T-states; scanlines have 224 T-states on 16/48K and 228 on 128K/+2.

Example timing anchors, independent of classifier arithmetic: Snow Hold's M1s
at 14335, 14391 and 14447 have fourth T-states at 14338, 14394 and 14450. Their
replacement columns are 0, 14 and 28, agreeing with the qualitative 48K hardware
photographs. This checks the convention; it is **not** full CPU/photographic
qualification, which requires the later hooked emulator. Timing variants of the
photographed machines remain unknown.

## Eligibility and mapping contract

Only the explicitly qualified 16K, 48K, 128K and +2 profiles are enabled. ASICs,
clones, and presently unqualified 48K NTSC/128E profiles are rejected even when
provided with contended RAM and matching display timings.

The caller resolves the **refresh address**, not the opcode PC, through the
current CPU read mapping. Supply the physical 16K RAM page number and contention
flag; supply page -1 for ROM, disconnected memory or a non-system-RAM source.
The classifier itself does not inspect the emulator's mapping or read memory.
This keeps the interface independent of CPU/display globals and makes it
possible to test paging inputs before adding any hot-path hook.

16/48K requires I=$40..$7F, RAM page 5 and screen 5. 128K/+2 additionally accepts
I=$C0..$FF when its mapped RAM is contended. Only odd physical pages 1/3/5/7
qualify. I=$80..$BF never qualifies. A contended opcode fetch does not preclude
snow; the caller must use its actual delayed M1 timing.

## Result

`ULA_SNOW_NONE` returns every field zero. Otherwise the result gives the target
scanline and eight-pixel column, source RAM page and bitmap/attribute offsets.

For replacement, source offsets preserve bits 13..7 and substitute only bits
6..0 of the supplied refresh R. Bit 7 of R is ignored. The caller supplies the
incremented refresh value; this is an explicit interface convention, not a new
R increment performed by the classifier. The exact Z80 hook ordering remains
part of CPU integration; the external antirez core's apparently pre-increment
refresh address must be qualified before using it as a byte oracle.

On 128K/+2 the replacement page follows the hardware-derived table:

| Refresh page | Display 5 | Display 7 |
| --- | --- | --- |
| 1 | 1 | 3 |
| 3 | 1 | 3 |
| 5 | 5 | 7 |
| 7 | 5 | 7 |

A duplicate result targets the odd column but identifies the preceding even
column's ordinary offsets and displayed page. It does not apply refresh-R
substitution or the replacement-page table. A later fetch consumer must retain
the actual first bitmap/attribute pair (including preceding interference), not
reread these addresses from potentially changed RAM at frame-render time.

## Independent tests

`ula_snow_unittest()` runs in the normal internal test suite. Its reference
builds an event schedule by enumerating rows and even columns, rather than
calling production timing helpers. It uses independently fixed absolute group
origins, a literal banking matrix, arithmetic attribute addresses, and explicit
bit placement for bitmap addresses.

Coverage includes:

- Every T-state of complete early/late frames, including all border edges.
- All supported profiles, odd refresh pages and displayed screen choices.
- Every I value, all eight phases, even/non-RAM pages and contention disabled.
- Every R value at every bitmap row/even column, both effects and both screens.
- Preservation of address bit 7 and independence of duplicate results from R.
- Early(t) = late(t+1), no cumulative adjustment, and frame-end rejection.
- Explicit negative-profile sweeps in both timing variants.
- Snow Hold timing anchors and invalid geometry/page inputs.

Run `make check` or `./fuse --unittests` after building. No external TAP, image
processing dependency or photographic image is required for these tests.

## Evidence and limitations

Mechanism and phase model: Weiv's updated hardware report,
https://hype.retroscene.org/blog/1089.html and discussion
https://spectrumcomputing.co.uk/forums/viewtopic.php?t=8240 . In particular use
its corrected seven-bit substitution and April 2023 banking table, rather than
the older whole-low-byte description reproduced elsewhere.

Independent visual observations and uncertainties are recorded in
`unittests/fixtures/snow/`. The user's book scan, Chapter 23 pp246–248,
corroborates refresh/RAS interference but does not establish absolute phase
constants or 128K banking. Die netlist emu-russia/ula @2921a09 and board model
antirez/c64-hw-simulator @4d264bb provide useful circuit cross-checks, not yet
qualified independent snow simulators. Their caveats are recorded on Beads
fuse-du5c.4/.5/.7. No third-party implementation code was copied into this model.

The test oracle is independent **code**, but intentionally tests the same
published hardware hypothesis. Passing it does not establish unmeasured silicon
behaviour, interrupt/HALT refresh waveforms, frontend rendering, floating-bus
changes, or physical 128K instability. Those are not silently claimed here.
