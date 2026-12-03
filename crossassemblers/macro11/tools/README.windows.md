# varrec on Windows

`varrec.exe` reads binary variable-length records from standard input and
writes their concatenated payloads to standard output. Each record begins
with a two-byte little-endian payload length (0 through 65,535). An odd
length requires one pad byte of any value. A zero length contributes no
bytes and processing continues. Record boundaries and padding are discarded.
The filter adds no delimiters or line endings.

An RSX-11 object from `macro11 -rsx` uses this framing. Its flattened output
contains the object records' contents, including metadata and relocation.
The command takes its files through standard streams. From the utility
directory in PowerShell 7, redirect them to distinct files.

```powershell
$run = Start-Process -FilePath .\varrec.exe -NoNewWindow -Wait -PassThru `
    -RedirectStandardInput .\sample.obj -RedirectStandardOutput .\payload.bin
if ($run.ExitCode -ne 0) { throw "varrec exited with $($run.ExitCode)" }
```

Exit status 0 indicates a complete conversion, including empty input.
An incomplete length, payload, or pad produces a diagnostic on standard
error and a failure status. Only earlier complete records are emitted in
that case. A failed write or final flush also returns failure, and the
destination can contain partial output.

## Build and verify

The Windows x64 build uses the shared WinLibs CMake preset. Run these
commands one at a time from `crossassemblers/macro11/tools` in PowerShell 7.
The object interoperability case uses the qualified `..\macro11.exe` as
its test-data producer.

```powershell
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$cmake = 'C:\Program Files\CMake\bin\cmake.exe'
$ctest = 'C:\Program Files\CMake\bin\ctest.exe'
$build = '../../../bld/winlibs-x64/varrec'
$install = '../../../bld/install/winlibs-x64'
$support = '../../../converters/support'
$python = 'C:\Program Files\Python315\python.exe'
$null = New-Item -ItemType Directory -Path $build -Force
& $cmake --preset winlibs-x64 2>&1 | Tee-Object "$build/configure.log"
& $cmake --build --preset winlibs-x64 --clean-first --verbose 2>&1 | Tee-Object "$build/build-final.log"
& $ctest --preset winlibs-x64 --verbose 2>&1 | Tee-Object "$build/ctest-final.log"
& $cmake --install $build 2>&1 | Tee-Object "$build/install.log"
& $python -I -B -S "$support/check_converter.py" --exe "$install/bin/varrec.exe" --tests ./checks.py --receipts "$build/checks/installed"
& $python -I -B -S "$support/check_converter.py" --exe ./varrec.exe --tests ./checks.py --receipts "$build/checks/utility"
& "$support/Record-Converter.ps1" -UtilityDirectory (Get-Location).Path -ExecutableName varrec
```

The build copies `varrec.exe` beside `varrec.c`. The serial check suite
uses a Windows-only executable search path and per-case directories on G:.
The three-copy receipt is `bld/winlibs-x64/varrec/qualification.json`.

The original executable appended 65,535 bytes of `FF` on clean EOF in both
an empty stream and a single `OK` record. The observations are in the build
directory under `baseline/observed.json`. The regression cases check those
boundaries, all 256 pad values, payloads through 65,535 bytes, incomplete
records, and read and write failures. The assembly case flattens a 70-byte
RSX-11 object to 59 bytes and checks all five payloads against fixed values.
The RT-11 object for the same source independently checks those values with
its own record lengths and checksums.
