# dbtap on Windows

List (`-l`), create (`-c`), append (`-a`), or extract (`-e`) DOS/BATCH-11 labelled files in SIMH tape images. Provide a new destination for create. Extract into the current directory. Existing ordinary host files with matching names can be replaced.

```powershell
.\dbtap.exe -c -P '12,34' -A '.MAC,.BAT' 'G:\work\files.tap' 'G:\work\HELLO.MAC'
.\dbtap.exe -l 'G:\work\files.tap'
.\dbtap.exe -e -E 'G:\work\files.tap'
```

| Option | Behavior |
| --- | --- |
| `-r n` | Maximum data record size, default 512. Numeric values are clamped to 512..65,536. The last record retains its actual length. |
| `-A list` | Exact, case-insensitive extension matching. Write LF or CRLF host lines as CRLF on tape. Extract CRLF as LF. Preserve lone CR, control-Z and binary files. |
| `-P project,programmer` | Octal pair, default `1,1`. Preserves the original positional arguments and wire bytes. The earlier help text interchanged their names. Byte 6 stores the programmer and byte 7 the project. |
| `-E` | Include the two octal numbers in extracted file names, e.g. `HELLO_12_34.MAC`. |
| `-S` | Emit the utility's 12-byte, six-character-name header. Default output has a 14-byte header allowing nine name characters. Both use a three-character extension. |

The retained DEC V004A distribution contains MTO V003B, whose source specifies a seven-word label with the final word unused. For that label shape, use the default and a name of at most six characters. The original utility calls its 12-byte form “strict.” Choosing it reproduces that utility format. The independently tested `fsio dosmt` reader accepts 14-byte labels and full 512-byte data records. Read-only mount checks separately confirmed that fsio rejects a 12-byte header paired with 512 data bytes and a 14-byte header paired with a 511-byte data record. The two-way interoperability test used an exact 512-byte binary payload, extended names and unequal account components. [DEC BASIC-PLUS manual, section 12.3.2](https://www.bitsavers.org/pdf/dec/pdp11/rsts-11/V004/DEC-11-ORBPA-A-D_BASIC-PLUS_LangMan_Oct72.pdf)

The Windows test suite compares encoded labels and payloads against independent byte fixtures, checks ASCII across record boundaries, invalid labels, directory dates, append and multiple inputs. It runs the Open SIMH TM reader and exchanges data with the project's fsio executable. The SIMH check runs at the simulator console. A DOS/BATCH guest boot or hardware drive is outside this qualification. [DEC MTO source in the retained V004A kit](../../../CS_Printf_Library/artifacts/SimtoolsArchiveReview/dos-v004a-source-native-20261114/decoded-sources/gs0106/u257-MTO.PAL.txt)

Use the `winlibs-x64` configure, build and test presets in this directory and install the build at `../../bld/winlibs-x64/dbtap`. The executable is also copied here. The [Windows workflow](../../WINDOWS-BUILD-WORKFLOW.md) describes the three-copy check and its local `qualification.json` record.
