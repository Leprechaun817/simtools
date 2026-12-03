# mtcvtv23 on Windows

Converts the historical word-aligned, 16-bit-count tape layout described by this source as pre-V2.3 into a standard SIMH tape. The source directory is `mtcvt23` and the command is `mtcvtv23.exe`. It accepts one or more inputs and replaces the last filename extension with `.tap`.

```powershell
.\mtcvtv23.exe 'G:\media\old.tpc'
```

An odd-length input record has one alignment byte. The converter preserves that byte and writes matching 32-bit little-endian counts around the payload. It widens each zero tape mark. A bare final `FF FF` becomes explicit SIMH end of medium. A complete 65,535-byte record remains a data record. Physical EOF contributes no additional marks. A truncated record, missing pad or incomplete length word fails and preserves the prior destination. Scan packed input with `tpc2mt --packed`.

Qualification uses independently constructed historical layouts, including nonzero pad bytes, a case with two possible interpretations, maximum-length records and the reconstructed TPC for the retained DOS-11 9-20C tape. The resulting SIMH tape is also checked on an Open SIMH PDP-11 TM device. The historical converter layout is covered. Running a pre-V2.3 simulator is outside this qualification.

From this folder, use the `winlibs-x64` CMake configure, build and CTest presets, then `cmake --install ../../bld/winlibs-x64/mtcvtv23`. The build copies the executable beside its source. The [Windows workflow](../../WINDOWS-BUILD-WORKFLOW.md) gives the selected tools and the installed-copy checks. The three-copy qualification is recorded in `bld/winlibs-x64/mtcvtv23/qualification.json`.
