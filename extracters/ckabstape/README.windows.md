# ckabstape on Windows x64

Reads binary standard input and writes a text listing of 18-bit paper tape. From PowerShell 7 use `cmd /d /c ".\ckabstape.exe < program.bin"` for byte-preserving input redirection. Each loader word shows its punch flags, octal value and SIXBIT characters. Following a marked bootstrap, absolute blocks show their origin, count, checksum and the utility's original mnemonic vocabulary. Unknown instruction patterns remain visible in octal.

A negative origin ends the absolute program. Checksum failures are counted and give a failure exit code. The reader distinguishes completed loader-only input from incomplete words or absolute blocks. Qualification compares the DEC FOCAL-15 BIN tape (255 blocks) with an independent Open SIMH PDP-15 load and memory examination. The reference is `focal15.zip` under the project's `artifacts/SimtoolsArchiveReview/references/ckabstape`. [SIMH software collection](https://simh.trailing-edge.com/software.html)

## Rebuild and verify

From this utility directory in PowerShell 7, use the standalone WinLibs GCC and Ninja selected by the preset.

```powershell
$cmake = 'C:/Program Files/CMake/bin'
& "$cmake/cmake.exe" --preset winlibs-x64
& "$cmake/cmake.exe" --build --preset winlibs-x64 --verbose
& "$cmake/ctest.exe" --preset winlibs-x64 --output-on-failure
& "$cmake/cmake.exe" --install ../../bld/winlibs-x64/ckabstape
```

The build places `ckabstape.exe` beside the source. The installed copy is in `bld/install/winlibs-x64/bin`. The shared checker runs each case on G: with a Windows-only PATH and removes its files on exit. Use the deployed-copy and receipt commands in [the Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md). The local record is `bld/winlibs-x64/ckabstape/qualification.json`. Direct Windows imports are KERNEL32.dll and msvcrt.dll.
