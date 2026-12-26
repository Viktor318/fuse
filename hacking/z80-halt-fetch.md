# HALT dummy-fetch correction

This is a **separate CPU-defect correction**, not part of the snow-origin
adjustment: it intentionally corrects HALT-boundary contention and ASIC
retained data derived from the wrong dummy-read address. No TAP or CPU
clock constant is adjusted.

## Evidence and defect

Zilog's Z80 CPU User's Manual, edition **UM008003-1202**, printed page 18
(PDF page 36), describes HALT cycles as normal M1 fetches with memory data
ignored and an internal NOP forced. The PC/instruction-fetch descriptions
establish the normal transfer/increment relationship. The publisher mirror
used was `https://www.meditronik.com.pl/doc/plus/um0080.pdf`; the current
Zilog URL redirects to a maintenance page. The consulted copy is 306 PDF
pages, SHA-256 `dd4665fef6a5a64a06269e6132b9366c8ca03d4d291f301a3864e7e7127d70f0`.
That document is not redistributed here.

Its HALT/M1 contract is corroborated by an independent reference Z80
implementation probe run at a pinned upstream commit (kept outside the tree,
not redistributed). Twelve bus probes cover HALT at 3FFF/7FFF/BFFF/FFFF and
unprefixed/DD/FD entry. They supply DD on subsequent reads and observe
repeated M1 addresses **HALT+1**, including FFFF->0000, with HALT remaining
asserted and R counting each M1. This is independent software corroboration
of a documented digital contract, not a physical analogue capture.

Fuse previously decremented PC on entry to HALT, then repeatedly contended
and read that parked address. It also decoded whatever byte was read:
changing that byte could execute another instruction while the halted flag
remained set. The boundary test demonstrates a real timing error, not just a
trace discrepancy: 48K HALT at 3FFF, initial M1 at 14335, then the first
dummy M1 finishes at 14343 before the fix instead of 14345, because the
two-T contention at 4000 was missed.

## Correction and compatibility

`z80_ops.c` now resolves a physical `fetch_pc = PC + (halted != 0)` for each
M1, including 16-bit wrap. It recomputes after debugger commands that may
change PC or HALT state. This address drives:

- actual M1 contention and memory read;
- address-sensitive early/late peripheral M1 decoding;
- M1/HALT refresh diagnostic addresses.

The real read still happens, including ASIC retained-bus effects. At the
mandatory `end_opcode` point, a halted CPU ignores that data. Reusing the
existing HALT handler keeps the parked-PC representation stable without
adding an instruction, R increment or cycle. Placing this at a mandatory
dispatch label is important: optional computed-goto checks can otherwise
skip interstitial code.

This deliberately **preserves Fuse's legacy architectural/debugger/snapshot
PC** at the HALT opcode. IRQ/NMI exit already adds one; that remains exactly
one increment, including wrap. Profiler, debugger and automation PC
conditions keep that representation. Snapshot load/save retains it too; this
is not a separate snapshot-format convention change. Modifying memory under
a halted CPU no longer accidentally resumes execution; it needs an interrupt
or an explicit HALT-state change.

Snow diagnostic `cycle=3` records report the real dummy-fetch bus address,
not the parked PC. Thus their `pc` differs from `fuse.registers().pc` by one
during HALT. IRQ/NMI records continue to report resumed/return PC.
Pre-correction traces must not be claimed byte-identical: the compatibility
audit permits only the specified HALT address correction, with every other
field compared exactly; the standard strict comparison helpers are not
weakened.

Within a mapping/contention region, CPU timing and architectural state are
unchanged. At a boundary, timing changes intentionally to use the hardware
fetch address. ASIC retained data also intentionally comes from that address,
although the CPU ignores it. No blanket claim of compatibility with
recordings that relied on the old CPU defect is made; RZX format and
accounting are unchanged.

## Tests

`unittests/z80_halt.c` covers **2160** combinations: 48K, 128 and +2,
early/late, fast/slow upper-bank choices, four mapping boundaries,
unprefixed/DD/FD HALT, original-opcode mutation/no mutation, and eight
active contention phases plus blanking. Private CPU read views supply
controlled bytes without changing actual ROM/RAM, preserving real contention
metadata. Checks include literal independent wait arithmetic, real time/R/M1
count, actual fetch addresses, forced data ignore, parked PC, and unchanged
normal RZX offset.

Additional checks cover IRQ/NMI return addresses and RZX accounting at all
four boundaries, HALT-state SZX encode/decode/load, and a real Interface 1:
parked PC 0007 must page on dummy fetch 0008, and parked PC 06FF must unpage
on dummy fetch 0700. This ensures the correction is not confined to
diagnostic output.

Eight new `halt_bus_*` core-test vectors independently spell out normal
four-T MC/MR sequences and expected registers. Existing vectors remain
unchanged. The ASIC retained-bus test supplies 54 at the actual next byte,
expecting 55 after OR 1, then 22 expecting 23, while the original HALT byte
is changed to C3. Both bytes remain unexecuted and PC stays parked. This
corrects a synthetic test's old address assumption, not an original hardware
TAP or photographic expectation.

## Qualification

- Normal and small-memory full `make check` and `make test` pass, and the
  fixture Python tool tests pass.
- Fresh original ULA128 loads and the forum timing cases retain exact
  CPU/settings, whole SZX and PNG output versus a saved pre-correction
  binary. Every refresh-trace field is exact except the specified
  +1/wrapped bus address on repeated-HALT records; the audit does not allow
  time/R/IRQ/bank changes or arbitrary trace differences.
- Paired photographic samples, untraced repeats and restoration runs pass;
  either-variant byte-column acceptance still holds.
- 50000-frame synthetic fast/slow x I=$3F/$40 cells, order-alternated
  before/after pairs, retain exact CPU state, whole SZX and PNG. Median wall
  ratios are roughly **1.01-1.02**; small differences are noisy and
  layout-sensitive, so this is an incremental observation, not proof of
  performance neutrality.
- A full RZX library regression (several thousand unique recordings,
  hundreds of millions of frames) shows byte-identical termination, frame
  counts and final machine state before and after the correction on every
  recording, including identical failure modes on malformed recordings.
- Focused ASan/UBSan CPU/snow/paging/ASIC checks pass. Full sanitizer
  qualification remains blocked by an independently reproduced, pre-existing
  ROM-mapping use-after-free unrelated to this change.

## Related known limitations

- The +2/+3 SZX alternate-timing restoration limitation in libspectrum is a
  separate pre-existing issue; HALT round-trip tests intentionally use early
  48K rather than hide it.
- Peripheral automapping on later prefix-byte M1s is a separate
  source-inspection lead; it is not claimed fixed or established as a
  runtime bug here.
