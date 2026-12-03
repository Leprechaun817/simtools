# ODS2 message generator on Windows

The extensionless `message` Perl script reads VMS-style message definitions.
It writes a C header of numeric condition codes by default. Use `-t` for
the facility and message tables that `genmsg.c` compiles into a catalog.
Use `-m` to reconstruct editable message source with symbolic names and
severity information. A Windows host can perform the entire procedure.

## Run from PowerShell 7

Run these examples from the ODS2 utility directory. The output goes in the
current directory. Choose a separate output name for files you want to keep.

```powershell
$perl = 'C:\StrawberryPerl64\perl\bin\perl.exe'
& $perl .\message -h
& $perl .\message -qb vms_messages_en_us.msg en_us.msg english.h
& $perl .\message -qt vms_messages_en_us.msg en_us.msg english.mt
& $perl .\message -qm vms_msgdefs.h vms_msgdump.en_us.msg reconstructed-vms.msg
```

With zero filenames the script reads stdin and writes stdout. A single
filename names an input. With two or more filenames the last one names the
output. An explicit `-` selects stdin or stdout in its respective position.
Place a VMS definitions header before its decompiled message input so the
generator can recover the condition names and severities. `-q` suppresses
progress. `-b` saves an existing destination as `.bak`, then `.bak.1`,
`.bak.2`, and so on. Option, input, literal-resolution and output errors
return a failure status. The script uses the installed Perl and its core
modules. The source and installed copies can both be passed directly to Perl.

## Build an MDF and load it in ODS2

From `extracters/ods2/message-generator` use the serial Windows preset.
It syntax-checks and stages the script, generates a table from the supplied
English sources, builds a private copy of the C catalog writer with WinLibs
GCC, and emits `bld/winlibs-x64/ods2-message/catalog/messages.mdf`.

```powershell
$cmake = 'C:\Program Files\CMake\bin\cmake.exe'
& $cmake --preset windows-perl
& $cmake --build --preset windows-perl
& 'C:\Program Files\CMake\bin\ctest.exe' --preset windows-perl
& $cmake --install ..\..\..\bld\winlibs-x64\ods2-message
```

For a translation, configure a separate build directory and pass
`-DODS2_MESSAGE_INPUTS=<absolute-vms.msg>;<absolute-translation.msg>` as one
quoted PowerShell argument. Build that directory with `--parallel 1`. The
generated table is compiled into its private catalog writer. A standalone
`genmsg.exe` always writes the table that was compiled into that executable.
Inside ODS2, give `set message` the filename of your catalog in double quotes.
For example, after starting ODS2 from the build's `catalog` directory, run

```text
set message "messages.mdf"
show message 1 0x08621320
```

The English catalog displays `%SYSTEM-S-NORMAL` and `%TYPE-W-OPENIN` for
these values. A bare `show message` reports the active filename.

The install puts `message` in `bin` and the four distribution inputs in
`share/ods2/message`. GCC is used to make a binary MDF from a table. Python
is used by the Windows qualification runner. The Perl script itself needs
neither for header or message-source generation.

## Coverage

The Windows suite exercises file and stream input, backup rotation, syntax
and I/O failures, literal expressions, the supplied raw VMS message dump,
the English sources and the reconstructed catalog. It also compiles a
translation with a new condition and loads the resulting MDF in ODS2.
The generator implements ODS2's selected facilities and its documented subset
of VMS MESSAGE. Continuation lines and arbitrary facility prefixes are
outside that subset. FAO-to-printf conversion is approximate. The Windows
checks use the supplied English sources and a controlled translation.

On 2026-12-03 all three script copies passed seven groups and 34 calls
apiece. The English catalog contained 1,378 messages and 22 facility rows.
All 1,464 numeric definitions matched the supplied `ssdef.h` after
reconstruction and recompilation. The standalone CMake pipeline and the
ODS2 build produced byte-identical 80,991-byte English MDFs. The translation
test changed a formatted ODS2 message and added an independently numbered
`TYPE` message. ODS2 displayed both from the new MDF.

The qualified English build used Strawberry Perl 5.42.2 and WinLibs GCC
16.2.0. The host test receipts and runtime identities are recorded under
`bld/winlibs-x64/ods2-message/qualification.json`. The full ODS2 regression
rerun passed all 14 cases. The initial run recorded a PowerShell CLR failure
during the errors case. That case also passed on its separate rerun.
