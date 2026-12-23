# ULA snow: Lua and photographic qualification

## Verdict

This is a **partial hardware qualification**, not a pixel-perfect sign-off.
No production timing, classifier, CPU or rendering code was changed for this
experiment. Independent `expectations.json` and photo metadata are unchanged.

- Snow Hold on **48K early** reproduces the twelve-band structure and gap
  streak columns **0/14/28** of both Ferranti photo 6190 and recreated-ULA
  photo 6191. The supplied binary on late timings instead gives **12/26**.
  Thus early is spatially compatible with those photographs; the photographs'
  actual timing variants and exact binaries remain **unknown**, not classified.
- Snow Hold on 128 early and late does **not** reproduce photo 6192's four
  principal columns 2/10/16/28. Its supplied assembly explicitly targets 48K;
  this is an observational discrepancy, not a calibrated 128 timing verdict.
- The current ULA128 stage gives **no snow or duplicate hits** in either
  timing variant. This conflicts with the author's qualitative description of
  that test demonstrating the double effect. Full 128K hardware sign-off is
  blocked by **fuse-du5c.13**; zero changes are not counted as a passing test.
- Photo 6268 is still excluded: unidentified program and uncalibrated active
  area. Neither its three bands nor its tails become a new emulator golden.

## Inputs and reproduction

Implementation: `c8eb8da9` (task 6). Lua/null build, normal decoder, default
Double-size logical capture. Tested executable SHA-256:

```
fd00a02a0a595a8d6e000679786ca4960d4071002fa1390284be75c1ca63e984
```

No-snow functional control: saved `ec4d7cec` fuse-lua, SHA-256:

```
a47019ef5c318055bd1f659f07a05db5f0f8f0ab3ce9d91388f382b692cf28dc
```

The control is used for CPU/RAM preservation and locating altered pixels,
**not as the hardware oracle**. TAP identities are pinned in
`unittests/fixtures/snow/programs.json`; the four original photos and approximate
quadrilaterals are pinned in `hardware-oracles.json`. Redistribution permission
is not established for the photos and non-Snow-Hold TAPs; none is shipped.

With Pillow and the private inputs from earlier qualification stages:

```sh
python3 unittests/fixtures/snow/qualify.py ./fuse-lua ./roms \
  --reference-executable /path/to/ec4d7cec/fuse-lua
python3 -m unittest discover -s unittests/fixtures/snow -p 'test_*.py'
```

`--snapshots`, `--photos`, `--output` and `--frames` override the defaults.
All fixtures/photos must authenticate; malformed or missing required inputs
fail rather than silently reducing the qualification matrix. Default eight
sample positions, permitted 2..32. Evidence is retained under ignored
`unittests/fixtures/snow/qualification-output/`:

- `analysis.json`: inputs, hashes, all per-frame measurements and traces' counts.
- `<case>-01` through `-08`: Lua script, result.json, full presented/logical
  `screen.png`, cropped `active.png`, binary spatial `difference.png`,
  refresh.csv, complete state.szx and stderr.
- Corresponding `-control` directories: no-snow execution from identical input.
- `-repeat`: fresh-process, untraced first-frame repeat.
- `-restore` / `-restore-control`: genuine Space exit or explicitly named reset.
- `snowhold-128-{early,late}-entry`: authenticated TAP startup and saved entry.
- `comparison-6190.png`, `comparison-6191.png`, `comparison-6192.png`: side-by-side
  photo, early and late images, with no automatic colour correction.

The ten pre-existing checkpoints are checksum-verified against the retained
baseline summary. Two additional Snow Hold 128 checkpoints are made by actually
loading the same TAP, requiring I=$40 in its known RAM routine, then settling 20
frames. Actual machine and restored late-timing setting are checked.

The eight consecutive frame positions are replayed as prefixes 1..8 from one
checkpoint in separate fresh processes, not claimed to be a continuous camera
recording. A first-frame A/A repeat with tracing disabled must match PNG, CPU,
settings and whole SZX bytes. Every sampled final frame is traced with a bounded
100000-record limit and zero dropped records. There is no POKE, artificial
clock shift or modified TAP used to obtain a match.

## Photographic measurements

Only the active 256x192 area is compared. Default 640x480 captures have a 64/48
pixel left/top border and a 512x384 active region; nearest-neighbour reduction
recovers the logical pixels. Reject different capture sizes instead of silently
stretching them. Source photo rectification retains the earlier approximately
±2 logical-pixel geometric uncertainty and does not undo CRT barrel distortion.

Use the existing inspection predicate `max(R,G,B)>=100 && max-min>=45`, not an
exact Spectrum colour decoder. Middle gap rows come from the independent photo
helper, excluding the ambiguous final gap. A dominant gap column has at least
25% coloured samples; coloured row runs require 35% coverage for at least three
rows. These coarse features are meaningful for Snow Hold, not a semantic band
classification of the other test cards. Independent synthetic geometry tests
check crop, thresholds, margins, differences and 128 line-relative phase math.

| Reference | Photo gap columns | 48K early | 48K late | Interpretation |
| --- | --- | --- | --- | --- |
|6190 Ferranti |0/14/28 |0/14/28 |12/26 | Early spatial match only |
|6191 recreated ULA |0/14/28 |0/14/28 |12/26 | Same geometry, separate colour oracle |
|6192 original128 |2/10/16/28 | — | — |128 candidate below does not match |

All three usable photos and all Snow Hold candidates have twelve measured
coloured runs. Photo band boundaries differ by roughly 1–2 rows from the
candidate's 8-on/8-off boundaries, consistent with the stated geometric/CRT
uncertainty, not proof of exact scanline identity. With the independent streak
intervals expanded by two pixels, 100% of measured coloured gap samples in both
48K photos and the early candidate lie inside them; the late candidate has 0%.
For 128, the photo has 97.7% in its expected four intervals, while both candidates
have 0%; their dominant gap columns are 0/30, with further sparse first-band marks.

The coarse horizontal and twelve-band match does **not** establish exact source
bytes. Fine bright strokes, saturation and apparent colour distributions visibly
differ in the side-by-side images. Do not assume those differences are all
analogue effects: the photographed binaries are unauthenticated. Camera colour,
composite/RGB conversion, ringing and recreated-ULA differences also prohibit
an exact RGB pass/fail. Exact byte/duplicate identification from these photos
remains unresolved (fuse-du5c.10). Full PNGs preserve the bottom interval for
inspection, but the photos do not independently resolve its exact last scanline.

## Fixture matrix and stability

Counts below are classified replacement/duplicate events in one sampled frame,
not necessarily visible changed pixels. Pixel differences are active-area
pixels against that frame's no-snow control, not against a photographic RGB
image. Every count is unchanged across all eight sampled positions.

| Fixture / machine | Timings | Replace / duplicate | First-frame changed pixels | Distinct images /8 |
| --- | --- | --- | --- | --- |
| Snow Hold /48 | early |576 /384 |4749 |1 |
| Snow Hold /48 | late |384 /384 |3691 |1 |
| Snow Hold /128 | early |379 /181 |2860 |1 |
| Snow Hold /128 | late |379 /181 |2860 |1 |
| snow.tap /48 | early |0 /191 |910 |1 |
| snow.tap /48 | late |0 /0 |0 |1 |
| snow48+ /48 | early |640 /640 |7985 |2 |
| snow48+ /48 | late |640 /640 |7985 |2 |
| snow128+ /128 | early |640 /640 |7985 |2 |
| snow128+ /128 | late |641 /641 |7891 |2 |
| ULA128 /128 | early |0 /0 |0 |1 |
| ULA128 /128 | late |0 /0 |0 |1 |

Snow Hold 48 early has 192 replacements per column 0/14/28 and 192 duplicates per
column 11/25; late has 192 replacements per column 12/26 and 192 duplicates per
column 9/23. The gap streaks alone cannot validate duplicates within the bands.
The table tests exercise both effects across the width: early each even/odd
column receives 40 replacements/duplicates respectively; 128 late has one extra
replacement at column 6 and duplicate at column 3. These are measured outcomes,
not new expected-image goldens or claims of table correctness against hardware.

The two-image table sequences are not evidence of nondeterministic rendering:
collision times and columns stay fixed, while the captured first replacement R
changes 6->7 between sampled frames 2/3 (48K both timings) or 5/6 (128K early),
and 7->8 between frames 5/6 on 128K late. The no-snow controls'
CPU/SZX states agree with the candidate, and all underlying screen bytes stay
unchanged. These cards have no FLASH attributes. This changes substituted
source addresses without changing phases.
Longer-term rates, user tuning-table controls and matching hardware recordings
remain unqualified.

The original snow.tap has no dependable frame alignment. This retained stage
has only an early duplicate at column 1 for 191 lines and no late hits. It is not
a useful full-snow oracle. The author explicitly warns that running columns can
be absent and loading acceleration affects their speed; his suggested PC Ctrl
modifier must not be silently translated into a Spectrum Caps Shift press.
These runs preserve the existing trapped/accelerated-load checkpoints rather
than asserting equivalence to real tape loading or arbitrary power-on phases.

## ULA128 discrepancy

Each timing variant records 11581 guarded refreshes/frame. During active video,
contended-system-RAM refreshes occupy only model phases 3 and 7, 1544 records each;
phases 2 and 4 are empty. Both PNGs are exactly the no-snow control, in all eight
samples. Active records are ordinary M1s, not HALT refreshes: the separate HALT
fetch-address boundary issue (.12) does not explain these observations.

[Weiv's hardware report](https://hype.retroscene.org/blog/1089.html) explicitly
names ULA128 by azesmbog/zebest as showing the double effect; see also the
[original discussion](https://spectrumcomputing.co.uk/forums/viewtopic.php?t=8240).
This is a literature/fixture discrepancy, not an authenticated paired hardware
measurement of this exact TAP. Group-origin/IRQ alignment, fixture stage and
hardware/test-version differences still need independent calibration. Advancing
or delaying a model constant by one merely to produce hits would not qualify it.
Task 13 records that work and blocks completion of task 9 compatibility sign-off.

## Integrity and restoration

All 96 sample/control pairs have identical CPU/machine state, settings, decoded
physical RAM pages **and byte-for-byte whole SZX files**. The first 6912 bytes of
screen banks 5/7 (where present) also remain identical to their entry checkpoint
through every sampled frame. This separately rules out software VRAM animation
as the explanation for the changed snow pixels in these retained stages.

All 12 fresh untraced repeats reproduce their traced first frame exactly.
All 12 restoration/control pairs converge to identical CPU/settings/SZX and clean
PNG. Snow Hold exits through the real Space polling path, with I=$3F confirmed,
on both models and timings. For the other four programs, restoration is tested
with a soft reset, **not falsely described as an authenticated software exit**.
Frame skipping, clean snapshot reload and unsupported-model switches have
additional functional tests from task 6; no new physical 48NTSC/16K/+2 or
floating-bus qualification is implied by this experiment.

No hardware goldens, copyright-restricted inputs, PNGs, snapshots or traces are
added to the distributable sources. The result is useful 48K spatial evidence
and explicit unresolved 128K qualification, not permission to label every profile
hardware-accurate.
