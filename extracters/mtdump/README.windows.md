# mtdump on Windows x64

Use `mtdump [-s|-e|-c|-p|--p7b-legacy] file [more files ...]`. It prints record lengths and physical byte offsets, file and record numbers, tape marks, and erase gaps. `-s` is standard padded SIMH (default), `-e` is unpadded E11, and `-c` is even-padded TPC. Record error flags appear in the listing and set a failure status. Short data, trailers, or padding stop the affected file with its byte offset.

`-p` uses the Open SIMH Pierce seven-track convention. It compares all seven data/parity bits for a tape mark (octal 017 after removing the start bit) and closes the last record at physical EOF. The older bundled manual describes octal 317 for a single marked character and a dummy final delimiter. Use `--p7b-legacy` for that convention. These rules disagree on valid one-byte data records, so the choice is explicit.

Qualification includes Paul Pierce's IBM 1401 SORT 7 capture in P7B, a native SIMH tape scan, record boundary and parity cases, and a sparse TPC tape with a mark at exactly 4 GiB. The P7B archive is retained under `artifacts/SimtoolsArchiveReview/references/gt7cvt`. [SORT 7 tape catalog](https://www.piercefuller.com/library/connecticut-249.html)

## Rebuild and verify

From this utility directory in PowerShell 7, use the standalone WinLibs GCC and Ninja selected by the preset.

```powershell
$cmake = 'C:/Program Files/CMake/bin'
& "$cmake/cmake.exe" --preset winlibs-x64
& "$cmake/cmake.exe" --build --preset winlibs-x64 --verbose
& "$cmake/ctest.exe" --preset winlibs-x64 --output-on-failure
& "$cmake/cmake.exe" --install ../../bld/winlibs-x64/mtdump
```

The build places `mtdump.exe` beside the source. The installed copy is in `bld/install/winlibs-x64/bin`. The shared checker runs each case on G: with a Windows-only PATH and removes its files on exit. Use the deployed-copy and receipt commands in [the Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md). The local record is `bld/winlibs-x64/mtdump/qualification.json`. Direct Windows imports are KERNEL32.dll and msvcrt.dll.
