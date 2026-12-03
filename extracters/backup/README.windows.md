# backup on Windows x64

List TOPS-10 BACKUP members with `backup -tvf tape.tap`. Extract with `backup -xif tape.tap '#1'`, `backup -xbf tape.tap 'name'`, or a quoted `'*'` for all members. Numbering starts at 1. The default host name includes the device and directory, with a dot in place of the device colon. `-i` uses the member name alone. With directory-tree extraction (`-d`), the device and PPN form the first directory, followed by one directory per SFD. For example, the DECUS tape restores `dcus.43_50337/01/223.inf`. Existing directory junctions are refused. A numeric-only selection finishes at the last requested member. Use `-f -` for binary stdin or set `TAPE` when omitting `-f`.

The reader recognizes raw 2,720-byte records and framed images. `-c` requires framing. `-m` skips a four-byte density prefix. Two successive marks, a framed end-of-medium marker, or physical EOF ends the input. ASCII mode extracts five seven-bit characters per word and retains the historical final-word NUL trimming. `-8` extracts four high-order octets per word and uses a recorded eight-bit length when available. `-b` writes each complete 36-bit word in an eight-byte little-endian container. Extraction publishes each selected file only after its end-of-file record. Stored path separators and host device names are refused.

The regression uses the DECUS 10-LIB-5 tape and the archive's separately published 223.INF and SIMIMP.MAN. Keep those three original downloads under `artifacts/SimtoolsArchiveReview/references/backup` in the sibling CS_Printf_Library checkout. Controlled records cover the other representations and binary modes. BACKUP checksum verification, multi-volume recovery and physical tape drives are outside this Windows build's qualification. [DECUS archive directory](https://pdp-10.trailing-edge.com/decuslib10-05/index.html)

## Rebuild and verify

From this utility directory in PowerShell 7, use the standalone WinLibs GCC and Ninja selected by the preset.

```powershell
$cmake = 'C:/Program Files/CMake/bin'
& "$cmake/cmake.exe" --preset winlibs-x64
& "$cmake/cmake.exe" --build --preset winlibs-x64 --verbose
& "$cmake/ctest.exe" --preset winlibs-x64 --output-on-failure
& "$cmake/cmake.exe" --install ../../bld/winlibs-x64/backup
```

The build places `backup.exe` beside the source. The installed copy is in `bld/install/winlibs-x64/bin`. The shared checker runs each case on G: with a Windows-only PATH and removes its files on exit. Use the deployed-copy and receipt commands in [the Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md). The local record is `bld/winlibs-x64/backup/qualification.json`. Direct Windows imports are KERNEL32.dll and msvcrt.dll.
