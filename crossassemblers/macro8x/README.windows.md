# macro8x on Windows

`macro8x [-dmprx] source [source ...]` assembles PDP-8 source. Default output
is checksummed BIN. `-r` selects RIM. `-d` lists symbols, `-m` lists macro
expansions, `-p` writes permanent symbols, and `-x` adds a concordance.
The first input names the object and listing. `BINPUNCH` and `RIMPUNCH`
switch encoding inside the same file. BIN supports fields 0–7. A FIELD in
RIM mode produces a diagnostic. Failed assembly preserves a prior object.

The checks load and execute both tape formats, check a mixed BIN/RIM stream
byte-for-byte, and assemble a two-file macro into memory field 2. All 8,661
address/word pairs in the first BIN sections of seven MAINDEC-8/E diagnostics
match their archival tapes. The companion PAL files in Open SIMH are automatic
D8TAPE disassemblies. Three (D0DB, D0EB, D0GC) reproduce directly. Four need
the following changes in the temporary test inputs. The diagnostic files in
the SIMH checkout retain their original bytes.

| Diagnostic | Adjustment in the test source |
| --- | --- |
| D0AB | Define CAM as 7621. Restore the missing 7400 at 0511 and the bits omitted from 13 other printed mnemonics using their annotated octal words. |
| D0BB | Use the annotated words at 0126 and 4350. |
| D0CC | Define CDF0 as 6201. Initialize the subroutine return word at 0002 to the tape value 0002. |
| D0FC | Use the annotated word at 0034. |

The rebuilt D0DB Random AND diagnostic also runs to the documented halt PC
00355 with switch register 02400. The comparison covers the loaded addresses
and words. Paper-tape leaders and trailing archival material vary. Source
and reference tape digests are pinned in `maindec.json`. The upstream source
documents differences from DEC in floating-point rounding, conditionals, and
listing layout. Those features have no claim of exact PAL-8 equivalence here.

From this utility directory, use PowerShell 7 and the serial WinLibs preset.

```powershell
$cm = 'C:\Program Files\CMake\bin\cmake.exe'
& $cm --preset winlibs-x64
& $cm --build --preset winlibs-x64
& 'C:\Program Files\CMake\bin\ctest.exe' --preset winlibs-x64
& $cm --install '../../bld/winlibs-x64/macro8x'
```

The build copies the executable beside its source. The installed command is in
`bld/install/winlibs-x64/bin`. The full three-copy verification procedure is in
[the Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md).
The local qualification record is `bld/winlibs-x64/macro8x/qualification.json`.
