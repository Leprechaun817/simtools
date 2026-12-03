# simh support/migration tools.

The tools are organized into categories, each of which has a subdirectory.

For consistency, each tool has its own subdirectory, even if it only contains a single file.
(READMEs for tools without them are welcome)

The local Windows build work follows the
[per-utility GCC/CMake workflow](WINDOWS-BUILD-WORKFLOW.md), completing each
utility's build, tests, installation, and executable placement individually.

## Configuration support

Tools to assist with configuring a simulator.

Directory | Contents
---- | ----
config11 | Calculate the floating address space layout of a PDP-11 or VAX.

## Converters

Tools that convert/support simulator data file formats

Directory | Contents
---- | ----
asc | Convert ASCII file line endings
[cosy](converters/cosy/README.windows.md) | Compress and extract CDC 1700 COSY source card decks
decsys | Convert decimal listing file to a DECtape file
dtos8cvt | Convert a PDP-8 DECtape image from OS/8 format to simulator format
gt7cvt | Convert a gt7 magtape dump to a SIMH magtape
hpconvert | Convert an HP disc image between SIMH and HPDrive formats
imd2dsk | Convert an ImageDisk (IMD) file to DSK (pure data)
indent | Convert simulator sources to 4-column tabs
lbn2pbn | Logical-to-physical (and reverse) converter for single-sided floppy disk images
littcvt | Remove density maker from litt format tapes
[m8376](converters/m8376/README.windows.md) | Assemble eight 1K x 4 PROM dumps into a 4 KiB VAX memory-controller ROM image
mt2tpc | Convert a simh simulated magtape to TPC format
mtcvtfix | Fix a SIMH magtape containing a misread EOF
mtcvtodd | Convert an E11 magtape (with odd record sizes) to SIMH
mtcvtv23 | Convert a tape image in .TPC format to SIMH (.tap)
noff | Remove <ff> (formfeed, \f) from a source listing
[sfmtcvt](converters/sfmtcvt/README.windows.md) | Convert and interleave one, two or four Motorola S1/S2 PROM dumps
strrem | Remove a string from each line of a file
strsub | Substitute a string in each line of a file
tar2mt | Convert a tar file to a simulated 8192B blocked magtape
tp512cvt | Convert a tp data file to a simulated 512B blocked magtape
tpc2mt | Convert a TPC simulated magtape to simh format

## Cross-assemblers

Cross-assemblers for various machine architectures

Directory | Contents
---- | ----
[hpasm](crossassemblers/hpasm/README.windows.md) | HP 2100 absolute binary paper-tape assembler.
[macro1](crossassemblers/macro1/README.windows.md) | PDP-1 assembler for block-loader and pure RIM tapes.
[macro7](crossassemblers/macro7/README.windows.md) | PDP-7 RIM paper-tape assembler.
[macro8x](crossassemblers/macro8x/README.windows.md) | PDP-8 assembler for BIN, RIM and mixed paper tapes.
[macro11](crossassemblers/macro11/README.windows.md) | PDP-11 RSX-11 and RT-11 object assembler with the companion `dumpobj` and the `obj2bin.pl` translator.

The macro11 source and changelog identify version 0.8 (7 July 2022).
The earlier synchronization note recorded tag `macro11-v0.7.2` from
[the upstream macro11 project](https://gitlab.com/Rhialto/macro11).

Build instructions and the five sets of qualification results are in the
[Windows cross-assembler workflow](WINDOWS-BUILD-WORKFLOW.md#windows-cross-assemblers).

## Extracters

Data extraction tools

Except as noted, all read SIMH tape container format.

Directory | Contents
---- | ----
backup | Extract files from a TOPS-10 backup tape 
ckabstape | Disassemble 18-bit binary paper tape
mmdir | List directory of Interdata MDM tape
mtdump | Dump the record structure of a SIMH, E11, TPC, or P7B
ods2 | Directory, Copy & Search commands for VMS ODS2 disk images
rawcopy | Create SIMH disk image from physical media on RAW device.
rstsflx | Manipulate PDP11 RSTS file systems.
sdsdump | Disassemble SDS SDS paper tape
tpdump | Dump files on IBM 1401 tape

## File systems

Provide access to a foreign files system from a host machine.

Directory | Contents
---- | ----
putr | Read (and write some) DEC filesystems from PCs

