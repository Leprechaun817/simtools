# tpdump on Windows x64

Run `tpdump [-w] [-a] [-e] [-h|-o] [-NUMBER] tape.tap`. The IBM 1401 listing uses 100-character rows. The default is the A print arrangement and the first tape file. `-h` selects H/Fortran and `-o` the old SIMH mapping. Use `-2` for the first two tape files. `-a` includes intermediate blank rows. `-e` selects unpadded E11 records. The reader handles the full 24-bit SIMH record length and validates the four-byte trailer.

`-w` displays a separate line of word marks. A single BCD 035 prefix marks the next character. Two consecutive prefixes encode the literal marked word-mark character. A final unpaired prefix contributes no character. The reader masks parity before character lookup, and both blank encodings print as `^`. A flagged record is displayed and reported with a failure status. The reader stops at the requested file count or logical end of tape.

Qualification compares all 1,718 SORT 7 records from the previously qualified `gt7cvt` conversion with a separate character-by-character listing. A controlled word-mark tape is read back through Open SIMH's IBM 1401 boot tape device. The capture is retained in `artifacts/SimtoolsArchiveReview/references/gt7cvt`. [SORT 7 tape catalog](https://www.piercefuller.com/library/connecticut-249.html)

## Rebuild and verify

From this utility directory in PowerShell 7, use the standalone WinLibs GCC and Ninja selected by the preset.

```powershell
$cmake = 'C:/Program Files/CMake/bin'
& "$cmake/cmake.exe" --preset winlibs-x64
& "$cmake/cmake.exe" --build --preset winlibs-x64 --verbose
& "$cmake/ctest.exe" --preset winlibs-x64 --output-on-failure
& "$cmake/cmake.exe" --install ../../bld/winlibs-x64/tpdump
```

The build places `tpdump.exe` beside the source. The installed copy is in `bld/install/winlibs-x64/bin`. The shared checker runs each case on G: with a Windows-only PATH and removes its files on exit. Use the deployed-copy and receipt commands in [the Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md). The local record is `bld/winlibs-x64/tpdump/qualification.json`. Direct Windows imports are KERNEL32.dll and msvcrt.dll.
