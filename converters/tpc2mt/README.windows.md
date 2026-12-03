# tpc2mt on Windows

Converts a TPC tape image to standard SIMH `.tap`. It accepts word-aligned TPC as read by Open SIMH, and the packed layout consumed by the original `tpc2mt` source. The layouts differ when a record contains an odd number of bytes.

```powershell
.\tpc2mt.exe 'G:\media\dos11.tpc'
.\tpc2mt.exe --padded 'G:\media\simh-produced.tpc'
.\tpc2mt.exe --packed 'G:\media\packed.tpc'
```

With no switch the converter checks the complete input and selects the layout that fits. Even-only streams have the same interpretation in both layouts. If both layouts fit and give different record boundaries, conversion stops and asks for `--padded` or `--packed`. Select `--padded` for output from `mt2tpc` and for strict checks of a word-aligned source. For example, an odd final record missing its pad can itself be a complete packed file. The explicit switches read the input in one pass. The `--` argument ends option parsing.

The last filename extension becomes `.tap`. Padded input retains its alignment byte. Packed input gets a zero alignment byte in the SIMH output. The 16-bit `FFFF` word introduces a 65,535-byte record when followed by its full data, or denotes explicit end of medium when it is the final word. Marks retain their order and physical EOF adds no marks. Partial records and failed conversions preserve an existing destination. All named inputs are protected against output aliases.

Tests reconstruct the retained DOS-11 9-20C distribution tape byte-for-byte from an independently encoded TPC, verify both odd-record layouts, and attach a converted image read-only to the Open SIMH PDP-11 TM device.

From this folder, use the `winlibs-x64` CMake configure, build and CTest presets, then `cmake --install ../../bld/winlibs-x64/tpc2mt`. The build copies the executable beside its source. The [Windows workflow](../../WINDOWS-BUILD-WORKFLOW.md) gives the selected tools and the installed-copy checks. The three-copy qualification is recorded in `bld/winlibs-x64/tpc2mt/qualification.json`.
