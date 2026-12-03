# strsub on Windows

Run `strsub search replacement file [file ...]`. Each output is a sibling `.new` file. The search is literal and case-sensitive. Only the first match on each logical line is replaced, and the replacement is emitted once. Spaces, brackets and punctuation can be included by quoting arguments in PowerShell 7.

An empty replacement removes the first match. For example, `strsub 'e-drive\' '' listing.txt` performs the same edit as `strrem listing.txt`. An empty **search** has a different historical behavior. It emits the replacement once for every input line, consuming the entire line including its newline. Thus three input lines and a replacement of `X` produce `XXX`. Empty input emits nothing.

Native Windows text mode translates line endings to CRLF on output and treats DOS Ctrl-Z as end of input. A standalone CR stays in the line, and the visible portion of each line ends at its first NUL. A search may include the line's terminating LF. The program reads complete logical lines, including search strings that cross the old 254-byte read boundary.

The tests substitute `deck` for `card` in the CDC 1700 COSY source listing. The output matches the original executable across all 14,134 bytes. Of 47 occurrences, 44 were replaced and the three later occurrences on their respective lines were preserved. Invalid invocations and file errors return a failing exit status.

Use the `winlibs-x64` CMake configure, build and CTest presets from this folder. The build copies `strsub.exe` beside the source. Install with `cmake --install ../../bld/winlibs-x64/strsub`. The three-copy qualification record is `bld/winlibs-x64/strsub/qualification.json`. [Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md)
