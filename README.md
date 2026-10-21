# FluxSynth™: Majority-Logic Optimization, Path-Balancing Synthesis & Clock Scheduling for Superconducting Circuits

[![Status: Planning & WIP](https://img.shields.io/badge/Status-Planning%20%26%20WIP-blue.svg)]()
[![Suite: FluxEDA](https://img.shields.io/badge/Suite-FluxEDA-indigo.svg)](../)
[![Target: ACM DAC / IEEE TCAD](https://img.shields.io/badge/Target-ACM%20DAC%20%2F%20IEEE%20TCAD-darkgreen.svg)]()
[![Paradigm: Majority-Inverter Graph & MILP](https://img.shields.io/badge/Paradigm-MIG%20%2B%20MILP%20Balancing-orange.svg)]()

`FluxSynth` is the front-end logic synthesis, technology mapping, and path-balancing compiler of the **`FluxEDA™`** suite. It transforms behavioral RTL (Verilog / SystemVerilog) into gate-level pipelined, fanout-balanced, and race-free superconducting netlists for Rapid Single Flux Quantum (RSFQ), Energy-Efficient RSFQ (ERSFQ), and Adiabatic Quantum Flux Parametron (AQFP) technologies.

> 📋 **Comprehensive Engineering Roadmap:** See [`PLAN.md`](PLAN.md) for detailed prior-art analysis, open-source status, benchmarking methodology against ISCAS'85 / MCNC corpora, and the 20-week execution plan.

---

## The Superconducting Synthesis Bottlenecks It Solves

Classical logic synthesizers (Synopsys Design Compiler, Yosys) assume CMOS voltage-level logic with arbitrary fan-out and unclocked combinational clouds. Direct synthesis for superconducting circuits fails due to three fundamental physics constraints:

1. **The Fan-Out = 1 Limit:** Superconducting pulses cannot branch on passive wire splits. Every fan-out branch requires an active **Splitter cell** ($2\text{--}4\text{ JJs}$), introducing gate delays and picosecond jitter accumulation.
2. **Gate-Level Pipelining (GLP) & DFF Explosion:** Because every logic gate stores quantum state, all reconvergent paths must arrive at the exact same clock cycle. Naive buffer insertion causes a **$300\%\text{--}500\%$ area overhead** in path-balancing DFFs.
3. **Majority-Logic Native Mapping:** While CMOS is natively NAND/NOR-based, SFQ and AQFP cells natively compute **Majority functions** ($\text{MAJ3}(A, B, C) = AB + BC + AC$). Synthesizing majority gates with traditional AIGs results in massive gate inflation.

---

## Core Algorithmic Architecture

```text
  Behavioral Verilog (e.g. RISC-V ALU, Crypto, Adder)
                         │
                         ▼
  ┌─────────────────────────────────────────────────────────┐
  │ 1. Majority-Inverter Graph (MIG) Rewriting Engine       │
  │    • Axiomatic Boolean rewriting (associativity, medians│
  │    • Eliminates inversion cost via polarity absorption  │
  └──────────────────────────────┬──────────────────────────┘
                                 │
                                 ▼
  ┌─────────────────────────────────────────────────────────┐
  │ 2. PBMap Technology Mapping & Cut Matching              │
  │    • Joint logic decomposition & DFF insertion          │
  │    • Cut enumeration with fanout-aware cost metric      │
  └──────────────────────────────┬──────────────────────────┘
                                 │
                                 ▼
  ┌─────────────────────────────────────────────────────────┐
  │ 3. Mixed-Integer Linear Programming (MILP) Balancer     │
  │    • Minimal DFF buffer placement on reconvergent paths │
  │    • Leiserson-Saxe retiming & Clock-Follow-Data (CFD)  │
  └──────────────────────────────┬──────────────────────────┘
                                 │
                                 ▼
  ┌─────────────────────────────────────────────────────────┐
  │ 4. AQFP 4-Phase AC Clock Scheduler                      │
  │    • 90-degree phase assignments (Phase 0, 1, 2, 3)     │
  │    • Automated reverse-polarity NOT gate absorption     │
  └──────────────────────────────┬──────────────────────────┘
                                 │
                                 ▼
  Gate-Level Pipelined Structural Netlist (Ready for FluxSTA & FluxRoute)
```

---

## Master Benchmark Baselines

Evaluated against the **EPFL SCE-benchmarks** (21 ISCAS circuits + 18 MCNC circuits) and ColdFlux cell libraries:
* **ISCAS Benchmarks:** `c17`, `c432`, `c499`, `c880`, `c1355`, `c1908`, `c3540`, `c5315`, `c6288`, `c7552`.
* **Arithmetic Benchmarks:** `adder1`, `adder8`, `alu32`, `hyp`, `sqrt`, `multiplier`.

---

## Synthesis Engines & Algorithms

`FluxSynth` provides a unified CLI supporting 5 primary superconducting synthesis paradigms:

| Option | Algorithm | Key Publication | Strategy |
| :--- | :--- | :--- | :--- |
| `--algo pbmap` | **PBMap Engine** | *IEEE TASC* 2019 | $K$-feasible cut enumeration with dynamic programming path-balancing cost metric |
| `--algo coldfux` | **ColdFlux / SFQmap** | *IEEE TASC* 2023 | Gate-Level Pipelining (GLP) topological equalization with DFF chains |
| `--algo bdd` | **BDD-to-SFQ Mapper** | *IEEE TASC* 2001 | ROBDD Shannon decomposition to asynchronous 1-to-2 pulse switch cells (**0 DFFs**) |
| `--algo dsfq` | **Wave-Pipelined DSFQ** | *IEEE TASC* 2022 | Clockless Dynamic SFQ slack auditing against gate retention window $\tau_{\text{retention}}$ |
| `--algo mig` | **MIG / AQFP Flow** | *IWLS / DAC* 2022 | $\text{MAJ3}(A, B, C)$ majority rewriting, polarity absorption & 4-phase AC excitation scheduling |

---

## CLI Usage

```bash
# Synthesize an ISCAS'85 benchmark using PBMap (K-feasible cut path balancing)
fluxsynth-cli -i ../../projects/iscas85/verilog/c17.v -o c17_pbmap.cir --algo pbmap --pdk mitll_sfq5ee

# Synthesize using asynchronous BDD pulse-switch logic (zero GLP clock DFFs)
fluxsynth-cli -i ../../projects/iscas85/verilog/c17.v -o c17_bdd.cir --algo bdd

# Synthesize using Wave-Pipelined DSFQ (retention-window audited slack)
fluxsynth-cli -i ../../projects/iscas85/verilog/c17.v -o c17_dsfq.cir --algo dsfq

# Synthesize for AQFP with Majority-Inverter Graph rewriting and 4-phase AC clocking
fluxsynth-cli -i ../../projects/iscas85/verilog/c17.v -o c17_mig.cir --algo mig

# Synthesize a parameterized Brent-Kung adder from projects/core
fluxsynth-cli -i ../../projects/core/arithmetic/adder/configurable_brent_kung_adder.v -o bk4.cir --width 4
```

---

## Precompiled Binary Distribution & Quick Start

This official release repository distributes **precompiled standalone binaries only** (`bin/fluxsynth-cli.exe` and `test_fluxsynth.exe`). All C++ source code is retained in the academic lab repository [`Single-Flux-Quantum/fluxsynth-lab`](https://github.com/Single-Flux-Quantum/fluxsynth-lab).

### 1. Run Automated Sample Demonstrations
Execute the included batch script to run all 5 synthesis algorithms on the sample circuits:
```powershell
.\run_samples.bat
```

### 2. Run Direct CLI Synthesis
```powershell
# Synthesize an ISCAS'85 benchmark using PBMap (K-feasible cut path balancing)
.\bin\fluxsynth-cli.exe -i circuits\c17.v -o c17_pbmap.cir --algo pbmap

# Synthesize using asynchronous BDD pulse-switch logic (zero GLP clock DFFs)
.\bin\fluxsynth-cli.exe -i circuits\c17.v -o c17_bdd.cir --algo bdd

# Synthesize using Wave-Pipelined DSFQ (retention-window audited slack)
.\bin\fluxsynth-cli.exe -i circuits\c17.v -o c17_dsfq.cir --algo dsfq

# Synthesize for AQFP with Majority-Inverter Graph rewriting and 4-phase AC clocking
.\bin\fluxsynth-cli.exe -i circuits\c17.v -o c17_mig.cir --algo mig
```

### 3. Run Built-In Self-Test Suite
```powershell
.\bin\test_fluxsynth.exe
```

