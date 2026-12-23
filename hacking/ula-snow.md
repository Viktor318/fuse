# ULA snow collision model

`ula_snow_classify()` remains a pure classifier. `ula_snow_observe()` adapts
real Z80 refreshes to it and captures frame-local bitmap/attribute overrides.
Rendering is enabled by default on 16K/48K/128K/+2, independently of optional
diagnostic tracing. No CPU state, screen RAM, timings or events are changed.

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
qualification, which requires fixture/version-qualified hardware comparisons.
Timing variants of the photographed machines remain unknown.

## Eligibility and mapping contract

Only the explicitly selected 16K, 48K, 128K and +2 profiles are enabled. ASICs,
clones, and presently unqualified 48K NTSC/128E profiles are rejected even when
provided with contended RAM and matching display timings.

The caller resolves the **refresh address**, not the opcode PC, through the
current CPU read mapping. Supply the physical 16K RAM page number and contention
flag; supply page -1 for ROM, disconnected memory or a non-system-RAM source.
The classifier itself does not inspect the emulator's mapping or read memory.
This keeps the interface independent of CPU/display globals and makes it
possible to test paging inputs independently of the CPU hook.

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
R increment performed by the classifier. Integration tests assert this hook
convention; the external antirez core's apparently pre-increment refresh address
must still be qualified before using it as a hardware byte oracle.

On 128K/+2 the replacement page follows the hardware-derived table:

| Refresh page | Display 5 | Display 7 |
| --- | --- | --- |
| 1 | 1 | 3 |
| 3 | 1 | 3 |
| 5 | 5 | 7 |
| 7 | 5 | 7 |

A duplicate result targets the odd column but identifies the preceding even
column's ordinary offsets and displayed page. It does not apply refresh-R
substitution or the replacement-page table. The renderer retains the actual
first bitmap/attribute pair (including preceding overrides), rather than
rereading these addresses from changed RAM at frame-render time.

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

## Real-core observation (before rendering)

`Z80_OBSERVE_REFRESH` observes without incrementing R, adding waits or creating
events. Ordinary M1/HALT use actual end minus one. Prefix M1s are observed after
the existing R increment; DD/FD-CB's displacement and final opcode are ordinary
reads, not extra M1s. DD/FD fallback decodes an already-observed opcode, so its
jump to `end_opcode` must bypass the observer. The computed-goto check list has a
separate optional `snow_refresh` check; placing code merely before the label
would silently skip ordinary fetches in the threaded dispatch configuration.

Interrupt acknowledgement includes two inserted waits: its refresh T4 starts at
entry+5. NMI's refresh T4 starts at entry+3, before its additional internal state.
These observations do not change existing entry cycles, stack accesses or RZX
instruction offsets. IRQ/NMI `pc` is the resumed/return PC, not a memory-supplied
opcode address. R is canonicalised from the low seven counting bits and R7.

The owner-thread `ula_snow_set_observer()` callback borrows a complete record of
current refresh mapping, timing and classification. It must not execute or mutate
the emulator, and its registration may only change between core turns. No trace
is active by default. `ula_snow_active` now enables the CPU path for rendering OR
tracing; stopping a trace must not disable rendering. The GNU threaded dispatch
skips the primary observation block only when neither consumer needs it. I's
bit 6 rejects uninteresting refresh ranges without a call or mapping lookup,
and is rechecked dynamically: `LD I,A` can enter the eligible range during the
same core turn. CORETEST compiles out all observation/check-list references
and has no new module link dependency.

`unittests/ula_snow_refresh.c` exercises actual CPU instructions, both early/late
variants, fast and contended opcode locations, CB/ED/DD/FD, repeated/mixed and
ignored prefixes, DD/FD-CB, repeated HALT, LD I/A/R ordering and R7 wrap, all
interrupt modes, NMI, RAM mapping versus ROM overlays, 128K odd/even banks,
16K/+2 support and +3 rejection. It checks refresh counts/timestamps, total
cycles, R and unchanged RZX offsets. Tests also run with `--enable-smallmem`;
Snow Hold CSVs are byte-identical in both decoder configurations.

Existing HALT bookkeeping retains the PC at the HALT opcode for repeated fetches,
where hardware presents the following address. The diagnostic PC reports that
existing core fetch PC; within-page HALT refresh timing/counts are covered, but
opcode-address contention at a RAM boundary remains a separate pre-existing
core issue. Do not interpret this work as correcting that boundary behaviour.

## Lua diagnostic capture

```lua
fuse.trace_snow("/absolute/output/refresh.csv", 100000)
fuse.run { frames = 3 }
local written, dropped = fuse.stop_snow_trace()
fuse.expect(written > 0 and dropped == 0, "incomplete trace")
```

The explicit path authorises overwrite; a second active trace is rejected before
opening another file. The limit is 1..1000000 records (default 100000). The CSV
contains eligible-range refreshes on supported machines, including noncollision
phases, with sequence, frame-local time, PC, I, R, cycle, machine, refresh page,
contention flag, screen page, effect and source offsets/page. Cycle values are
0=M1, 1=IRQ, 2=NMI, 3=repeated HALT; effects are 0=none, 1=replace, 2=duplicate.
None-effect display fields are zero, not a pixel 0 collision. Time can rewind on
frame transitions, reset, snapshot load or machine selection; sequence is a
record index, not a frame count. The model is not a full Z80 bus trace.

Files are closed automatically on script return/error, with write/close failures
reported as errors. Automatic cleanup does not assert completeness; qualified
runs must explicitly stop and inspect dropped records. Capture is disabled at
shutdown. These CSVs are explicit diagnostic outputs, not PNG/PCM entries in the
standard result artifact map. Lua tests cover bounds, invalid paths, duplicate
start, automatic close, R ordering and identical CPU state with tracing enabled
or disabled, including RZX recording/playback with contended I.

`unittests/fixtures/snow/refresh_traces.py` uses authenticated Snow Hold bytes and
retained baseline snapshots. It reconstructs the loop's 33 M1s per 224-T-state row
from the supplied assembly, including five prefixed LD IX,0 and the LD A,R pair.
Over three complete active displays each variant produced 29094 observed
refreshes overall, with all 192*33*3 loop refreshes matching time, opcode PC and R.
Independent fetch-event enumeration predicts:

| Variant | Replacement columns | Duplicate target columns |
| --- | --- | --- |
| Early | 0,14,28 | 11,25 |
| Late | 12,26 | 9,23 |

Each listed column occurs 576 times (192 lines x 3 frames). The early replacement
pattern agrees with both 48K photographs. Duplicate columns and the late pattern
are model/assembly predictions, not new independently measured hardware facts.
The photographed machines' timing variants remain unclassified; full rendered
hardware comparison is still later work.

Before default-on rendering was added, a paired five-repeat, 50000-frame
snapshot replay against a saved pre-hook
83ab8fb5 executable measured median ratios after/before: fast I=$3F 1.020,
fast I=$40 0.997, contended I=$3F 0.967, contended I=$40 0.992. CPU states matched exactly. Process timing includes startup
and is host/layout sensitive, so these are observations, not a guarantee of zero
cost. The initial per-refresh out-of-line disabled path was measurably slower and
was replaced by the optional threaded check. Default-on rendering has its own active path and needs separate performance
qualification, described below.

## Frame-local rendering

`display_dirty.c` owns 192 per-line masks and captured bitmap/attribute byte
arrays. `display_write_if_dirty_sinclair()` consumes these in place of RAM;
colour parsing, FLASH/BRIGHT, redraw caching, dirty rectangles, scalers and
logical capture use the existing path. No screen-memory byte is patched.

A replacement captures its selected physical RAM page and both source bytes in
the refresh callback, before any later opcode writes or bank changes. A
duplicate commits through the even chunk and copies its latched low 16 bits from
`display_last_screen`, including any override. The first fetch lies inside the
same M1 as the duplicate refresh, with no intervening CPU write. This makes the
existing deferred renderer a valid source latch in the current instruction/event
model; it does not assume independent DMA can run between those phases. Fetch
coordinates, not global `tstates`, are used for that commit because IRQ/NMI
callbacks observe the refresh before advancing their entry-cycle clock.

Overrides mark clean targets maybe-dirty. A target already committed by an eager
critical flush is corrected immediately; later RAM writes cannot replace its
captured bytes. At each emulated display-frame completion, the critical region
is flushed BEFORE masks expire. Expiry queues every affected chunk for ordinary
RAM rendering in the next frame, even with no RAM write. This restores clean
pixels and is independent of frontend presentation skipping. The completed
image remains in `display_last_screen` for capture/movie readers after expiry.

Successful machine reset calls `ula_snow_reset()` after ROM/RAM and mapping
restoration: it clears in-flight overrides, rebases the critical cursor and
selects profile support while retaining the last rendered image.
Generic UI `display_refresh_all()` does not discard active fetches. SZX loading
therefore drops stale renderer state; a snapshot does not serialise historical
fetch latches, so a partially completed frame after load is not a reconstruction
of its pre-save pixel history. Allow complete settling frames for comparisons.

`unittests/ula_snow_render.c` checks captured bytes and unchanged RAM, redraws
without target writes, subsequent clean restoration, writes behind the beam,
first/last screen chunks, duplicate latching (including an existing override),
real 128K bank/screen changes, skipped presentation, reset, in-memory snapshot
restore and unsupported-profile switching. These run without external TAPs.

Optional end-to-end checks:

```sh
python3 unittests/fixtures/snow/rendering.py ./fuse-lua ./roms \
  --reference-executable /path/to/pre-rendering/fuse-lua
```

The runner uses authenticated retained Snow Hold snapshots for both timings.
Tracing on/off (including frames after stop) must produce identical PNGs,
CPU state and SZX bytes. With a pre-rendering reference, active snow must alter
PNGs but leave CPU/settings/SZX byte-identical; exit via Space, clean snapshot
reload, soft reset and switching to +3 must converge to the reference's clean
images. Thus a correct location alone cannot hide dirty-restoration or RAM
pollution bugs. These are functional checks, not emulator-derived hardware
goldens, and do not alter `expectations.json`.

All ten initial TAP workflows still have byte-identical CPU/settings and SZX
state versus baseline. Seven captured PNGs change; snow.tap late and ULA128 in
both timings do not. A three-frame ULA128 early trace has 34743 eligible refreshes
and zero classified collisions at its retained stage. This needs fixture-stage/
phase qualification before claiming ULA128 coverage; unchanged pixels alone
are not a rendering verdict. Hardware qualification is now documented in
`hacking/ula-snow-qualification.md`: 48K early has photographic spatial support,
but 128K sign-off remains blocked by fuse-du5c.13. No exact RGB/byte match or
photographed machine timing classification is inferred.

Initial three-pair, 50000-frame process benchmarks versus ec4d7cec measure ratios
1.019 fast I=$3F, 1.980 fast I=$40, 0.981 slow I=$3F, 1.305 slow I=$40, with identical
CPU state. Normal-I overhead is small in these samples, but continuously eligible
I=$40 can be substantially more expensive. These shared-host measurements are
not a final budget: retain them for fuse-du5c.9 rather than calling the affected
path free. No floating-bus behaviour was changed.
