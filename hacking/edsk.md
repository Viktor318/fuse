# Extended DSK support

This document describes Fuse's EDSK representation, read/write semantics and
fidelity limits. Host snapshot APIs and media decisions are described in the
[embedding reference](embedding-reference.md).

## Format capabilities

EDSK support follows the [extended DSK definition](https://web.archive.org/web/20150406113529/http://cpctech.cpc-live.com/docs/extdsk.html)
and [further extensions](https://simonowen.com/misc/extextdsk.txt).

- Recording mode (FM/MFM) and data rate apply to an entire track. Mixed FM/MFM
  within a track is not representable.
- Sector descriptors preserve raw C/H/R/N values. Effective sector lengths
  clamp N >= 8 to 32K, following the newer specification rather than the
  historical three-bit wrap rule.
- Extended sector headers allow more than 29 descriptors, with the header
  rounded to a 256-byte boundary.
- Multiple sector copies encode changing bytes. Fuse retains the first
  copy's data and marks bytes that differ between copies as weak; identical
  islands need not themselves be weak.
- A non-multiple stored length beyond the nominal size includes literal CRC
  and gap3 bytes. Copies and literal gap data cannot share one sector record,
  so some combinations of weak bytes and gap modifications are unsupported.
- `Offset-Info` records physical track lengths and ID positions independently
  of the advertised sector size. Partial stored data and explicit positions
  can describe overlapping large-N reads without inventing a physical 32K
  data field.

## Internal representation and reconstruction

The disk backend represents physical tracks as bytes with clock, FM and weak
maps. Valid supported `Offset-Info` positions take precedence over inferred
layouts. Without positions, ordinary sectors use legacy reconstruction;
oversized captured reads use placement inferred from ordinary sector sizes
and gap3. Inferred placement is not recovered physical timing.

Full stored N >= 8 records can describe a captured read spanning multiple
revolutions. These observations need not agree with other sectors' captures,
so a single repeating raw track cannot always reproduce them.

For such a record, the disk owns the captured suffix absent from its raw
prefix, plus its emulated data CRC. The CRC is literal when supplied and
otherwise generated from the status flags. This is live media data, not a
retained copy of the source DSK file. Original observations already discarded
on loading cannot be recovered by export.

## Controller reads and physical writes

uPD765 READ DATA, READ TRACK and SCAN use a matching captured stream while
advancing the physical cursor normally; the revolution is not enlarged.
READ TRACK uses the command's N/DTL rather than the ID's size, permitting
CRC/gap read-through. Multi-revolution transfers receive enough watchdog time
for their byte count and clock rate.

Physical writes update the corresponding byte in every captured revolution.
Partly overwritten reads retain their existing CRC bytes rather than receiving
a freshly generated valid CRC. Rewriting a capture's ID or sync invalidates
its old address. Write-protected attempts leave it intact. Track replacement
and disk closure release the corresponding observations; side merges transfer
ownership with the physical tracks.

This is sector-observation emulation, not a claim that contradictory captures
reconstruct one physically realizable flux track.

## Export and fidelity limits

Ordinary Save and Save As analyse the tracks before selecting standard CPC
or extended DSK for `.dsk`. Classic CPC is selected only for its supported
implicit layout and uniform geometry; other representable layouts use EDSK.
Snapshot inclusion uses the same analysis. Explicit EDSK output retains that
format.

EDSK export reconstructs current media without rereading the source file or
retaining an additional original-image copy. It uses copies for current
weak-byte maps, literal CRC/gap bytes where needed, extended sector headers,
and `Offset-Info` for current track lengths and ID positions.

Analysis builds a per-track encoding plan and validates sync and address
marks, CRC representation, recording mode, weak regions, payload extents and
captured read streams. Every byte and map bit must belong to a representable
region or canonical padding; extra clocks, mixed encoding and unsupported
layouts are rejected rather than silently flattened. Classic selection also
checks the implicit positions and capacity used by its reader. The one
exception is the index address mark a controller writes when formatting a
track: it is left out, as no image of this format can record it. The selected
plan is then serialized once, without decoding the output in production.
Export does not alter mounted media or use temporary files.

Extended DSK saves and SZX/RZX embedding preserve oversized read streams.
Formats unable to represent those streams are rejected before opening the
output file. Snapshot-level omissions, controller-state loss and host decisions
are separate from image-format fidelity; see the embedding reference.

## Regression tests

The `edsk-export` host-operation test generates independent fixtures and is
included in `make check-host-operations`. Tests save, reload and independently
compare the raw tracks/maps and captured read streams. Negative fixtures check
that preflight rejects unrepresentable state without modifying mounted media.
No download is required by the regular suite.

Optional inputs:

- `FUSE_TEST_EDSK_EXAMPLES`: directory containing the extracted
  [published synthetic examples](https://simonowen.com/misc/extextdsk_samples.zip).
- `FUSE_TEST_EDSK_OUTPUT`: existing directory in which to retain exported
  examples.
- `FUSE_TEST_EDSK_MANIFEST`: file containing a newline-separated list of image
  paths for read-only codec coverage. Read rejections are reported separately
  from exact export/reload checks.
