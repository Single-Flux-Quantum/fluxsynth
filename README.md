# FluxSynth Binary & Benchmark Distribution (`v0.4.0`)

[![Platform: Windows / Linux](https://img.shields.io/badge/Platform-Windows%20%7C%20Linux-blue.svg)]()
[![Distribution: Standalone Binary Release](https://img.shields.io/badge/Distribution-Precompiled%20Binary%20Only-darkgreen.svg)]()
[![Target: IEEE TASC](https://img.shields.io/badge/Target-IEEE%20TASC-darkgreen.svg)]()

`FluxSynth` is a multi-paradigm C++20 logic synthesis, technology mapping, and path-balancing compiler for superconducting digital electronics (**RSFQ**, **ERSFQ**, **DSFQ**, **BDD**, and **AQFP**). It transforms behavioral and structural Verilog RTL into fan-out-legalized ($F_{\text{out}} = 1$), gate-level pipelined or asynchronous superconducting netlists for **JoSIM** SPICE simulation.

> [!NOTE]
> **Binary-Only Public Distribution:** This repository distributes **precompiled standalone binaries, cell libraries, sample circuits, and benchmark reports only**. The C++20 source code remains private in the internal lab repository (`Single-Flux-Quantum/fluxsynth-lab`).

---

## 1. Repository Structure

```text
fluxsynth/
├── bin/
│   ├── fluxsynth-cli.exe           # Precompiled standalone synthesis CLI (Windows x64)
│   ├── test_fluxsynth.exe          # Precompiled 13-test verification binary (Windows x64)
│   ├── fluxsynth-cli               # Precompiled standalone synthesis CLI (Linux x86_64)
│   └── test_fluxsynth              # Precompiled 13-test verification binary (Linux x86_64)
├── circuits/                       # Sample Verilog & synthesized MIT-LL SFQ5ee SPICE decks
│   ├── c17.v                       # ISCAS'85 c17 Verilog benchmark
│   ├── c17_mitll.cir               # Synthesized c17 SPICE netlist
│   ├── adder1_mitll.cir            # 1-bit full adder SPICE netlist
│   ├── c432_mitll.cir              # Synthesized ISCAS'85 c432 SPICE netlist
│   ├── mitll_sfq5ee_cells.inc      # MIT-LL SFQ5ee standard cell SPICE definitions
│   └── README.md                   # Sample circuit descriptions
├── docs/
│   ├── REPORT.md                   # Complete ISCAS'85 (11) & CORE (137) benchmark report
│   └── figures/                    # Benchmark comparison plots (PNG & SVG)
├── mitll_sfq5ee_cells.inc          # Top-level copy of MIT-LL SFQ5ee cell definitions
├── run_samples.bat                 # 1-click sample synthesis & test script (Windows)
├── run_samples.sh                  # 1-click sample synthesis & test script (Linux)
├── LICENSE                         # License notice
└── README.md                       # This distribution manual
```

---

## 2. Quick Start: Running Verification & Sample Synthesis

### Run the 13-Test Verification Suite
Windows:
```powershell
.\bin\test_fluxsynth.exe
```
Linux:
```bash
./bin/test_fluxsynth
```
Verifies all 13 built-in checks: multi-PDK libraries, `CircuitGraph`/CSR export, $F_{\text{out}}=1$ splitter trees, GLP path balancing, behavioral Verilog parsing, PBMap $K$-feasible cut enumeration, DSFQ retention-window slack balancing, BDD asynchronous pulse-switch mapping, MIG/AQFP 4-phase AC scheduling, 4-bit Brent-Kung adder synthesis (`283` JJs), DFF sharing across splitters, compound macrocell matching (`AO21`, `AOI21`, `XNOR2`), and timing-driven asymmetric Huffman splitter trees.

### Run Automated Sample Demonstrations (`c17`)
Windows:
```powershell
.\run_samples.bat
```
Linux:
```bash
./run_samples.sh
```
Synthesizes `circuits/c17.v` across `pbmap`, `bdd`, `dsfq`, and `mig`, exporting executable JoSIM netlists (`c17_pbmap.cir`, `c17_bdd.cir`, `c17_dsfq.cir`, `c17_mig.cir`) and running the 13-test suite. Expected `c17` outputs under `mitll_sfq5ee`:

| Algorithm | Logic Gates | Splitters | Balancing DFFs | Depth (cyc) | Total JJs | Area ($\mu\text{m}^2$) |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| `pbmap` | 12 | 3 | 6 | 6 | 240 | 27,300.0 |
| `bdd` | 12 | 3 | 0 | 6 | 48 | 9,300.0 |
| `dsfq` | 12 | 3 | 0 | 6 | 210 | 24,150.0 |
| `mig` | 12 | 10 | 10 | 5 | 188 | 33,600.0 |

---

## 3. Standalone CLI Usage & Options

```text
Usage: fluxsynth-cli -i <input.v> -o <output_file> [options]

Options:
  -i, --input <file>     Input Verilog file (.v)
  -o, --output <file>    Output file (.cir or .v)
  --algo <name>          Synthesis Algorithm:
                           pbmap     - USC PBMap Cut-Balancing Technology Mapping
                           coldfux   - ColdFlux / SFQmap GLP Synchronous Flow (default)
                           bdd       - Yokohama Asynchronous ROBDD Switch Flow
                           dsfq      - Wave-Pipelined Dynamic SFQ Slack Flow
                           mig       - EPFL Majority-Inverter & 4-Phase AC AQFP
                           cmos      - Standard Unpipelined Semiconductor CMOS Baseline
  --pdk <name>           Target PDK: mitll_sfq5ee (default), aist_crafts, simit_nb
  --retention <ps>       DSFQ gate input retention time (default: 15.0 ps)
  -w, --width <val>      Set parameter DATA_WIDTH (default: 8)
  --stats                Print detailed circuit and pipeline statistics
  -h, --help             Display this help message
```

### Example Commands
```powershell
# Synthesize ISCAS'85 c17 with PBMap (K-feasible cut path balancing)
.\bin\fluxsynth-cli.exe -i circuits\c17.v -o c17_pbmap.cir --algo pbmap --pdk mitll_sfq5ee

# Synthesize with asynchronous BDD pulse-switch logic (0 GLP clock DFFs)
.\bin\fluxsynth-cli.exe -i circuits\c17.v -o c17_bdd.cir --algo bdd

# Synthesize with Wave-Pipelined DSFQ (retention-window audited slack, 15 ps)
.\bin\fluxsynth-cli.exe -i circuits\c17.v -o c17_dsfq.cir --algo dsfq --retention 15.0

# Synthesize for AQFP with Majority-Inverter Graph rewriting and 4-phase AC clocking
.\bin\fluxsynth-cli.exe -i circuits\c17.v -o c17_mig.cir --algo mig
```

---

## 4. Synthesis Paradigms & Benchmark Scope

`FluxSynth` supports five superconducting synthesis paradigms within one unified C++20 binary:

| CLI Flag | Paradigm | Strategy |
| :--- | :--- | :--- |
| `--algo pbmap` | **PBMap** | $K$-feasible cut enumeration with dynamic-programming arrival-skew penalty, iterative backward retiming, DFF sharing across splitters, and asymmetric Huffman splitter trees |
| `--algo coldfux` | **ColdFlux / SFQmap GLP** | ASAP topological levelization with linear path-balancing DFF chains |
| `--algo bdd` | **BDD-to-SFQ** | ROBDD Shannon decomposition to asynchronous 1-to-2 pulse-switch cells (**0 clock DFFs**) |
| `--algo dsfq` | **Wave-Pipelined DSFQ** | Clockless Dynamic SFQ slack auditing against gate retention window $\tau_{\text{retention}}$ |
| `--algo mig` | **MIG / AQFP** | $\text{MAJ3}(A, B, C)$ rewriting, polarity absorption, and 4-phase AC excitation scheduling |

Full empirical results across all **11 ISCAS'85 combinational benchmarks** (`c17` through `c7552`) and **137/137 CORE synthesizable Verilog RTL IP modules** (plus `mitll_sfq5ee`, `aist_crafts`, and `simit_nb` PDK evaluations) are documented in [docs/REPORT.md](docs/REPORT.md) and plotted in [docs/figures/](docs/figures/).
