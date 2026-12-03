# m8376 on Windows

`m8376` combines eight PROM dumps into a 4,096-byte binary containing 1,024 little-endian 32-bit words. It takes the low four bits of the byte at each chip address. The original program's socket-to-bit mapping and handling of longer programmer dumps are preserved.

```powershell
.\m8376.exe 'G:\PROMs\input set' 'G:\PROMs\assembled.bin'
```

With one directory argument, the output is `prom.bin` in that directory. With two arguments, the second is the exact output path. With no arguments on Windows, the historical paths are `C:\temp\m8376` for the eight inputs and `C:\prom.bin` for the result. Use `-h` or `--help` for the syntax.

## Input sockets

| Output word bits | Filename read by the original utility | DEC MS780-H revision D drawing SB08 |
| --- | --- | --- |
| 3–0 | `m8376e060.bin` | E37 |
| 7–4 | `m8376e058.bin` | E38 |
| 11–8 | `m8376e074.bin` | E53 |
| 15–12 | `m8376e073.bin` | E54 |
| 19–16 | `m8376e090.bin` | E69 |
| 23–20 | `m8376e089.bin` | E70 |
| 27–24 | `m8376e106.bin` | E84 |
| 31–28 | `m8376e105.bin` | E85 |

The filename column is the mapping used by this program. The right column transcribes the eight 1K × 4 devices on DEC's June 1984 MS780-H bootstrap ROM schematic, drawing K-CS-M8376-0-1, revision D, sheet SB08, PDF page 78. Its socket identifiers differ from Supnik's input names. The board revision from which his dumps originated is unverified. The output file contains consecutive chip addresses in the order supplied by the dumps. [DEC field maintenance print set MP01759](https://ftpmirror.your.org/pub/misc/bitsavers/pdf/dec/vax/780/MP01759_MS780H_Jun84.pdf#page=78)

Each file must supply at least 1,024 bytes. As in the original, the high nibble and any data after address 1,023 are ignored. The existing destination is replaced only after all eight files are read and the completed output is written. Missing and short dumps identify the affected file and return 1. An output that aliases an input, directly or by hard link, is rejected. Success returns 0.

## Build and verify

From this directory in PowerShell 7, run the `winlibs-x64` CMake configure, build and CTest presets. Install with `cmake --install ../../bld/winlibs-x64/m8376`. The build copies `m8376.exe` back beside its source. File publication uses the existing helper in `../cosy/cosy_output.h`. [Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md)

The original WinLibs reference build had only its two absolute path literals redirected for testing on G:. Its full 4,096-byte output for the reference pattern has SHA-256 `186a0602e29e15ceb3055176e511b003ff8f080b02d28a329e1bbd8c7901e287`. For a 1,023-byte chip it returned success and printed the byte offset as the file number. The new tests cover every missing and short socket, isolated data bits, ignored high nibbles and trailing bytes, path handling, and output preservation.

For the interchange test, the qualified `sfmtcvt` converts eight S1/S2 dumps per bank. `m8376` assembles two distinguishable images. The local network-disabled Open SIMH `vax780` loads these with `LOAD -R` and `LOAD -S`. The checker reads all 1,024 longwords from each of the MCTL0 and MCTL1 ROM arrays and compares them to independently generated words. These tests use controlled chip data. An original M8376 dump set, execution of its bootstrap firmware, and a physical board remain unverified. [Open SIMH VAX-11/780 binary loader](https://github.com/open-simh/simh/blob/87eb7d5e96f9ce0ee6ac183e20160e5c486b0712/VAX/vax780_syslist.c)

For a fresh verification, qualify `sfmtcvt` first and build the Open SIMH `vax780` target in the network-disabled WinLibs configuration. The three-copy receipt is `bld/winlibs-x64/m8376/qualification.json`. The original path-adjusted source and reference result are in its `baseline` folder. The register-level readback is the simulator check used for qualification. A preliminary script combining physical CPU examination and an instruction step ended with Windows status 0xC0000028 before emitting a transcript.
