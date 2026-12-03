# checker.pl on Windows

The MACRO-11 checker lists global symbols referenced by its inputs that have
no definition in any input. Each output line gives the symbol and the files
that reference it. Symbols are sorted. File names and repeated references
appear in encounter order. A weak reference is included, and any listed
definition resolves the name. Multiple definitions satisfy this check.

Run the script with the installed Strawberry Perl. Binary operands use
the default RSX-11 format of the accompanying `dumpobj.exe`. Text files
whose names end in `.def` (case-insensitive) supply `dumpobj` listings.
The checker reads `GLOBAL` entries inside `GSD:` / `ENDGSD` sections.
It accepts the six-character space-padded names written by `dumpobj`.

```powershell
$perl = 'C:\StrawberryPerl64\perl\bin\perl.exe'
$bin = 'D:\GitHub\simtools\bld\install\winlibs-x64\bin'
& $perl "$bin\checker.pl" 'caller.obj' 'provider.obj'
```

For an RT-11 object, use the decoder's RT-11 switch to produce a text
listing. PowerShell 7 can pass that listing to the same check alongside
RSX-11 objects.

```powershell
& "$bin\dumpobj.exe" -rt11 'rt-caller.obj' > 'rt-caller.def'
if ($LASTEXITCODE -ne 0) { throw 'RT-11 object decoding failed' }
& $perl "$bin\checker.pl" 'rt-caller.def' 'provider.obj'
```

A completed report exits with status 0, including when it lists unresolved
symbols. `(none)` means that every observed reference had a definition,
or that there were no references. An input or decoder failure produces a
diagnostic on standard error, exits with status 1, and suppresses the
report. A failed output write also exits with status 1.

The staged and installed scripts find `dumpobj.exe` beside themselves.
The source script finds it one directory up in `crossassemblers/macro11`.
A standalone copy also searches PATH. Text-only checks need just Perl.

## Stage, test and install

Run these commands serially from `crossassemblers/macro11/tools/checker`
in PowerShell 7. The preset selects the installed Strawberry Perl and the
approved host Python for testing. The C locale avoids a startup warning
from this Windows Perl when the surrounding environment specifies C.UTF-8.

```powershell
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:LC_ALL = 'C'
$cmake = 'C:\Program Files\CMake\bin\cmake.exe'
$ctest = 'C:\Program Files\CMake\bin\ctest.exe'
$perl = 'C:\StrawberryPerl64\perl\bin\perl.exe'
$python = 'C:\Program Files\Python315\python.exe'
$root = '../../../..'
$build = "$root/bld/winlibs-x64/checker"
$bin = "$root/bld/install/winlibs-x64/bin"
$runner = "$root/converters/support/check_converter.py"
$null = New-Item -ItemType Directory -Path $build -Force
& $cmake --preset windows-perl 2>&1 | Tee-Object "$build/configure.log"
& $cmake --build --preset windows-perl --clean-first --verbose 2>&1 | Tee-Object "$build/build-final.log"
& $ctest --preset windows-perl --verbose 2>&1 | Tee-Object "$build/ctest-final.log"
& $cmake --install $build 2>&1 | Tee-Object "$build/install.log"
& $python -I -B -S $runner --interpreter $perl --exe "$bin/checker.pl" --tests ./checks.py --receipts "$build/checks/installed"
& $python -I -B -S $runner --interpreter $perl --exe ../checker.pl --tests ./checks.py --receipts "$build/checks/utility"
& ./Record-Checker.ps1
```

CMake checks Perl syntax with warnings enabled and stages the script with
the qualified MACRO-11 decoder. The tests assemble fixtures with the local
`macro11.exe`, compare both object formats against the bundled
`test-complex-reloc.objd.ok` reference, and check temporary-directory
cleanup on G:. The three-copy record is `bld/winlibs-x64/checker/qualification.json`.
