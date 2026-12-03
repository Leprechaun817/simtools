# macro7 on Windows

`macro7 [-dmpx] source [source ...]` assembles PDP-7 source into a
`.rim` paper tape and `.lst` listing alongside the first input.
`-d` lists symbols, `-m` lists macro expansions, `-p` writes permanent
definitions, and `-x` adds a concordance. RIM is the sole output mode.
The old source synopsis erroneously advertised `-r`. Assembly errors
return nonzero and leave an `.err` file and the prior object, if any.
Successful assembly removes the error file.

The tests compare 18-bit words and RIM framing, rebuild the 13-word PDP-7
reader bootstrap at octal 17762, and boot a separate addition program
through the simulated paper-tape reader. Additional cases cover macros,
VFD fields, conditional assembly, radix, and two source files.

From this utility directory, use PowerShell 7 and the serial WinLibs preset.

```powershell
$cm = 'C:\Program Files\CMake\bin\cmake.exe'
& $cm --preset winlibs-x64
& $cm --build --preset winlibs-x64
& 'C:\Program Files\CMake\bin\ctest.exe' --preset winlibs-x64
& $cm --install '../../bld/winlibs-x64/macro7'
```

The build copies the executable beside its source. The installed command is in
`bld/install/winlibs-x64/bin`. The full three-copy verification procedure is in
[the Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md).
The local qualification record is `bld/winlibs-x64/macro7/qualification.json`.
