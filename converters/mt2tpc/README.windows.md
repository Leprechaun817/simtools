# mt2tpc on Windows

Converts a standard SIMH tape to a word-aligned TPC image. The last filename extension becomes `.tpc`. Each data record keeps its byte count, payload and odd-length alignment byte. Tape marks become two zero bytes. A terminal explicit SIMH end-of-medium marker becomes `FF FF` and ends conversion. At physical EOF the converter adds no markers. Full and forward half erase gaps have no TPC equivalent and are omitted with a diagnostic.

```powershell
.\mt2tpc.exe 'G:\media\dos11.tap'
```

TPC can represent good data records of 1 through 65,535 bytes. A 65,535-byte record includes its payload and its alignment byte. The two bytes `FF FF` alone at the end of a TPC stream represent end of medium. The converter checks both SIMH length words and the complete payload before publishing the destination. Oversize, error-flagged, private or unknown records fail with a diagnostic. A failed file preserves the previous destination. Each named input is protected against output aliases.

The Windows cases compare the whole retained DOS-11 9-20C distribution tape against an independently encoded TPC and run Open SIMH's TM reader in explicit TPC mode on a multifile example. [SIMH magtape specification](https://simh.trailing-edge.com/docs/simh_magtape.pdf)

From this folder, use the `winlibs-x64` CMake configure, build and CTest presets, then `cmake --install ../../bld/winlibs-x64/mt2tpc`. The build copies the executable beside its source. The [Windows workflow](../../WINDOWS-BUILD-WORKFLOW.md) gives the selected tools and the installed-copy checks. The three-copy qualification is recorded in `bld/winlibs-x64/mt2tpc/qualification.json`.
