# lbn2pbn on Windows

`lbn2pbn -T tracks -S sectors -B bytes -i interleave [-k skew] [-0] [-r] input output`
reorders sectors in a single-sided flat floppy image. The default direction
is logical to physical. `-r` performs the inverse. `-k` is the number of
sector positions added per logical track and defaults to zero. By default
logical track zero maps to physical track one and the last track wraps to
physical track zero. `-0` keeps the track numbers in place.

| Listed profile | Tracks | Sectors per track | Bytes per sector | Interleave | Skew |
| --- | ---: | ---: | ---: | ---: | ---: |
| RX01 or RX02 single density | 77 | 26 | 128 | 2 | 6 |
| RX02 double density | 77 | 26 | 256 | 2 | 6 |
| RX50 | 80 | 10 | 512 | 2 | 2 |

For example, `.\lbn2pbn.exe -T 77 -S 26 -B 128 -i 2 -k 6 logical.dsk physical.dsk`
uses the first profile. The output is always the full geometry size. Short
inputs are padded with zeros, including the missing suffix of a partial
sector. Oversized inputs fail before the destination is opened. Valid input
overwrites a distinct regular output file. Supported sector sizes are 128,
256 and 512 bytes. Interleave must be positive and below the sector count.

From this directory in PowerShell 7, build and check the host executable with:

```powershell
$cm = 'C:\Program Files\CMake\bin\cmake.exe'
& $cm --preset winlibs-x64
& $cm --build --preset winlibs-x64
& 'C:\Program Files\CMake\bin\ctest.exe' --preset winlibs-x64
& $cm --install '..\..\bld\winlibs-x64\lbn2pbn'
```

The WinLibs GCC 16.2.0 preset places a copy beside this source and installs
another under `bld/install/winlibs-x64/bin`. The seven Windows test groups
check both directions against explicit physical sector orders, all listed
profiles, custom interleaves, skew and wrap, short inputs, command and file
errors, and rejection of a 4 GiB + 1 byte input. That last check exercises
64-bit input measurement. Full conversions were checked at floppy sizes.
Receipts and executable hashes are in `bld/winlibs-x64/lbn2pbn/qualification.json`.
