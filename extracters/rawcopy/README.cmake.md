# RawCopy standalone Windows build

RawCopy copies binary bytes from an input file or readable raw disk/CD device
to a regular output image file. It adds no SIMH container header and does not
interpret or repair a filesystem. DOSBox is not needed.

Use PowerShell 7 and the explicit installed CMake:

```powershell
Set-Location D:\GitHub\simtools\extracters\rawcopy
& 'C:\Program Files\CMake\bin\cmake.exe' --preset winlibs-x64
& 'C:\Program Files\CMake\bin\cmake.exe' --build --preset winlibs-x64
& 'C:\Program Files\CMake\bin\ctest.exe' --preset winlibs-x64
& 'C:\Program Files\CMake\bin\cmake.exe' --install ..\..\bld\winlibs-x64\rawcopy
```

The preset selects WinLibs GCC/Ninja from `C:\gcc-winlibs-x86_64\bin` and one
build/test job. The build automatically copies `RawCopy.exe` beside its source.
The build copy stays in `bld/winlibs-x64/rawcopy/bin`; installation goes to
`bld/install/winlibs-x64/bin`. No separate runtime data are needed.

```powershell
.\RawCopy.exe 'G:\input.img' 'G:\output.img'
.\RawCopy.exe --help
```

The original two positional arguments remain. `--help`/`-h` return zero;
incorrect argument counts return 2. Operational failures return nonzero.
Windows raw input names include `\\.\CdRom0` and `\\.\PhysicalDrive0`;
the caller must select the intended readable device and satisfy its access
permissions. Output must be a regular file. A different existing output file
is overwritten; the same file through a hard link or path alias is refused
before truncation. Device restoration is not an output mode.

Regular files use an initial length snapshot; Windows disk devices use
`IOCTL_DISK_GET_LENGTH_INFO` when file information is unavailable. Reads stop
at that length, and premature EOF/read/write/flush/close failures are reported.
Use a stable source: there is no volume snapshot or consistency freeze. Failure
may leave a partial output file; RawCopy reports it and does not claim success
or silently delete it. Byte counts are 64-bit. No bad-sector salvage, retries,
metadata copying, power-loss atomicity, or internal hash verification is added.

Tests create all image fixtures on G:, use unique owned directories, run one
child at a time with a Windows-only PATH, close/detach consumers, and delete
every fixture even after failure. Receipts are retained in the build directory.
The raw-device case mounts only its generated ISO read-only, with no drive
letter, and obtains its device path from that exact image. The fault executable
is test-only and includes the production source with stdio wrappers; installed
RawCopy has no fault-injection switch. The large-file case copies and hashes
4 GiB plus 17 bytes. See [qualification](windows-gcc-validation.md) for results
and the limits of the Windows evidence. The original POSIX Makefile remains.
