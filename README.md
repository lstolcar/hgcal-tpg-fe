# hgcal-tpg-fe

## Motivation
Emulation of the Trigger Primitive Generation (TPG) by HGCAL frontend ASICs.

## Stage-1 tower sums: quick start

After cloning, check out the branch containing this guide. Run the commands below
from the **repository root**, where `Makefile.towers` is located. Both programs
calculate their outputs from the input data; they do not read expected results.

For the functions that read, calculate and write data, and where to adapt the
code for a new input format, see the [code and data flow guide](#stage-1-tower-sums-code-and-data-flow).

| Program | Input format | E/H selection |
| --- | --- | --- |
| `EmulTowerVFinTest.exe` | Binary energy codes, a mapping and a parameter file | `--region E` or `--region H`, one region per run |
| `EmulTowerPRRTest.exe` | EMPv2 packets using the supported PRR payload layout | Processes E and H in the same run |

The `Test` suffix is part of the driver names: these programs run the emulator.
The separate `tests/test_*.cpp` files implement regression and boundary checks.
Do not use the top-level default `make` target for this quick start; it builds
other emulators with additional dependencies.

### Binary input vectors: E or H

This driver needs only a C++17 compiler. ROOT, yaml-cpp, CMSSW and EMP/HLS
dependencies are not required for this target.

```bash
make -f Makefile.towers EmulTowerVFinTest.exe
./EmulTowerVFinTest.exe --region E --output output/CEE
./EmulTowerVFinTest.exe --region H --output output/CEH
```

Without explicit file arguments, the following files are read from
`tests/data/tower_vfin/`:

| Purpose | E | H |
| --- | --- | --- |
| Input codes | `inputs_E_PRR_fullTest_max27b_9b_5e3m.txt` | `inputs_H_PRR_fullTest_max27b.txt` |
| Parameters | `parameters_3_E_vFin.vh` | `parameters_3_H_vFin.vh` |
| Mapping | `CE_E_dummy_20x30_241217.vh` | `CE_H_dummy_20x30_241217.vh` |

E input has one 8-bit 5E3M code per line, optionally padded with a leading zero
to nine bits. H input has six 9-bit 5E4M words per line, one channel per line.
`//` comments are allowed. The H parameter counts double streams: 180 double
streams correspond to 360 single-stream mapping channels and 2160 input words.
Input counts, output counts and mapping indices must agree with the parameters;
the arithmetic does not hard-code 120/360 channels or 600 outputs.

### Use new data without editing C++

File names are arbitrary when passed explicitly. For example, after placing a
new H input, matching parameters and a matching map in `data/`:

```bash
./EmulTowerVFinTest.exe --region H \
  --input data/new_H.txt \
  --parameters data/parameters_H.vh \
  --map data/map_H.vh \
  --output output/new_H
```

If the geometry and settings are unchanged, only `--input` and `--output` need
to change. `--data-dir` changes the directory for the standard file names in the
table; it does not scan a directory or process every file in it. Each binary
input file contains one input vector. Run once per file for multiple vectors.
Use a different output directory for each run: output files are overwritten.

Keep the expected parameter names inside each `.vh`, including the `_E` or `_H`
suffix. The reader supports decimal integer literals and additions such as
`18+1`; it is not a general Verilog parser. The structured mapping format and
dimension comments must follow the supplied examples. Parameter declarations
take precedence over comments, some of which describe older H configurations.

### EMPv2 input: E and H together

This target additionally needs `EMPTools/CMSSWCode/L1Trigger/DemonstratorTools/`
and the HLS arbitrary-precision headers. If these are already installed, skip
their setup. For a fresh checkout, the repository provides:

```bash
git submodule update --init EMPTools/HLS_arbitrary_Precision_Types
(cd EMPTools && bash getCMSSWCode.sh)
```

`getCMSSWCode.sh` fetches its CMSSW dependency using a GitHub SSH URL, so that
access must be configured before running it. The standalone binary-input
driver above can be built without this step.

Build the EMP driver and run the small included smoke test:

```bash
make -f Makefile.towers EmulTowerPRRTest.exe
./EmulTowerPRRTest.exe \
  --input tests/data/tower_emp/low_energy_emp.txt \
  --map-e tests/data/tower_emp/CE_E_test.vh \
  --map-h tests/data/tower_emp/CE_H_vfin_test.vh \
  --parameters-e tests/data/tower_emp/parameters_E_vfin_test.vh \
  --parameters-h tests/data/tower_emp/parameters_H_vfin_test.vh \
  --output output/EMP_demo
```

The small maps and parameter dimensions belong together. This is a format and
arithmetic smoke test, not a physical reconstruction-quality measurement.

For the full repository EMP sample and the supplied E/H maps and parameters:

```bash
./EmulTowerPRRTest.exe \
  --input input/stage1-PRR/EMPSample/rx_summary_60.txt \
  --map-e tests/data/tower_vfin/CE_E_dummy_20x30_241217.vh \
  --map-h tests/data/tower_vfin/CE_H_dummy_20x30_241217.vh \
  --parameters-e tests/data/tower_vfin/parameters_3_E_vFin.vh \
  --parameters-h tests/data/tower_vfin/parameters_3_H_vFin.vh \
  --max-bx 2 --output output/EMP_full
```

Supply `--parameters-e` and `--parameters-h` together. They set independent
E/H windows: the supplied files use TB=18 for E and TB=15 for H. Parameter and
mapping dimensions are checked against the EMP link layout. File-configured
runs saturate decoded values exceeding 27 bits, as specified by vFin.
An explicit `--input-overflow reject` instead enables strict range diagnostics.
The full EMP sample contains such large values; it is not a physical resolution
benchmark. `--first-bx` and `--max-bx` select packet indices, not the repeating
four-bit BX value in packet headers.

Do not combine parameter files with manual bit/window flags such as
`--trim-bits`, `--input-msb-e` or `--sum-width-h`: this is rejected rather than
silently overriding values. Without parameter files, the previous manual/default
mode remains available, including TB=14 and the default overflow policy `reject`.
EMPv2 is the transport format; the reader specifically supports the repository's
PRR layout. A different payload layout requires an adapter change.

### Read the outputs and run checks

Binary-input runs write `rezultati_E_cpp*` or `rezultati_H_cpp*`:

| Suffix | Meaning |
| --- | --- |
| `_integer.txt` | Final 19-bit sum before 4E4M encoding, decimal |
| `_integer_bin.txt` | The same sum as 19 bits |
| `.txt` (e.g. `rezultati_H_cpp.txt`) | Packed 4E4M code in decimal, not unpacked energy |
| `_4e4m.txt` | The same packed code as `eeee_mmmm` |

Each line corresponds to one pTT in mapping-index order. EMP runs write
`ptt_E.csv` and `ptt_H.csv` with hexadecimal packed codes for each packet, plus
`energy.csv` with input/mapped/reconstructed energies and saturation counts.
Both drivers write `run.json` with the actual configuration. The EMP metadata
also records the source parameter paths and independent E/H output scales.
`--trace` adds `input_trace.csv` and `tower_trace.csv` with calculated intermediate
values. Energy units are decoded-input integer units unless separately calibrated.

```bash
./EmulTowerVFinTest.exe --help
./EmulTowerPRRTest.exe --help
make -f Makefile.towers check-vfin  # binary input, E/H arithmetic and I/O checks
make -f Makefile.towers check      # full suite, including EMP dependencies
```

Code entry points and detailed notes:

- [Binary driver](stage1-PRR/EmulTowerVFinTest.cpp) and [input/parameter readers](TPGStage1Emulation/TowerVFin.cpp).
- [EMP driver](stage1-PRR/EmulTowerPRRTest.cpp) and [PRR payload reader](TPGStage1Emulation/TowerEmpReader.cpp).
- [Single E/H arithmetic implementation and mapping parser](TPGStage1Emulation/TowerSums.cpp), with [configuration and public API](TPGStage1Emulation/TowerSums.h).
- [Binary-format details](stage1-PRR/TOWER_VFIN.md) and [EMP-format details](stage1-PRR/TOWER_EMP.md).

## Stage-1 tower sums: code and data flow

Start with `main()` in the driver for the input format you have. The driver
chooses files and parameters, calls readers and the shared calculation, then
writes the returned results. The calculation itself does no file I/O.
CE-E and CE-H share the arithmetic implementation; they have separate readers,
mapping shapes and bit-window settings.
All tower calculations now live in `TPGStage1Emulation/TowerSums.cpp`.
`TowerSums.h` declares the configuration, result types and the two public
methods `TowerSums::emulateCE_E()` and `TowerSums::emulateCE_H()`.

### 1. Input files and their readers

| Input | Where to look | What the code returns |
| --- | --- | --- |
| Binary CE-E codes | [TowerVFin.cpp](TPGStage1Emulation/TowerVFin.cpp): `tower::readVFinInputsE()` | `vector<uint64_t>`: one packed 8-bit 5E3M code per input index |
| Binary CE-H codes | [TowerVFin.cpp](TPGStage1Emulation/TowerVFin.cpp): `tower::readVFinInputsH()` | `vector<vector<uint64_t>>`, indexed as `[word][channel]`: six packed 9-bit 5E4M words per channel |
| EMPv2 file | [TowerEmpReader.cpp](TPGStage1Emulation/TowerEmpReader.cpp): `tower::EmpReader` constructor | Calls `l1t::demo::read(..., FileFormat::EMPv2)` to load link frames; `inspect()` checks packet boundaries and the supported PRR layout |
| One EMP packet | Same file: `tower::EmpReader::packet(index)` | `EmpInputs`: E `moduleSums`, H `stcs[word][channel]`, H `validStcs[word][channel]`, packet/BX information |
| E/H parameter files | [TowerVFin.cpp](TPGStage1Emulation/TowerVFin.cpp): `readVFinParametersE/H()` and `VFinParametersE/H::config()` | Dimensions and a `tower::Config` containing the actual E/H bit windows and overflow policy |
| E/H mapping files | [TowerSums.cpp](TPGStage1Emulation/TowerSums.cpp): `getParametersFromVhFile()` and `vhArchInputToArray_CE_E/H()` | E `mapping[tower][input]`; H `mapping[tower][channel][word]`; each entry is the integer coefficient k for a weight k/16 |

These readers return **packed codes**, even though the container type is
`uint64_t`. Energy decoding happens later in the arithmetic. In the binary
files, nonempty line order defines the E input index or H channel index;
the six H words follow word indices 0 to 5. Those indices must match the map.
The E/H input files are already encoded energies, not ROOT ntuples or GeV lists.

In EMP mode, `packet()` extracts both regions from the **same EMP file**. It
extracts E module-sum codes from the two BC payloads and H codes from the three
STC payloads in each link pair. `convert4E3MTo5E4M()` normalizes STC4A codes to
the H 5E4M representation. The validity mask distinguishes real H words from
unused slots. Link-pair ordering defines the input indices used by the maps.

File paths and default file names are selected by `parse()` in the respective
driver. Changing only a file name or location is handled by CLI arguments;
the quick-start tables above list the defaults.

### 2. Driver calls: the order to read in the source

For binary input, open
[EmulTowerVFinTest.cpp](stage1-PRR/EmulTowerVFinTest.cpp), `main()`:

1. `parse()` selects E or H and the input/parameter/map/output paths.
2. `readVFinParametersE/H()` loads the selected region's parameters;
   `p.config()` builds its configuration.
3. `getParametersFromVhFile()` reads map dimensions and checks them against
   the parameter file.
4. The E branch calls `readVFinInputsE()` and `vhArchInputToArray_CE_E()`;
   the H branch calls `readVFinInputsH()` and `vhArchInputToArray_CE_H()`.
5. `sums.emulateCE_E/H()` computes a `tower::Result` in `TowerSums.cpp`.
6. The output loops in this same `main()` write the result files.

Both branches are in this driver, but `--region E|H` selects **one region per
invocation**. Each input file supplies one vector, not a series of events.

For EMP input, open
[EmulTowerPRRTest.cpp](stage1-PRR/EmulTowerPRRTest.cpp), `main()`:

1. `parse()` chooses the paths and configuration. It loads the optional
   paired E/H parameter files when those CLI options are present.
2. `tower::EmpReader reader(options.input, ...)` reads the EMP file.
3. `getParametersFromVhFile()` and `vhArchInputToArray_CE_E/H()` load both
   maps and check their dimensions against the EMP layout and any profiles.
4. The packet loop calls `reader.packet(i)` and then, for **every packet**:

```cpp
const auto e = sums.emulateCE_E(event.moduleSums, eMap, options.config);
const auto h = sums.emulateCE_H(event.stcs, hMap, options.config, event.validStcs);
```

5. `record()` writes E and H result rows; `metadata()` writes `run.json`
   after successful completion. `Totals::add()` / `print()` produce the
   terminal summary across the selected packets.

### 3. Shared processing: decoding, trimming, fractions and sums

The two `TowerSums::emulateCE_E/H()` methods are implemented directly in
[TowerSums.cpp](TPGStage1Emulation/TowerSums.cpp). They decode the corresponding
input format and both call the same internal `process()` function in that file.
The public declarations and result/configuration types are in
[TowerSums.h](TPGStage1Emulation/TowerSums.h).

| Calculation stage | Function and location |
| --- | --- |
| Decode E 5E3M / H 5E4M | `emulateCE_E/H()` calls `Utilities::unpack5e3mToInt()` / `unpack5e4mToInt()` in [Utilities.cpp](TPGStage1Emulation/Utilities.cpp) |
| Normalize the H array layout | `emulateCE_H()` flattens `[word][channel]` to `channel * words + word`, together with the corresponding map and validity mask |
| Apply the 27-bit policy and reduce the input window | Internal `process()` and `reduceBits()` in `TowerSums.cpp` |
| Multiply by map fractions and sum per pTT | `process()` calls `sixteenths(T, k)`, computing `(T*k)>>4`, then adds the contributions |
| Reduce the sum to 19 bits | `process()` calls `reduceBits()` again with the sum window, including saturation and rounding-carry checks |
| Encode the final 4E4M code | `process()` calls `Utilities::pack4e4mFromInt()`; a saturated final 19-bit sum gives `0xFF` |
| Reconstruct energy for diagnostics | `unpack4E4M()` and `result.outputScale` in `TowerSums.cpp` |

The returned `tower::Result` is defined in
[TowerSums.h](TPGStage1Emulation/TowerSums.h). Its `inputs` hold
per-input intermediate values, `towers` hold per-pTT values, and `summary` holds
totals and saturation counts. In each tower, `sumReduction.value` is the final
integer, `packed` is the 4E4M code and `reconstructed` is the decoded code before
restoring `outputScale`. These are different quantities.

The previous Python-v3 arithmetic and the separate `TowerSumsFirmware` sources
have been removed. The current `emulateCE_E/H()` methods take a `tower::Config`
and return `tower::Result`; the former `(msb, targetBits)` interface is retired.
Update old callers to supply the current configuration explicitly. The
historical `TowerPreEmulTest.exe` build target now copies the same binary-input
driver executable, with the same CLI as `EmulTowerVFinTest.exe`; its old batch
source and hard-coded sector/board paths are retired.

### 4. Output files: the writers to change

| Driver | Writing code | Files produced |
| --- | --- | --- |
| Binary input | `EmulTowerVFinTest.cpp`, `main()`: `names`/`outputs` arrays, loop over `result.towers`, optional trace loops and the `metadata` stream | Four `rezultati_E_cpp*` or `rezultati_H_cpp*` representations, `run.json`, optional input/tower trace CSVs |
| EMP input | `EmulTowerPRRTest.cpp`: `main()` opens files and writes CSV headers; `record()` writes result rows; `metadata()` writes configuration | `ptt_E.csv`, `ptt_H.csv`, `energy.csv`, `run.json`, optional input/tower trace CSVs |

`--output` chooses the destination directory. Input readers do not create result
files, and the shared arithmetic only returns in-memory results. To change CSV
columns, update both the header in `main()` and its row writer. To change binary
result names or their text layout, edit the binary driver's output section.
Terminal totals in EMP mode come from `Totals::print()`, not from a separate
readback of the output files.

### 5. Adding new E/H data: choose the part that actually changes

| What is new? | What to provide or adapt |
| --- | --- |
| New energies, same binary format, map and settings | Supply a new `--input` and a distinct `--output`; use `--region E` or `--region H`. No C++ edit is needed |
| New EMP packets with the same supported PRR payload | Supply a new `--input` and `--output`; the driver handles both regions and loops over the packets |
| New channel order, channel-to-pTT assignment or fractions | Provide the matching `--map` or `--map-e` / `--map-h`; keep input indices consistent with the new data |
| New dimensions or bit windows | Provide matching parameter files and maps. Binary H uses `2*NUM_DOUBLESTREAMS_IN_H` channel rows with six words each; EMP dimensions must also match its link-pair layout |
| A different input text format | Adapt `readVFinInputsE/H()` in `TowerVFin.cpp`, or add a reader and call it from the binary driver's `main()` |
| A different EMP packet layout or ECON payload arrangement | Adapt `EmpReader::inspect()` / `packet()` in `TowerEmpReader.cpp`, preserving the output container/indexing contract and validity mask |
| A different calculation rule | Adapt `TowerSums.cpp` and `tests/test_tower_arithmetic.cpp` |
| Different output names, columns or formatting | Adapt the driver writers listed above |

For a new reader, the contract at the arithmetic boundary is E packed 5E3M
codes in `vector<uint64_t>` and H packed 5E4M codes in a rectangular
`[word][channel]` array. Use the same input indices as the map. Raw floating-point
energies need an explicit conversion/packing step before this boundary. The
current binary reader and EMP adapter use six H words per channel; a different
word arrangement requires adapting that reader/layout and its mapping together.

For example, with the supplied map/parameter dimensions and new binary vectors:

```bash
./EmulTowerVFinTest.exe --region E --input data/new_E.txt \
  --parameters tests/data/tower_vfin/parameters_3_E_vFin.vh \
  --map tests/data/tower_vfin/CE_E_dummy_20x30_241217.vh \
  --output output/new_E --trace
./EmulTowerVFinTest.exe --region H --input data/new_H.txt \
  --parameters tests/data/tower_vfin/parameters_3_H_vFin.vh \
  --map tests/data/tower_vfin/CE_H_dummy_20x30_241217.vh \
  --output output/new_H --trace
```

Use the traces to follow a chosen input through decoding and input reduction,
then a chosen pTT through the weighted sum, final reduction and encoding. The
map connects those two traces. If you change a reader, check channel/word order
as well as total energy: totals alone can hide a permutation. If you change
arithmetic, use `check-arithmetic` / `check-vfin`; for an EMP adapter change,
include `check-emp` / `check-cli`, or run the full `check` target.

## Requirements for the full frontend/test-beam setup
Currently requires about 1.5 GB of diskspace at the end of setup.

## Download and Setup
Run the setup code to download additional dependencies and setup. This setup is prepared for lxplus machines.

```
./setup.sh
```

The setup script downloads additonal dependencies and EMP submodules

## Compile and run

### Examples for EMP pattern file I/O

<!---
///This requires additional code from CMSSW and submodules:
///```
///cd EMPTools;
///source getCMSSWCode.sh;
///cd ..;
///git submodule init;
///git submodule update;
//```
--->

Compile and run the examples:
```
make TestEMP
./TestEMP.exe
```

### Test-beam data of August 2024
To process the test-beam binary files
```
make
./emul_Jul24.exe 1722698259 1722698259 1 0 1 1
```
The arguments from left to right are relay number, run number, link number, (1/0:trimming ON/OFF), density, dropLSB respectively.

### Estimation of maximum energy output of ECONT
Modify the module setup inside the code,
```cpp
  //===============================================================================================================================
  //input paramaters for testing
  //===============================================================================================================================
  uint32_t zside = 0, sector = 0, link = 0, econt = 0;
  
  //A combinatin of following three will uniquiely identfy the module type in HGCAL
  //(outlook : some modification expected for the ECONTs connected to different types of modules, which are not considered in current tests)
  //det: (0,1) = (Si,Sci)
  //selTC4: (0,1) = (HD,LD);
  //module:
  //Si:==
  //LD: Full (F/0), Top (T/1), Bottom (B/2), Left (L/3), Right (R/4), Five (5/5)
  //HD: Full (F/0), Top (T/1) aka Half Minus, Bottom (B/2) aka Chop Two, Left (L/3), Right(R/4)
  //Sci:==
  //LD: A5A6(0), B11B12(1), C5(2), D8(3), E8(4), G3(5), G5(6), G7(7), G8(8)
  //HD: K6(0), K8(1), K11(2), K12(3), J12(4)
  uint32_t det = 0, selTC4 = 1, module = 0;
  
  uint32_t multfactor = 15;//TOT mult factor other values could be 31 or 8
  uint32_t inputLSB = 1; //lsb at the input TC from ROC
  uint32_t dropLSB = 1;  //lsb at the output during the packing
  uint32_t select = 1 ;  //0 = Threshold Sum (TS), 1 = Super Trigger Cell (STC), 2 = Best Choice (BC), 3 = Repeater, 4=Autoencoder (AE).
  uint32_t stc_type = 0; // 0 = STC4B(5E+4M), 1 = STC16(5E+4M), 3 = STC4A(4E+3M)
  uint32_t nelinks = 4; //1 = BC1, 2 = BC4, 3 = BC6, 4 = BC9, 5 = BC14..... (see details https://edms.cern.ch/ui/#!master/navigator/document?P:100053490:100430098:subDocs)
  uint32_t calibration = 0xFFF; //0x400 = 0.5, 0x800 = 1.0, 0xFFF = 1.99951 (max)
  
  uint32_t maxADC = 0x3FF ; //10 bit input in TPG path
  uint32_t maxTOT = 0xFFF ; //12 bit input in TPG path
  //===============================================================================================================================
```

then edit Makefile to compile for findEMax.exe, and run as
```
./findEMax.exe
```

### Read a single ECONT event and print

After compilation run as,
```
./read_econt_Jul24.exe $relay $run $linknumber
```

The code has been tested with the files of September 2023 files. The output for a Best Choice run is shown below,

```
[idas@lxplus915 hgcal-tpg-fe]$ ./read_econt_Jul24.exe 1695829376 1695829376 1
Configuration::readEconTConfigYaml:: ECONT init config file : cfgmap/init_econt.yaml
FileReader::open()  opening file dat/Relay1695829376/Run1695829376_Link0_File0000000000.bin
RecordContinuing::print()
 RecordHeader::print()  Data = 0x33120002651469ca
  Pattern = 0x33 = valid
  State   = Continuing     = valid
  Sequencer counter = 1695836618
  Payload length =      2 eight-byte words 
  Record length   =     24 bytes 
   Payload word  = 0x0000000065144d80
   Payload word  = 0x6a55ae48ffffffff
  Run number       = 1695829376
  File number      =          0
  Number of events = 4294967295
  Number of bytes  = 1784000072
FileReader::read() closing file Run1695829376_Link0_File0000000000.bin
FileReader::read() opening file Run1695829376_Link0_File0000000001.bin
RecordHeader::print()  Data = 0x33120002651469ca
 Pattern = 0x33 = valid
 State   = Continuing     = valid
 Sequencer counter = 1695836618
 Payload length =      2 eight-byte words 
 Record length   =     24 bytes 
Event: 10, Module: 256, size: 10
TcRawData(0xfee9b0)::print(): Data = 0x167f, type = BestC,   module sum, energy =  89
TcRawData(0xfee9b2)::print(): Data = 0x0d4a, type = BestC, address = 10, energy =  53
TcRawData(0xfee9b4)::print(): Data = 0x0da0, type = BestC, address = 32, energy =  54
TcRawData(0xfee9b6)::print(): Data = 0x0c61, type = BestC, address = 33, energy =  49
TcRawData(0xfee9b8)::print(): Data = 0x0ee2, type = BestC, address = 34, energy =  59
TcRawData(0xfee9ba)::print(): Data = 0x1423, type = BestC, address = 35, energy =  80
TcRawData(0xfee9bc)::print(): Data = 0x0ee4, type = BestC, address = 36, energy =  59
TcRawData(0xfee9be)::print(): Data = 0x0e26, type = BestC, address = 38, energy =  56
TcRawData(0xfee9c0)::print(): Data = 0x0d28, type = BestC, address = 40, energy =  52
TcRawData(0xfee9c2)::print(): Data = 0x0c69, type = BestC, address = 41, energy =  49
FileReader::close() closing file dat/Relay1695829376/Run1695829376_Link0_File0000000001.bin
[idas@lxplus915 hgcal-tpg-fe]$
```

Similarly the output for a STC4A(4E+3M) run looks as
```
[idas@lxplus915 hgcal-tpg-fe]$ ./read_econt_Jul24.exe 1695733045 1695733046 1
Configuration::readEconTConfigYaml:: ECONT init config file : cfgmap/init_econt.yaml
FileReader::open()  opening file dat/Relay1695733045/Run1695733046_Link0_File0000000000.bin
RecordContinuing::print()
 RecordHeader::print()  Data = 0x331200026512f197
  Pattern = 0x33 = valid
  State   = Continuing     = valid
  Sequencer counter = 1695740311
  Payload length =      2 eight-byte words 
  Record length   =     24 bytes 
   Payload word  = 0x000000006512d536
   Payload word  = 0x6a55ae48ffffffff
  Run number       = 1695733046
  File number      =          0
  Number of events = 4294967295
  Number of bytes  = 1784000072
FileReader::read() closing file Run1695733046_Link0_File0000000000.bin
FileReader::read() opening file Run1695733046_Link0_File0000000001.bin
RecordHeader::print()  Data = 0x331200026512f197
 Pattern = 0x33 = valid
 State   = Continuing     = valid
 Sequencer counter = 1695740311
 Payload length =      2 eight-byte words 
 Record length   =     24 bytes 
Event: 10, Module: 256, size: 12
TcRawData(0xdbb9b0)::print(): Data = 0x4643, type = STC4A, address =  3, energy =  25
TcRawData(0xdbb9b2)::print(): Data = 0x4083, type = STC4A, address =  3, energy =   2
TcRawData(0xdbb9b4)::print(): Data = 0x4d02, type = STC4A, address =  2, energy =  52
TcRawData(0xdbb9b6)::print(): Data = 0x4940, type = STC4A, address =  0, energy =  37
TcRawData(0xdbb9b8)::print(): Data = 0x4903, type = STC4A, address =  3, energy =  36
TcRawData(0xdbb9ba)::print(): Data = 0x4303, type = STC4A, address =  3, energy =  12
TcRawData(0xdbb9bc)::print(): Data = 0x4f02, type = STC4A, address =  2, energy =  60
TcRawData(0xdbb9be)::print(): Data = 0x47c0, type = STC4A, address =  0, energy =  31
TcRawData(0xdbb9c0)::print(): Data = 0x4803, type = STC4A, address =  3, energy =  32
TcRawData(0xdbb9c2)::print(): Data = 0x4083, type = STC4A, address =  3, energy =   2
TcRawData(0xdbb9c4)::print(): Data = 0x5202, type = STC4A, address =  2, energy =  72
TcRawData(0xdbb9c6)::print(): Data = 0x4801, type = STC4A, address =  1, energy =  32
FileReader::close() closing file dat/Relay1695733045/Run1695733046_Link0_File0000000001.bin
[idas@lxplus915 hgcal-tpg-fe]$

```

### Testing running the TC processor on the unpacker output

After compilation, this can be run as

`./TestUnpackerTCProcInterface.exe`

The code will,
1. Generate some raw TC data (as in `GenerateEmpRxFile.cpp`). For simplicity only one BX is considered.
2. Converts the raw TC data to `UnpackerOutputStreamPair`s
3. Converts `UnpackerOutputStreamPair` objects to `HGCalTriggerCellSA` objects - these are identical to what is used in CMSSW. Some of the variables of the TC objects are not filled; the phi variable used in simulation is filled with the TC address. A module ID is assigned to each module; the TC object carries this information as well.
4. A mapping is created that defines TC/column budgets for the different module IDs (mapping based on budgets for different mod types). This, together with the `HGCalTriggerCellSA`s, is used as input to the TC processor emulator.
5. The TC processor emulator runs, orders the TCs in each module by address, and assigns a column/channel/frame combination to each TC (channel/frame always 0 for the moment). The output of the TC processor emulator is a new, ordered collection of `HGCalTriggerCellSA`s, with additional information stored in the column/channel/frame variables. The information stored in this TC collection is also printed to screen.
