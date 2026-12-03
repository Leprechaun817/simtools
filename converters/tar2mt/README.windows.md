# tar2mt on Windows

Writes one standard SIMH tape per input. The default record size is 8,192 bytes. `-b` and `--blocksize` accept a decimal size from 1 through 16,777,215. A short final record keeps its actual length. Odd records have a zero alignment byte outside the count. Each tape ends with two tape marks. An empty input yields just those two marks. The input is treated as a byte stream, so tar variants pass through without archive-level changes.

```powershell
.\tar2mt.exe -b 10240 'G:\archives\vfont.tar'
```

This writes `G:\archives\vfont.tar.tap`. Each input name gains the suffix `.tap`. The converter checks that all named inputs exist before starting and refuses an output that aliases any input. A successful conversion replaces an existing destination. On a failed conversion the destination keeps its previous contents. Earlier successfully converted files in a batch remain available.

The Windows tests use the retained 4.3BSD `vfont.tar.gz`, compare every tape record, and read the archived font back. An independent Open SIMH PDP-11 TM scan checks odd-length records. [SIMH magtape specification](https://simh.trailing-edge.com/docs/simh_magtape.pdf)

From this folder, use the `winlibs-x64` CMake configure, build and CTest presets, then `cmake --install ../../bld/winlibs-x64/tar2mt`. The build copies the executable beside its source. The [Windows workflow](../../WINDOWS-BUILD-WORKFLOW.md) gives the selected tools and the installed-copy checks. The three-copy qualification is recorded in `bld/winlibs-x64/tar2mt/qualification.json`.
