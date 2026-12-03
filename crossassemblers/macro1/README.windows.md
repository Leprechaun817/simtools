# macro1 on Windows

`macro1 [options] source [source ...]` cross-assembles PDP-1 programs.
The first nonempty line is the listing title. The first input supplies the
output stem. By default `.rim` contains the loader and checksummed blocks
(SIMH `load -b file.rim`). With `-r` it contains pure read-in-mode tape
(SIMH `load file.rim`). `-d` lists symbols, `-x` adds a concordance,
`-m` lists macro expansions, `-p` writes permanent definitions to `.prm`,
`-s` writes a symbol punch, and `-S file.sym` imports one. Place options
before the first source. Diagnostics appear on stderr and in the listing.

The checks exercise both tape loaders and PDP-1 arithmetic, symbol punch
export/import, and the source/tape pairs for Spacewar 3.1 and Munching
Squares distributed in Open SIMH's `PDP1/spacewar1` directory. The machine
runs headless. Display and player controls are outside the checks.

From this utility directory, use PowerShell 7 and the serial WinLibs preset.

```powershell
$cm = 'C:\Program Files\CMake\bin\cmake.exe'
& $cm --preset winlibs-x64
& $cm --build --preset winlibs-x64
& 'C:\Program Files\CMake\bin\ctest.exe' --preset winlibs-x64
& $cm --install '../../bld/winlibs-x64/macro1'
```

The build copies the executable beside its source. The installed command is in
`bld/install/winlibs-x64/bin`. The full three-copy verification procedure is in
[the Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md).
The local qualification record is `bld/winlibs-x64/macro1/qualification.json`.
