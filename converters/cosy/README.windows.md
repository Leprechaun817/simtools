# cosy on Windows

`cosy` converts between host text files and CDC 1700 COSY compressed card decks.
Each text line represents one card of up to 80 columns. The source-folder
executable runs on Windows x64 with KERNEL32.dll and msvcrt.dll.

## Commands

| Command | Result |
| --- | --- |
| `cosy -c archive.csy file [file ...]` | Packs one or more text decks into a single archive, in argument order. |
| `cosy -d archive.csy` or `cosy archive.csy` | Extracts the decks into the current directory. |
| `rawtap -e distribution.tap`, then `cosy -d 00006.dat` | Extracts SYSDAT from the sixth member of the MSOS 5 SL136 distribution. |

For example, `cosy -c sources.csy deck_UTIL source.txt` produces a named
`UTIL` deck and an unnamed deck. Extracting in an empty directory produces
`deck_UTIL` and `00001.deck`. Numbering starts at zero and counts all decks.
For labelled inputs, the final path component supplies the name after `deck_`.
Up to six representable characters are accepted. An unusable name falls back
to positional numbering. A repeated name during extraction also receives its
positional filename. Successful outputs replace existing files of the same
name. The archive and named source files are protected from aliasing.

## Card representation

The writer emits the simtools compact convention. It encodes a `CSY/` header
and an `END/` card for each deck, then pads the combined stream with NUL bytes
to the next multiple of 384. An exactly aligned stream receives zero additional
bytes. For SIMH tape transport, `rawtap -c decks.tap -r 384 sources.csy`
writes those blocks as physical tape records.

The input alphabet for compression is ASCII 0x20 through 0x5E, excluding
ampersand. Underscore is the packed escape byte. Runs of 3 through 62 spaces
use two bytes. A card ends with `5F 5E` and the binary end-of-deck token is
`5F 5F`. The reader also accepts a compact single deck without control cards.
In compact data, seven spaces followed by `END/` is a reserved control at the
start of a card. The writer reports that card if it occurs in the source.
[CDC MSOS 5 Reference, section 14, pages 14-20 and 14-31](https://bitsavers.trailing-edge.com/pdf/cdc/1700/msos/MSOS_5/96769400E_MSOS_Version_5_Reference_Jan1981.pdf#page=179)

Text inputs may use CRLF or LF and the final line may be unterminated. An
80-column line supplies exactly one card. Blank cards survive, and extraction
trims trailing spaces and writes CRLF on Windows. The reader recognizes the
observed 384-byte NUL-padded and 80-byte space-padded native identifier
records. In those layouts only, it removes the leading stored `0` or `1`
before writing the source columns. It accepts the native binary deck
terminator and raw end label, including the SL136 logical EOF word. Numeric
first columns in ordinary compact cards are retained.

Exit codes are 0 for success, 1 for command usage, 2 for file opening or
identity errors, 3 for transfer or output publication errors, and 4 for card
format errors. Each archive or extracted deck is written to a temporary
sibling and published on success. An error preserves the previous contents
of the current destination. Earlier completed decks remain available.

## Qualification

The original Windows reference build lost the first card of both archived
sources. It also generated an extra blank card for an 80-character line and
used the block remainder as the padding length. The following comparisons use
independently checked source cards and physical tape records.

- **MSOS 5 SL136** yielded 2,923 SYSDAT cards, starting with `OPT  LPC`. All
  subsequent cards match Open SIMH's customization 2 source after accounting
  for its two documented system-name edits. [Archived distribution](https://ftpmirror.your.org/pub/misc/bitsavers/bits/CDC/1700_Cyber18/20100524/MSOS5_SL136.tap) · [Open SIMH SYSDAT source](https://github.com/open-simh/simh/blob/87eb7d5e96f9ce0ee6ac183e20160e5c486b0712/CDC1700/customization/custom2/sysdat.asm)
- **LPPREP** yielded 1,002 Fortran cards, starting with `PROGRAM LPPREP`. The
  full output matched an independent decode. A separate, partial numbered
  listing on the same tape supplied 805 matching source cards in order.
  [Archived LPPREP tape](https://ftpmirror.your.org/pub/misc/bitsavers/bits/CDC/1700_Cyber18/20100518/LPPREP_COSY_SOURCE_11-27-78.tap)
- Both listings were repacked, checked byte-for-byte against an independent
  compact encoder, then restored. A separate check framed new output with
  `rawtap`, read it back, and compared all 192 words of its first block in
  CDC 1700 memory using the SIMH 1732-A tape controller. This establishes
  simulator tape transport. Execution by the MSOS COSY application and the
  CDC 3000 COSY format are outside this qualification.

## Rebuild

From this directory use the `winlibs-x64` configure, build and CTest presets
under PowerShell 7. Run `cmake --install ../../bld/winlibs-x64/cosy` to place
the release in the local installation. Building also copies `cosy.exe` beside
its source. Historical inputs and their hashes are under the CSPrintf
`artifacts/SimtoolsArchiveReview/references/cosy` directory. The transport
check uses the qualified `extracters/rawtap/rawtap.exe` and the CDC 1700
executable in the existing network-disabled WinLibs SIMH build. Rebuild that
target with `cmake --build D:/GitHub/simh/build/winlibs-x64-pdp11 --target cdc1700 --parallel 1`.
The three-copy record is `bld/winlibs-x64/cosy/qualification.json`.
[Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md)
