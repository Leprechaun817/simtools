# tp512cvt on Windows

Wraps each input stream in fixed 512-byte SIMH records and writes two final tape marks. A partial last block gets zero-filled to 512 bytes. An empty input produces two marks. The converter replaces the last filename extension with `.tap` or appends `.tap` to an extensionless name. A source already named `.tap` would resolve to itself and is refused. A failed output conversion preserves the existing destination.

```powershell
.\tp512cvt.exe 'G:\media\stand.tp' 'G:\media\boot.bin'
```

The retained 4.3BSD `stand.gz` supplies a 106,496-byte input stream. The checks compare all 208 records and the two tape marks with independently encoded bytes. Open SIMH reads that result through its PDP-11 TM tape drive. This validates the blocking and framing of the host utility. Guest installation and boot require separate evidence.

From this folder, use the `winlibs-x64` CMake configure, build and CTest presets, then `cmake --install ../../bld/winlibs-x64/tp512cvt`. The build copies the executable beside its source. The [Windows workflow](../../WINDOWS-BUILD-WORKFLOW.md) gives the selected tools and the installed-copy checks. The three-copy qualification is recorded in `bld/winlibs-x64/tp512cvt/qualification.json`.
