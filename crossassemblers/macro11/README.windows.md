# macro11 and dumpobj on Windows

The source identifies this build as MACRO-11 **0.8 (07 Jul 2022)**.
Build and installation produce `macro11.exe` and `dumpobj.exe`.
The assembler defaults to RSX-11 variable-length object records.
RT-11 uses formatted binary records with a per-record checksum.

```powershell
.\macro11.exe -rsx -l add.lst -o add.obj add.mac
.\dumpobj.exe -rsx add.obj
.\macro11.exe -rt11 -o add-rt.obj add.mac
.\dumpobj.exe -rt11 add-rt.obj
```

Use `-o` for object output and `-l -` for a listing on stdout. Multiple
sources are assembled in the order supplied. `-I` adds an include directory,
`-p` adds a macro source directory, and `-m` loads a macro library. Windows
search paths use semicolons. `-x` as the final switch extracts the registered
libraries. `-h` lists the remaining options. A completed assembly can produce
a diagnostic object even when the assembler exits nonzero. Check the exit
status before using an object.

With an additional output argument, `dumpobj` can write an absolute load
tape for a simple absolute module. It reports a failure when the conversion
needs unsupported relocation. The bundled `obj2bin/obj2bin.pl` also converts
supported modules to binary load tapes and uses a separate Perl interpreter.
The Windows checks used Strawberry Perl 5.42.2. The two native programs
can be run directly with a Windows-only PATH. The installed translator and
its manual are in `share/macro11/obj2bin` under the install prefix.

The suite runs the upstream 32 small source tests and 17 bundled 2.11BSD
assembler modules with both object formats. It compares all 48 expected
listings, all three expected object dumps, both formats' decoded record
payloads, and the annotated register test that has no expected listing.
Only Windows line endings are normalized for listing and dump comparisons.
Sixteen 2.11BSD modules reproduce upstream diagnostics such as unsupported
PSECT attributes. The `syscalls` module assembles cleanly. The checks
establish regression compatibility for those sources.

Additional cases verify file handling and exit status, generated RT-11 and
RSX macro library lookup/extraction, binary RSX object-library extraction,
and checksum refusal. An absolute program from each object format is
translated by both `dumpobj` and `obj2bin.pl`. The PDP-11 simulator loads
all four tapes at octal 1000 and stores octal 20 at 1016.

From this utility directory, use PowerShell 7 and the serial WinLibs preset.

```powershell
$cm = 'C:\Program Files\CMake\bin\cmake.exe'
& $cm --preset winlibs-x64
& $cm --build --preset winlibs-x64
& 'C:\Program Files\CMake\bin\ctest.exe' --preset winlibs-x64
& $cm --install '../../bld/winlibs-x64/macro11'
```

The build copies the executable beside its source. The installed command is in
`bld/install/winlibs-x64/bin`. The full three-copy verification procedure is in
[the Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md).
The local qualification record is `bld/winlibs-x64/macro11/qualification.json`.
