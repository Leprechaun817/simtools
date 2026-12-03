# hpconvert on Windows

Run `.\hpconvert.exe 'G:\work\offline.dsk'` to convert the named HP disc
image **in place**. The program swaps the two bytes in each 16-bit word.
A final unpaired byte is preserved. For these exact image sizes, it also
changes the track order between SIMH and HPDrive.

| Disc | Exact file length | Geometry |
| --- | ---: | --- |
| HP 7905 | 15,151,104 bytes | 411 cylinders, 3 heads, 48 sectors of 256 bytes |
| HP 7906 | 20,201,472 bytes | 411 cylinders, 4 heads, 48 sectors of 256 bytes |

For these drives SIMH groups heads 0 and 1 together across all cylinders,
then the remaining heads. HPDrive groups all heads of each cylinder together.
The first eight bytes identify the SIMH or HPDrive order of an MPE or RTE
signature. An unknown signature at either exact size stops conversion. For
other lengths, including shortened 7905/06 images, the program only swaps
byte pairs. Use a full-size 7905/06 image when track remapping is required.
Redirected stdout includes the track remapping trace.
[HPDrive project](https://www.hp9845.net/9845/projects/hpdrive/) and
[SIMH disc implementation](https://github.com/open-simh/simh/blob/87eb7d5e96f9ce0ee6ac183e20160e5c486b0712/HP3000/hp_disclib.c).

Allow free space for one additional copy in the image directory. The
converter creates an exclusive sibling scratch file. It checks reads, writes,
flushes and closes before asking Windows to replace the original. If Windows
denies the replacement, the original remains in place and the tool removes
its scratch file. Close consumers before retrying. The tests exercise normal
completion and a real sharing refusal. Abrupt process termination and power
loss were outside this qualification.

From this directory in PowerShell 7, build and check the utility with:

```powershell
$cm = 'C:\Program Files\CMake\bin\cmake.exe'
& $cm --preset winlibs-x64
& $cm --build --preset winlibs-x64
& 'C:\Program Files\CMake\bin\ctest.exe' --preset winlibs-x64
& $cm --install '..\..\bld\winlibs-x64\hpconvert'
```

WinLibs GCC 16.2.0 builds the Windows x64 executable and places it beside
the source. Eight test groups cover both conversions for both special sizes
and both signatures, independently assembled track/sector contents, generic
word swapping and chunk boundaries, unknown signatures, read-only inputs,
and refused replacement followed by a successful retry. These are offline
image conversions on Windows. The runs used neither HP-IB hardware nor a
booted HP guest. Per-copy results and tool identities are recorded in
`bld/winlibs-x64/hpconvert/qualification.json`.
