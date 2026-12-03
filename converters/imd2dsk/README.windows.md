# imd2dsk on Windows

`imd2dsk [-i] [-i] [-c byte] [-v ...] [--] input.imd output.dsk` writes a flat
image in cylinder, head, sector order. The named destination is overwritten.
Use `-i` once to ignore cylinder/head maps, twice to use recorded sector order
as well. Repeat `-v` as separate arguments for geometry, header, track and
sector detail. `-c` takes a byte from 0 through 255 (C integer notation).
Missing sectors and unavailable sector data use that byte, default zero.
Deleted and error-marked sectors produce warnings and retain their supplied
data. The last record for a duplicate address wins. A flat file retains only
sector contents. Consult the warnings for the original recording status.

The input needs the dated ImageDisk header and a consistent sector size.
Modes 0–5, all nine sector record types, address maps, and uniform little-endian
size tables were exercised. Mixed sector sizes are rejected. A zero sector ID
selects zero-based numbering when all IDs fit that geometry. The output includes
missing final sectors, even with a zero filler. Invalid maps or truncated input
are rejected before the destination is opened. Use separate regular files.
[ImageDisk format, section 6](https://oldcomputers.dyndns.org/public/pub/manuals/imd.pdf).

From this directory in PowerShell 7, use the following commands in order.

```powershell
$cm = 'C:\Program Files\CMake\bin\cmake.exe'
& $cm --preset winlibs-x64
& $cm --build --preset winlibs-x64
& 'C:\Program Files\CMake\bin\ctest.exe' --preset winlibs-x64
& $cm --install '..\..\bld\winlibs-x64\imd2dsk'
```

The preset selects WinLibs GCC 16.2.0 and one Ninja job. Building places
`imd2dsk.exe` beside the source. Run `.\imd2dsk.exe -v input.imd output.dsk`.
The Windows qualification exercises eight test groups per copy, including
the SAGE CP/M-68K v1.2 disk from the local Open SIMH checkout. An independent
sort of its 1,280 tagged 512-byte sectors gives the expected 655,360-byte
payload, SHA-256 `5738c7722a0dfa95e6438c3df89d20534459d10b1e4983f94d4ac454246bf89e`.
The other groups cover maps, missing sectors, byte options, file identity,
invalid input, and boundary sizes. Tests use the installed host Python and
dispose of each case on G:. The executable only needs Windows runtime DLLs.
Per-copy results and tool hashes are in `bld/winlibs-x64/imd2dsk/qualification.json`.
