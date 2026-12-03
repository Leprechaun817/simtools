# mksimtape on Windows

Creates a standard SIMH tape on binary standard output. Supply host files in tape order. Each file can have its own decimal block size from 1 to 16,777,215 bytes. The default is 10,240. A short final record is zero-filled to the chosen size. Odd records have an additional alignment byte outside the recorded length. Each file ends in a tape mark and the tape ends with one additional mark. An empty file contributes only its mark. A failure returns a nonzero status and redirected output may already contain earlier records.

```powershell
.\mksimtape.exe 'G:\inputs\boot.bin:512' 'G:\inputs\system.tar' > 'G:\backup.tap'
```

Use direct native redirection in PowerShell 7.4 or later. Keep the output path distinct from every input. Progress and diagnostics go to standard error. The argument `x:2` selects the file named `x` with two-byte blocks. To select a numeric drive-relative filename, write `G:.\123`.

Configure, build and test in this directory with the `winlibs-x64` CMake, build and CTest presets. Run `cmake --install ..\..\bld\winlibs-x64\mksimtape` to install. The build also places the executable beside the source. See the [Windows workflow](../../WINDOWS-BUILD-WORKFLOW.md) for the selected tool paths and the two deployed-copy checks.

The tests compare complete tape bytes and exercise the Open SIMH PDP-11 TM reader with a generated multifile tape. The per-copy receipts and toolchain identities are under `bld/winlibs-x64/mksimtape`. A guest boot and physical tape drives are outside this test. [SIMH magtape specification](https://simh.trailing-edge.com/docs/simh_magtape.pdf)
