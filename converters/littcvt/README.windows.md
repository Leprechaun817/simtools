# littcvt on Windows

Run `littcvt file [file ...]` to remove the four-byte prefix from each Litt tape image. For example, `littcvt reel.litt` writes `reel.new` beside its input. Each output replaces the last filename extension.

The converter ignores the value of the four header bytes and copies every subsequent byte through physical EOF. It interprets neither density nor the body’s record boundaries. Four input bytes produce an empty file. Inputs shorter than four bytes fail and leave any prior destination intact. Supply an input whose prefix you intend to remove. A plain SIMH tape can have a valid-looking first four bytes of its own.

The tests cover arbitrary binary payloads, both byte orders of a sample prefix, multiple 64 KiB transfer boundaries and source/destination protection. A constructed prefix around the retained DOS-11 9-20C distribution is removed and the recovered image is compared byte-for-byte with the original. Open SIMH’s read-only PDP-11 TM scan checks all 3,526 records and 109 tape marks. Original Litt-captured media with independently authenticated header provenance remain unverified.

Use the `winlibs-x64` CMake configure, build and CTest presets in this directory, followed by `cmake --install ../../bld/winlibs-x64/littcvt`. Building also places the executable in this folder. The [Windows workflow](../../WINDOWS-BUILD-WORKFLOW.md) describes the three-copy checks. The receipt is `bld/winlibs-x64/littcvt/qualification.json`.
