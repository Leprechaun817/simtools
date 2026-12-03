# sdsdump on Windows x64

Run `sdsdump file.ptp [more.ptp ...]` to print each 24-bit SDS word, its one-based count and the zero-based physical offset of its fourth frame. The high two punch bits are discarded. An all-zero frame separates records. A punched frame with six zero data bits remains part of a word. Known opcodes show the original mnemonic, indirection, address and tag. Unassigned opcodes and nonzero opcode-zero words retain their numeric display.

Each record must contain whole four-frame words. The reader reports an incomplete word at a gap or EOF and returns failure. Qualification checks all word values and offsets on the archived Bootstrap 000001, Selective Memory Clear 000003 and Binary Paper Tape Lister 000015B. Open SIMH's SDS loader independently loads the 000001 bootstrap for memory examination. The pinned source tapes are in `artifacts/SimtoolsArchiveReview/references/sdsdump`. [SDS diagnostic paper tapes and catalog labels](https://ftpmirror.your.org/pub/misc/bitsavers/bits/SDS/9xx/diag/paperTape/)

## Rebuild and verify

From this utility directory in PowerShell 7, use the standalone WinLibs GCC and Ninja selected by the preset.

```powershell
$cmake = 'C:/Program Files/CMake/bin'
& "$cmake/cmake.exe" --preset winlibs-x64
& "$cmake/cmake.exe" --build --preset winlibs-x64 --verbose
& "$cmake/ctest.exe" --preset winlibs-x64 --output-on-failure
& "$cmake/cmake.exe" --install ../../bld/winlibs-x64/sdsdump
```

The build places `sdsdump.exe` beside the source. The installed copy is in `bld/install/winlibs-x64/bin`. The shared checker runs each case on G: with a Windows-only PATH and removes its files on exit. Use the deployed-copy and receipt commands in [the Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md). The local record is `bld/winlibs-x64/sdsdump/qualification.json`. Direct Windows imports are KERNEL32.dll and msvcrt.dll.
