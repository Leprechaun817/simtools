# Standard Windows utility build and validation workflow

The user established this workflow on 2026-11-12 for every utility in simtools.
Finish one utility's configuration, build, functional verification, installation,
placement, and documentation before moving to the next. The initial example is
[config11](config11/README.cmake.md), with its
[validation record](config11/windows-gcc-validation.md).

`fsio` completed the same workflow on 2026-11-12: WinLibs GCC build with no
warnings, 26 passing serial cases, installation, automatic utility-directory
placement, and six additional functional checks of each deployed copy. See its
[build guide](converters/fsio/README.cmake.md) and
[qualification record](converters/fsio/windows-gcc-validation.md). The usable
host executable is `converters\fsio\fsio.exe`; this does not require DOSBox.

`ods2` completed the workflow on 2026-11-12 with a warning-free WinLibs GCC
build, 14 passing serial cases, and six additional functional checks of each
deployed copy. Its included VHD backend, `makehelp`, `genmsg`, and generated
help/message data are built and placed with it. See the
[build guide](extracters/ods2/README.cmake.md) and
[validation record](extracters/ods2/windows-gcc-validation.md). The usable
host executable is `extracters\ods2\ods2.exe`; keep `ods2.hlb` beside it.

`flx` (the utility in `extracters/rstsflx`, not a separate second program)
completed its scoped native Windows build and deployment checks on 2026-11-12:
warning-free WinLibs build, 12 passing serial cases, and six additional cases
for each deployed copy. Its usable executable is `extracters\rstsflx\flx.exe`.
See the [build guide](extracters/rstsflx/README.cmake.md) and
[validation record](extracters/rstsflx/windows-gcc-validation.md).
The subsequent [repair qualification](extracters/rstsflx/clean-rebuild-validation.md)
implements RDS0 `clean/rebuild` and checks shared repair behavior on RDS1.1 and
RDS1.2, including injected corruption. The initial refusal results remain as
historical evidence. Native GNU Readline completion/history and RSTS guest
acceptance remain outside the qualified scope; neither the initial nor repair
tests claim recovery from every possible corruption.

`PUTR` has a DOSBox Staging / JWasm build workflow under `extracters/putr`.
See its [build and use guide](extracters/putr/README.cmake.md) and
[qualification record](extracters/putr/windows-dos-validation.md). The build
checks historical instruction-size assumptions and places `putr.com` beside
its source. The bounded 12-case suite passes for the rebuilt and supplied COMs.
The 2026-11-17 [named DOS/XXDP implementation](extracters/putr/dos-profiles.md)
resolves the bounded interchange issue with explicit matching profiles and safe
raw/legacy diagnostics. Its qualification adds 790 native-capture observations
per tool, native guest readback, geometry/safety tests and cross-tool copies.
The initial crash receipts remain preserved. This does not qualify every PUTR
format or hardware backend; see each utility's current validation record.

`RawCopy` completed its Windows x64 workflow on 2026-11-17: warning-free
WinLibs GCC build, 25 qualified test groups (24 together plus one large-file
case), and six additional groups for each deployed copy. Qualification includes
a 4 GiB + 17-byte copy and raw reads from owned Windows-mounted ISO images,
plus same-file protection and error reporting. Its usable executable is
`extracters\rawcopy\RawCopy.exe`. See the
[build guide](extracters/rawcopy/README.cmake.md) and
[validation record](extracters/rawcopy/windows-gcc-validation.md). Physical
hardware and Linux remain outside this qualification; output is a regular image
file, not a raw device-restoration target.

`vhd-util` completed its bounded Windows x64 workflow on 2026-11-17: a
warning-free WinLibs GCC/static-libvhd build, 26 final passing groups, and six
additional groups for each deployed copy (38 groups / 435 child invocations).
Checks cover fixed/dynamic/differencing containers, QEMU interchange, Windows
metadata acceptance without mounting, offsets beyond 4 GiB, resizing and
interrupted-operation recovery. Its executable is
`extracters\vhd-util\vhd-util.exe`. See the
[build guide](extracters/vhd-util/README.cmake.md) and
[qualification record](extracters/vhd-util/windows-gcc-validation.md).
Dynamic shrink remains unimplemented and safely refuses; Linux/LVM scan,
VHDX, physical/raw devices and guest filesystem acceptance are outside scope.

`zap.py` completed its Windows host checks on 2026-11-18 using the installed
CPython 3.15.1. The staged, installed and utility-folder scripts each passed
all 12 cases. Open SIMH read the published PDP-11 RD54 footer before removal,
and the full payloads matched after stripping both that image and a separate
image larger than 4 GiB. Run `extracters\zap.py` with the host interpreter.
See the [use guide](extracters/zap/README.md) and
[qualification record](extracters/zap/windows-python-validation.md).

Three native disc converters completed their Windows x64 qualification on
2026-11-18. Each build placed its executable beside the source. All three
copies of each executable passed the same tests using a Windows-only PATH.

| Converter | Verified data | Cases / invocations per copy |
| --- | --- | ---: |
| [imd2dsk](converters/imd2dsk/README.windows.md) | SAGE CP/M-68K v1.2, ImageDisk maps, record types and missing sectors | 8 / 46 |
| [lbn2pbn](converters/lbn2pbn/README.windows.md) | Full RX01, RX02 and RX50 layouts in both directions, track wrap and partial sectors | 7 / 47 |
| [hpconvert](converters/hpconvert/README.windows.md) | Full 7905/7906 track orders, word swapping, signature detection and refused in-place replacement | 8 / 33 |

The local qualification record for each is `bld/winlibs-x64/<name>/qualification.json`.
The adjacent `checks` directory holds the build, installed and utility-folder
receipts. The format-specific cases live in each converter's `checks.py`.
To repeat a qualification, follow the converter's guide, capture the verbose
build output in `build-final.log`, and run both deployed copies with the
same checker used by CTest. For example, from the selected converter directory:

```powershell
$name = (Get-Item .).Name
$build = "..\..\bld\winlibs-x64\$name"
$python = 'C:\Program Files\Python315\python.exe'
& $python -I -B -S ..\support\check_converter.py --exe ".\$name.exe" --tests .\checks.py --receipts "$build\checks\utility"
& $python -I -B -S ..\support\check_converter.py --exe "..\..\bld\install\winlibs-x64\bin\$name.exe" --tests .\checks.py --receipts "$build\checks\installed"
& ..\support\Record-Converter.ps1 -UtilityDirectory (Get-Location).Path
```

## Windows tape utilities

The tape utilities were qualified serially on 2026-11-19 using PowerShell 7.6.3,
WinLibs GCC 16.2.0, CMake/CTest 4.4.5 and Ninja 1.13.2. All three executable
locations passed each utility's full suite with a Windows-only PATH.

| Utility and guide | Verified operations | Groups / utility calls per copy |
| --- | --- | ---: |
| [mksimtape](converters/mksimtape/README.windows.md) | Binary stdout, fixed records, per-file block size, Windows paths and tape marks | 5 / 17 |
| [rawtap](extracters/rawtap/README.windows.md) | Create, append, numbered extraction, gaps, end markers, error-flagged records and input protection | 7 / 36 |
| [cpytap](extracters/cpytap/README.windows.md) | Copy, insert, replace, skip, append, preserve source record boundaries and flags | 5 / 28 |
| [dbtap](extracters/dbtap/README.windows.md) | DOS/BATCH labels, listing, append, binary and ASCII extraction, account numbers and fsio interchange | 8 / 43 |

All four use the earlier WinLibs presets and receipt recorder. For any of the
three utilities in `extracters`, the checker and recorder are under
`../../converters/support` relative to its utility directory. Each
`bld/winlibs-x64/<name>/qualification.json` identifies the tested binary,
sources, tools and the three per-copy receipts. Those receipts include one
read-only Open SIMH PDP-11 TM tape scan per suite. The dbtap receipts also
include two successful fsio transfers and two expected mount refusals per copy.

After all four qualify, run the [four-utility interchange check](converters/support/Check-TapeInterchange.ps1)
under the selected PowerShell. It exercises binary stdout redirection, rebuilds
a labelled tape byte-for-byte, appends a second labelled file, verifies both
directory entries and extracts the payload. Its receipt is
`bld/winlibs-x64/tape-interchange/qualification.json`. All temporary tape
images and extracted files are created on G: and removed after the case.

## Windows tape format converters

On 2026-11-22, each converter passed the listed checks from the build tree,
the installed bin directory and its own source folder. The builds used
WinLibs GCC 16.2.0 and one Ninja job. Each executable imports KERNEL32.dll
and msvcrt.dll. The functional checks ran with a Windows-only PATH.

| Utility and guide | Format and naming | Groups / executable calls per copy |
| --- | --- | ---: |
| [tar2mt](converters/tar2mt/README.windows.md) | Frames a tar stream in variable-length SIMH records and appends `.tap` to the input name | 6 / 24 |
| [tp512cvt](converters/tp512cvt/README.windows.md) | Writes fixed 512-byte SIMH records and fills the final short block with zeros | 4 / 18 |
| [mt2tpc](converters/mt2tpc/README.windows.md) | Converts SIMH to word-aligned TPC, checks both length words and preserves odd-record alignment | 7 / 40 |
| [tpc2mt](converters/tpc2mt/README.windows.md) | Converts padded or packed TPC to SIMH, with explicit layout selection for ambiguous streams | 8 / 58 |
| [mtcvtv23](converters/mtcvt23/README.windows.md) | Converts word-aligned pre-V2.3 records to SIMH with their original alignment bytes | 7 / 31 |

Each utility has a `bld/winlibs-x64/<executable-name>/qualification.json`
record and detailed receipts in its adjacent `checks` directory. Each suite
includes one read-only Open SIMH PDP-11 TM scan. The `mt2tpc` scan explicitly
selects the TPC reader. For `mtcvtv23`, the source folder is `converters/mtcvt23`.
Use `mtcvtv23` as the executable and build-directory name and pass
`-ExecutableName mtcvtv23` to `Record-Converter.ps1` when recording its checks.

The [five-converter interchange check](converters/support/Check-TapeConversions.ps1)
runs the source-folder executables on the retained 4.3BSD font archive,
4.3BSD standalone stream and DOS-11 9-20C distribution. Both TPC readers
must reproduce the expected SIMH image byte-for-byte. The font archive uses
8,191-byte blocks to exercise consecutive odd records. The standalone stream
uses 512-byte records. This check requires the original archives at the paths
listed in the script. Run it from PowerShell 7 after the per-utility checks.
The receipt is `bld/winlibs-x64/tape-conversions/qualification.json`. Each
case removes its temporary media from G: and verifies the directory is gone.

## Windows tape repair and legacy capture utilities

On 2026-11-22 these four converters passed under PowerShell 7.6.3, WinLibs GCC
16.2.0, Ninja 1.13.2 and CMake/CTest 4.4.5. The build, locally installed and
source-directory executable for each utility had the same SHA-256. The
per-copy suites used a Windows-only PATH. The only direct DLL imports were
KERNEL32.dll and msvcrt.dll.

| Utility and guide | Operation checked | Test groups / native calls per copy |
| --- | --- | ---: |
| [mtcvtodd](converters/mtcvtodd/README.windows.md) | Packed E11 to padded SIMH, checked by both Open SIMH readers | 6 / 44 |
| [mtcvtfix](converters/mtcvtfix/README.windows.md) | Drops unflagged one-byte records, preserving the input's packed or padded layout | 7 / 48 |
| [gt7cvt](converters/gt7cvt/README.windows.md) | Six-bit seven-track characters to SIMH, including the IBM 1401 SORT 7 capture | 7 / 30 |
| [littcvt](converters/littcvt/README.windows.md) | Removes one four-byte prefix and preserves the rest of the file through physical EOF | 6 / 33 |

The receipts at `bld/winlibs-x64/<name>/qualification.json` identify the
three binaries, their full per-copy checks, tools and source files. The DOS-11
9-20C archive provides a clean reference for E11's even-record case, for
injected one-byte repairs and for a constructed Litt prefix. An independently
authenticated original Litt capture remains outside the evidence. The seven-track
suite also uses a compressed copy of Paul Pierce's published 1401 capture
under `SimtoolsArchiveReview/references/gt7cvt` in the CSPrintf artifacts.
[IBM 1401 SORT 7 catalog entry](https://piercefuller.com/library/connecticut-249.html)

The [four-utility interchange check](converters/support/check_tape_repairs.py)
runs the qualified source-directory copies on the SORT 7 capture with a
controlled four-byte prefix and a spurious packed one-byte record. Both orders
of alignment and repair recover the original converter output. From the
simtools root, run the following in PowerShell 7 with the verified host Python.

```powershell
& 'C:\Program Files\Python315\python.exe' -I -B -S converters/support/check_tape_repairs.py
```

Its receipt is `bld/winlibs-x64/tape-repairs/qualification.json`. All working
tape images for the individual suites and the interchange case are created on
G: and removed after the case.

## Windows DECtape converters

On 2026-11-22 both utilities passed their full suites from the build,
installed and source-folder copies. The Windows x64 builds used PowerShell
7.6.3, WinLibs GCC 16.2.0, Ninja 1.13.2 and CMake/CTest 4.4.5. The three
copies had matching SHA-256 hashes for each utility. Each executable ran
with a Windows-only PATH and imported KERNEL32.dll and msvcrt.dll.

| Utility and guide | Historical image and guest check | Groups / converter calls per copy |
| --- | --- | ---: |
| [dtos8cvt](converters/dtos8cvt/README.windows.md) | Expands the 128-word OS/8 layout. Its Fortran IV system tape matched the published TU56 image across all 1,474 blocks and booted on the PDP-8 TD8E. OS/8 listed 39 files in 592 blocks, with 89 free. | 6 / 31 |
| [decsys](converters/decsys/README.windows.md) | Converts a signed decimal listing to 32-bit little-endian words following a zero block. The PDP-7 ran the supplied bootstrap on the converted and published tapes. Their complete directories matched, with 11 system and 25 library entries. | 7 / 43 |

For `decsys` the listing was reconstructed from the published kit. The
converter's leading block of 256 zero words and the kit's leading block of
octal 777777 words both occupy the unused block 0. All 98,049 subsequent
words matched. The original ASCII transcription was unavailable in the kit.
[DEC operating manual](https://www.bitsavers.org/pdf/dec/pdp7/DEC-07-SDDA-D_DECSYS7_Nov66.pdf)

The group used the existing network-disabled WinLibs SIMH configuration to
build the PDP-8 and PDP-7 consumer targets serially. Tests ran through their
local consoles. The two converter builds were warning-free. Each simulator
build logged 26 warnings, including an existing possibly uninitialized pointer
diagnostic in `sim_tmxr.c`. Simulator compiler logs sit alongside the utility
logs. Each final suite produced one PDP-8 boot or two PDP-7 boots, including
the PDP-7 reference boot.

The records under `bld/winlibs-x64/<name>/qualification.json` link all three
per-copy receipts and their console transcripts. Test inputs, converted tapes,
guest working copies and scratch tapes are created on G: and removed after
each case. The compressed reference material and source records are under
the CSPrintf `artifacts/SimtoolsArchiveReview/references/dtos8cvt` and
`references/decsys` directories. [PDP-8 archive](https://www.pdp8online.com/images/images/os8.shtml) · [SIMH software kits](https://simh.trailing-edge.com/software.html)

## Windows tape inspection and extraction

On 2026-11-23 these six native Windows x64 utilities passed 38 distinct test
groups at each of the three executable locations, for 114 group executions and
435 utility invocations. Each executable is in its own directory under
`extracters` and in `bld/install/winlibs-x64/bin`. All six release builds were
warning-free with WinLibs GCC 16.2.0. Their direct imports were KERNEL32.dll
and msvcrt.dll. Each test used a Windows-only PATH.

| Guide | Evidence | Groups / calls per copy |
| --- | --- | ---: |
| [backup](extracters/backup/README.windows.md) | Listed all 703 DECUS 10-LIB-5 members. Both flat and tree restores of 223.INF and SIMIMP.MAN matched the archive. Raw, framed, stdin, eight-bit and 36-bit modes have controlled cases. | 9 / 38 |
| [ckabstape](extracters/ckabstape/README.windows.md) | FOCAL-15 yielded 255 checksum-valid blocks, 6,598 data words and transfer word 600553 octal. The PDP-15 loader agreed on the start address and sampled memory. | 5 / 14 |
| [mmdir](extracters/mmdir/README.windows.md) | Listed 96 entries on Interdata 06-270M77R09 and 133 on 06-250M37R07. The latter uses unpadded odd-length records and requires `-e11`. | 5 / 17 |
| [mtdump](extracters/mtdump/README.windows.md) | Covered SIMH, E11, TPC and two P7B conventions. The PDP-11 tape scan confirmed 1,718 records and two marks on the original SORT 7 capture. A sparse TPC file crossed 4 GiB. | 7 / 25 |
| [sdsdump](extracters/sdsdump/README.windows.md) | Matched all 272 words and positions on three archived SDS tapes. The SDS simulator loaded Bootstrap 000001 and verified its entry point and memory. | 5 / 17 |
| [tpdump](extracters/tpdump/README.windows.md) | Compared the complete printed SORT 7 data from both tape files, all three BCD print tables, IBM 1401 word-mark readback, and a 16,777,215-byte record. | 7 / 34 |

The PDP-15, SDS and IBM 1401 simulator targets were built serially from the
existing network-disabled Open SIMH configuration. The PDP-15 simulator build
reported one warning in its existing CPU source. The qualification used only
local simulator consoles. Files used as test media, including failed-case media,
were removed from G: after each case. Original inputs and source records are in
`CS_Printf_Library/artifacts/SimtoolsArchiveReview/references`.

Each utility's `bld/winlibs-x64/<name>/qualification.json` identifies the three
copies, toolchain, final test receipts and compiler logs. The group index is
`bld/winlibs-x64/tape-inspection/qualification.json`. To verify the two deployed
copies after CTest, run these commands from the selected utility directory.

```powershell
$name = (Get-Item .).Name
$build = "../../bld/winlibs-x64/$name"
$support = '../../converters/support'
$python = 'C:/Program Files/Python315/python.exe'
& $python -I -B -S "$support/check_converter.py" --exe "../../bld/install/winlibs-x64/bin/$name.exe" --tests checks.py --receipts "$build/checks/installed"
& $python -I -B -S "$support/check_converter.py" --exe "./$name.exe" --tests checks.py --receipts "$build/checks/utility"
& "$support/Record-Converter.ps1" -UtilityDirectory (Get-Location).Path
```

## Windows text converters

On 2026-11-25 these five utilities passed 40 distinct test groups at each of
the three executable locations. The 120 group executions made 489 utility
calls. The Windows x64 release builds used WinLibs GCC 16.2.0, CMake/CTest
4.4.5, Ninja 1.13.2 and PowerShell 7.6.3. Their build, installed and
utility-folder SHA-256 hashes matched. Each executable ran with a Windows-only
PATH and imported KERNEL32.dll and msvcrt.dll. All five release builds were
warning-free.

| Utility and guide | Comparison with the original program | Groups / calls per copy |
| --- | --- | ---: |
| [asc](converters/asc/README.windows.md) | All three line-ending versions of the 14-line manual. Additional cases cover all 256 byte values, filtered parity padding and trailing CR. | 8 / 34 |
| [indent](converters/indent/README.windows.md) | The complete 8,473-byte result for the 2.11BSD macro cross-reference source, including expansion of its 425 tabs. | 9 / 34 |
| [noff](converters/noff/README.windows.md) | Removed seven form feeds from the CDC 1700 COSY source and reproduced all 14,127 output bytes. | 7 / 22 |
| [strrem](converters/strrem/README.windows.md) | Removed the first literal `e-drive\` on each line of a five-entry path listing. A second occurrence on the line survived. | 7 / 30 |
| [strsub](converters/strsub/README.windows.md) | Replaced `card` on 44 COSY source lines and preserved the three later occurrences. Reproduced the original empty-search behavior. | 9 / 43 |

Each utility writes a sibling `.new` file. All input paths are checked before
processing starts. An output that aliases a named input is refused. A successful
conversion replaces its destination after writing and closing a temporary
sibling. Distinct inputs with the same output stem are processed in command-line
order, so the last successful conversion supplies that output. Incorrect usage
and file errors return a nonzero exit status.

`asc` uses binary streams and applies seven-bit ASCII conversion. The four other
utilities use native Windows text streams, including CRLF translation and DOS
Ctrl-Z end-of-input. The three line-based filters now process complete logical
lines, including tabs and matches across their former fixed-buffer boundaries.
The original `strrem` and `strsub` reference builds each reported one assignment
parentheses warning in their old output-name code.

The executables are under `converters/<name>/<name>.exe` and
`bld/install/winlibs-x64/bin`. Each `bld/winlibs-x64/<name>/qualification.json`
links the three functional receipts, original sources, tool identities, build
log and original-program comparisons. From the utility directory, use its
`winlibs-x64` configure, build and CTest presets. Install and verify the
deployed copies with the checker and recorder in `../support`.

The PowerShell check runs all five utility-folder executables on one
parity-marked listing and verifies each intermediate result. It also checks
empty arguments at the PowerShell command line, including equivalence between
`strrem` and `strsub 'e-drive\' ''`. Its seven byte comparisons and the
five historical qualification records are in
`bld/winlibs-x64/text-utilities/qualification.json`. Test files use disposable
directories on G: and are deleted after each case.
[PowerShell interchange check](converters/support/Check-TextConverters.ps1)

## CDC 1700 COSY card decks

On 2026-12-02, [cosy](converters/cosy/README.windows.md) passed 13 test
groups and 84 invocations from each of its three Windows x64 locations.
The 39 group executions included 252 COSY calls, 12 rawtap calls and three
CDC 1700 tape-controller readbacks. The WinLibs GCC 16.2.0 release build
had no warnings and imported KERNEL32.dll and msvcrt.dll.

The reader restores all 2,923 SYSDAT cards from MSOS 5 SL136 and all 1,002
LPPREP Fortran cards from the 1978 tape. Both decks were also repacked and
restored. The writer emits the simtools compact representation with the
documented 384-byte block padding. Open SIMH's local CDC 1700 1732-A tape
controller read a block written by COSY and framed by rawtap. All 192 words
matched in simulated memory. The CDC 1700 simulator build had one existing
unused-function warning in its disk controller.

The executable is `converters/cosy/cosy.exe`. Use the `winlibs-x64` presets
from its directory and `cmake --install ../../bld/winlibs-x64/cosy`. Rerun
`../support/check_converter.py` with the installed and source-folder
executables, then run `../support/Record-Converter.ps1` as in the earlier
Windows converter checks. The local record is
`bld/winlibs-x64/cosy/qualification.json`. Original distribution media and
source identities are in the CSPrintf `artifacts/SimtoolsArchiveReview/references/cosy`
directory. Working tapes and extracted cards use disposable directories on G:.

The `noff` and `strsub` regressions use a frozen copy of the original COSY C
listing. All three copies of each utility passed their full suites with its
original input and expected output hashes. [Original listing fixture](converters/support/fixtures/cosy-2017.c.txt)

## Windows PROM converters

[sfmtcvt](converters/sfmtcvt/README.windows.md) passed 10 groups and 58 calls
per copy. The Motorola example matched GNU objcopy. All 1,024 converted
SWTBUG bytes and the reset vector matched in the SWTP 6800 MP-A simulator.
Each single-, dual- and quad-PROM group uses the original reverse input-lane
order. The local receipt is `bld/winlibs-x64/sfmtcvt/qualification.json`.

[m8376](converters/m8376/README.windows.md) passed 8 groups and 57 calls
per copy. The packed output matched the original algorithm. Generated S1/S2
chip dumps passed through `sfmtcvt` and `m8376`. Open SIMH read back all
1,024 distinct words in each of two VAX-11/780 memory-controller ROM banks.
DEC's June 1984 revision D drawing uses a different set of socket labels.
The guide lists both mappings. Original board firmware remains unverified.
The local receipt is `bld/winlibs-x64/m8376/qualification.json`.
The combined record is `bld/winlibs-x64/prom-converters/qualification.json`.

## Windows cross-assemblers

All five commands assemble on the Windows host. The checks run the build,
installed, and utility-directory copies separately. Counts in this table are
for one copy of each assembler.

| Assembler | Target and checked output | Test groups | Assembler calls |
| --- | --- | ---: | ---: |
| [hpasm](crossassemblers/hpasm/README.windows.md) | HP 2100 absolute binary paper tape. The simulated paper-tape bootstrap loaded and executed a six-word program. | 5 | 12 |
| [macro1](crossassemblers/macro1/README.windows.md) | PDP-1 block-loader and pure RIM tapes. Spacewar 3.1 and Munching Squares matched both reference tapes byte for byte. | 4 | 14 |
| [macro7](crossassemblers/macro7/README.windows.md) | PDP-7 RIM. All 13 reader-bootstrap words matched Open SIMH, and a separate program booted through the reader. | 4 | 8 |
| [macro8x](crossassemblers/macro8x/README.windows.md) | PDP-8 BIN, RIM and mixed output. The first BIN sections of seven MAINDEC tapes matched across 8,661 address/word pairs. | 5 | 17 |
| [macro11](crossassemblers/macro11/README.windows.md) | PDP-11 RSX-11 and RT-11 objects. All 48 upstream listings and three object dumps matched. Both translators produced runnable absolute load tapes. | 53 | 136 |

Three PDP-8 disassemblies assembled directly. Four needed the temporary
source corrections listed in the macro8x guide. Of the 17 bundled 2.11BSD
modules, `syscalls` assembled cleanly. The other 16 reproduced the upstream
diagnostics. The PDP-11 execution checks used the simulator's absolute loader.

The executables sit beside their source and in `bld/install/winlibs-x64/bin`.
The six native programs, including `dumpobj.exe`, directly import
`KERNEL32.dll` and `msvcrt.dll`. The optional `obj2bin.pl` translator uses
Perl. Qualification used Strawberry Perl 5.42.2 and local Open SIMH
executables for the HP 2100, PDP-1, PDP-7, PDP-8 and PDP-11. The HP 2100
and PDP-1 simulators were built from the existing network- and video-disabled
CMake configuration. GCC emitted 349 warnings while building the HP 2100
simulator. Its build log is in the hpasm qualification directory.

The Spacewar and Munching Squares files, PDP-7 reader-bootstrap source,
MAINDEC references and source manifest are in the CSPrintf
`artifacts/SimtoolsArchiveReview/references/crossassemblers` directory.

Each utility guide gives its configure, build, CTest and install commands.
For a fresh record, retain their output as `configure.log`, `build-final.log`,
`ctest-final.log` and `install.log` in the utility's build directory. After
installation, run the two deployed copies from that utility's source folder
using the selected host Python. These PowerShell 7 commands run serially.

```powershell
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$name = (Get-Item .).Name
$build = "../../bld/winlibs-x64/$name"
$python = 'C:\Program Files\Python315\python.exe'
$runner = '../../converters/support/check_converter.py'
& $python -I -B -S $runner --exe "../../bld/install/winlibs-x64/bin/$name.exe" --tests ./checks.py --receipts "$build/checks/installed"
& $python -I -B -S $runner --exe "./$name.exe" --tests ./checks.py --receipts "$build/checks/utility"
& ../../converters/support/Record-Converter.ps1 -UtilityDirectory (Get-Location).Path
```

Each utility's `qualification.json` in its build directory points to its
three test records. Once all five have passed, run
`& $python -I -B -S ../record_qualification.py` from any of their source
folders. The combined record at `bld/winlibs-x64/crossassemblers/qualification.json`
includes hashes of the deployed files and reference material, direct DLL
imports, call counts, and the result of checking that each G: test directory
was removed. Previous records are kept in the adjacent `qualifications`
directory.

## Additional Windows host utilities

[varrec](crossassemblers/macro11/tools/README.windows.md) builds independently
from the MACRO-11 assembler. Its input is a stream of little-endian
length-prefixed records. The executable is copied to
`crossassemblers/macro11/tools/varrec.exe`. On 2026-12-03 the build,
installed, and utility-directory copies each passed nine groups and 17
filter invocations, including a five-record RSX-11 object. All three copies
had the same SHA-256 and imported only `KERNEL32.dll` and `msvcrt.dll`.
The local receipt is `bld/winlibs-x64/varrec/qualification.json`.

[checker.pl](crossassemblers/macro11/tools/checker/README.windows.md) runs
with Strawberry Perl 5.42.2 and the qualified MACRO-11 `dumpobj.exe`.
On 2026-12-03 its staged, installed, and utility-folder copies each passed
eight test groups with 16 direct script calls and four standalone-copy
calls. The tests checked short and full-width symbol names in RSX-11
objects, RT-11 text listings, definitions across modules, and failed
inputs. The receipt is `bld/winlibs-x64/checker/qualification.json`.

[ODS2 message](extracters/ods2/message-generator/README.windows.md) rebuilt
the English catalog from both the curated sources and the original VMS
definitions and dump. On 2026-12-03 its staged, installed, and utility-folder
copies each passed seven groups and 34 script invocations. ODS2 loaded both
the English catalog and a translation containing a newly defined condition.
The receipt is `bld/winlibs-x64/ods2-message/qualification.json`.

This completes the agreed Windows host utility list. Its scope
excludes the ODS2 `win9x.c` and `winaspi.c` probes, the archived 2.11BSD
`macxrf.c`, and the standalone `tests/float.c` experiment.

## Selected environment

| Component | Selected location | Version observed during config11 work |
| --- | --- | --- |
| PowerShell 7 | `C:\Program Files\PowerShell\7\pwsh.exe` | 7.6.3 |
| GCC | `C:\gcc-winlibs-x86_64\bin\gcc.exe` | 16.2.0 |
| G++, when needed | `C:\gcc-winlibs-x86_64\bin\g++.exe` | Verify when first used |
| CMake and CTest | `C:\Program Files\CMake\bin` | CMake 4.4.5 |
| Ninja | `C:\gcc-winlibs-x86_64\bin\ninja.exe` | 1.13.2 |

These versions describe the observed installation, not permission to recover
older tool binaries. Verify the selected tools when beginning each utility and
record path, version, and SHA-256. Use explicit paths and presets to prevent an
unintended compiler or the separate CMake bundled with WinLibs from being used.

## Per-utility process

1. **Inspect and define the checks.** Read the utility's source, existing build
   files, documentation, arguments, and supported formats. Identify required
   libraries and runtime files. Select meaningful examples, expected results,
   relevant boundary/error cases, and any required test media. Check the actual
   implementation when documentation and command parsing disagree.

2. **Configure.** Add or adapt the utility's CMake project and configure/build/
   test presets. Select only the current utility and its required dependencies.
   Keep intermediate files and logs in a separate directory such as
   `bld/winlibs-x64/<utility>`. Select GCC explicitly, choose the appropriate C or
   C++ standard, and preserve useful warnings. The C99 setting and exact tests
   used by config11 are not universal requirements for other utilities.

3. **Compile and link serially.** Use one build job, including a serial Ninja
   compile/link pool where applicable. Inspect the complete build result and
   investigate failures and warnings. Make necessary scoped build/source fixes;
   do not hide problems with blanket warning suppression or silently replace
   the chosen compiler. Retain build logs and compiler flags.

4. **Place the executable in its utility directory.** After a successful link,
   automatically copy the executable beside that utility's sources. Retain the
   CMake-managed build output for incremental builds, tests, and installation.
   Include required generated runtime data or documented dependencies when
   applicable. The copy is a build output; readiness still depends on passing
   the following checks. Do not mistake a stale copy from an older build for
   the current successful result.

5. **Check actual behavior.** Run appropriate functional checks serially and
   verify results, not merely process startup or a help screen. For example,
   converters need known input/output checks and assemblers need an assembled
   sample with checked output. Use relevant invalid-input and boundary cases.
   Keep input/output transcripts and identify what the checks establish.

6. **Verify the local installation.** Exercise the utility's CMake installation
   into the local staging prefix, initially `bld/install/winlibs-x64`. Include
   documentation and required runtime files. Run a meaningful installed
   executable check and compare its SHA-256 with the tested build output.

7. **Verify the copy in the utility directory.** Compare its SHA-256 with the
   tested build output and run a meaningful functional check from that copy.
   Inspect imported libraries and test with a controlled PATH that does not
   accidentally supply undeclared compiler/runtime dependencies. If dependencies
   are required, make the supported launch environment explicit; config11's
   lack of an additional GCC runtime DLL is not assumed for other programs.

8. **Record and report.** Save source revision and relevant file hashes,
   toolchain/runtime provenance, configuration and build commands, compiler
   flags, logs, test results, installation and utility-directory paths, binary
   hashes, runtime dependencies, and any limitations. Update build/use
   instructions and a per-utility validation record. Preserve earlier receipts
   when later work changes the binary. Summarize changes and results in chat.

Only declare the utility ready for the explicitly tested scope after the
applicable steps pass. A successful build alone is not functional validation.
Report an unresolved failure or environment limitation instead of silently
counting the utility as complete and moving on.

## Files, media, and execution scope

- Use existing Git ignore rules for generated binaries and build directories;
  extend them narrowly if a utility produces additional generated artifacts.
  Do not stage, commit, or push without express user permission.
- All temporary virtual hard disks used for testing, qualification, or
  validation belong on G:. After each case, including failure, release open
  consumers, delete the image, and verify deletion. Existing retained guest OS
  disks remain subject to their previously authorized exception. Logs and
  small non-disk test fixtures may stay under the build directory.
- No subagents or concurrent foreground execution units. An already authorized
  detached BSD build may continue under its own resource limits while these
  foreground operations run serially.
- This workflow does not expand a tool test into filesystem-family completion,
  guest compatibility, or hardware qualification. Report those separately when
  they are actually exercised.

## Utilities with different execution requirements

Apply the same inspection, functional verification, usable placement, provenance,
and reporting discipline to scripts, libraries, and platform-specific programs.
Document any step that is not applicable and why.

- Python and Perl scripts use a verified applicable interpreter; do not invent
  a C compilation step. Follow the host Python policy in [AGENTS.md](AGENTS.md).
  Do not bundle a Python interpreter when placing a utility script.
- DOS programs, including PUTR where its required operations permit, use
  DOSBox Staging from `D:\GitHub\dosbox-staging` by default. User clarification
  on 2026-11-12 makes MartyPC the alternative for cases requiring strict
  machine/hardware compatibility, rather than a requirement for every DOS
  utility. Identify the required behavior for each case and document that
  environment choice.
- DOSBox Staging must match the selected checkout and configuration. Its
  initial VS2026 rebuild was qualified on 2026-11-12; the record is at
  `D:\GitHub\dosbox-staging\docs\windows-vs2026-validation.md`. The usable
  project copy is `D:\GitHub\dosbox-staging\dosbox.exe`, with a local installed
  copy and resources under `build\install-vs2026`. That qualification includes
  921 passing unit tests, one upstream skip, four upstream disabled tests, and
  DOS file-operation checks of both copies. Verify the recorded identity before
  reuse; rebuild after relevant source/configuration changes. Preserve the
  simulator network-isolation constraint during testing.
- For this DOSBox rebuild, the user explicitly selected Visual Studio 2026 on
  2026-11-12. Use its ClangCL toolchain as specified by DOSBox's Windows preset,
  with one compilation job. This exception applies to the emulator only;
  simtools native utilities continue to use the selected WinLibs GCC toolchain.
- DOS utility builds and functional checks are recorded as DOS execution;
  native Windows GCC checks alone do not establish that a DOS program works.
- Support libraries and build generators are checked through their actual
  outputs and dependent programs, with generated runtime files included where
  needed. Identify Unix/VMS-specific helpers and validate them in their
  applicable environment rather than claiming native Windows execution.
