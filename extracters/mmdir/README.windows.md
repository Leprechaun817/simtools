# mmdir on Windows x64

Run `mmdir tape.tap [more.tap ...]` to list Interdata multi-media diagnostics. Numbering begins after the initial tape file. Each 52-byte directory header supplies the diagnostic identifier, revision and function, description, 24-bit start and end addresses, and qualifier. A recorded media error appears beside its record and yields a failure exit status after listing. Two consecutive marks end a logical tape.

The default input is standard SIMH framing with even-byte padding. Use `mmdir -e11 tape.tap` for unpadded records. The Bitsavers October 1984 06-270M77R09 image lists 96 entries. The archived 06-250M37R07 image needs unpadded framing and lists 133 entries. Its archive label records read errors in the original capture. Directory decoding qualifies the headers, not the contents of every diagnostic program. The test pins both compressed images and their accompanying text in `artifacts/SimtoolsArchiveReview/references/mmdir`. [Interdata diagnostic tapes](https://ftpmirror.your.org/pub/misc/bitsavers/bits/Interdata/diag/magtape/)

## Rebuild and verify

From this utility directory in PowerShell 7, use the standalone WinLibs GCC and Ninja selected by the preset.

```powershell
$cmake = 'C:/Program Files/CMake/bin'
& "$cmake/cmake.exe" --preset winlibs-x64
& "$cmake/cmake.exe" --build --preset winlibs-x64 --verbose
& "$cmake/ctest.exe" --preset winlibs-x64 --output-on-failure
& "$cmake/cmake.exe" --install ../../bld/winlibs-x64/mmdir
```

The build places `mmdir.exe` beside the source. The installed copy is in `bld/install/winlibs-x64/bin`. The shared checker runs each case on G: with a Windows-only PATH and removes its files on exit. Use the deployed-copy and receipt commands in [the Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md). The local record is `bld/winlibs-x64/mmdir/qualification.json`. Direct Windows imports are KERNEL32.dll and msvcrt.dll.
