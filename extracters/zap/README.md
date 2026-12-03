# zap.py on Windows

Run `extracters\zap.py` with the installed Python 3 on the host. It removes
one SIMH disk metadata trailer in place. Use an offline, writable image.
With several image names, the script visits them from left to right.

```powershell
$python = 'C:\Program Files\Python315\python.exe'
$zap = 'D:\GitHub\simtools\extracters\zap.py'
& $python -I -B -S $zap
& $python -I -B -S $zap 'G:\work\disk.dsk'
& $python -I -B -S $zap -q -f 'G:\work\first.dsk' 'G:\work\second.dsk'
```

The first command prints usage. The second asks before removing a valid
trailer. Enter or a reply beginning with `n` leaves the file intact. A reply
beginning with `y` in either case authorizes removal. The third command
processes both files without prompting.

| Argument | Behavior for subsequent images |
| --- | --- |
| `-f` | Remove a recognized trailer without prompting. All format checks still apply. |
| `-q` | Suppress routine status messages. Confirmation prompts and checksum warnings remain visible. |
| Image path | Open the named file for update. Quote paths containing spaces. |

A candidate image must be at least 8,192 bytes long and a multiple of 512
bytes. Its final block must begin with lowercase ASCII `simh`. Bytes
508–511 of that block must contain the big-endian CRC-32 of bytes 0–507.
On confirmation or with `-f`, the script removes exactly the last 512 bytes.
Earlier sectors, including trailing zero sectors in the disk payload, are
preserved. The script uses the signature and CRC to recognize a trailer.
It does not examine the guest filesystem or cross-check the drive geometry.

An exit code of 0 can mean a trailer was removed, the operator declined,
or an image was skipped, including a CRC mismatch. An input/output error or
end of input at the prompt reports the affected file on stderr, exits with
code 1, and stops processing later arguments. Changes to earlier files stand.

## Stage, test and install

Use PowerShell 7 in `D:\GitHub\simtools\extracters\zap`. The preset names
the approved installed Python from this qualification. If the installation
changes, select the newest approved interpreter and override the path at
configure time with `"-DPython3_EXECUTABLE=<absolute path>"`.

```powershell
$cmake = 'C:\Program Files\CMake\bin\cmake.exe'
& $cmake --preset windows-python
& $cmake --build --preset windows-python
& 'C:\Program Files\CMake\bin\ctest.exe' --preset windows-python
& $cmake --install '..\..\bld\winlibs-x64\zap'
```

CMake checks the script's Python syntax in memory and stages a byte-for-byte
copy under `bld\winlibs-x64\zap\bin`. The original script stays at its
historical utility path. Installation places the staged script in
`bld\install\winlibs-x64\bin` and the two guides in `share\doc\zap` under
that prefix. Python supplies `sys`, `io`, and `zlib`. There is no package
installation or interpreter deployment step.

CTest exercises the staged script. To run the same checks against either
deployed copy, provide that script and a receipt directory to the test runner.
The suite uses the local Open SIMH PDP-11 console for `DISKINFO` and Windows
`fsutil` to make sparse test images. The utility itself needs only Python.

```powershell
$python = 'C:\Program Files\Python315\python.exe'
$pdp11 = 'D:\GitHub\simh\PDP11\pdp11.exe'
$checks = '..\..\bld\winlibs-x64\zap\checks'
& $python -I -B -S .\check_zap.py --script '..\zap.py' --pdp11 $pdp11 --receipts "$checks\utility"
& $python -I -B -S .\check_zap.py --script '..\..\bld\install\winlibs-x64\bin\zap.py' --pdp11 $pdp11 --receipts "$checks\installed"
```

Each case owns a temporary directory under `G:\SimtoolsZapTests` and checks
its removal during cleanup. Command output, hashes and cleanup results go
in a separate timestamped receipt for each suite. See the
[Windows qualification record](windows-python-validation.md).
