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

## Planned CLI Usage

```bash
# Run full synthesis flow from behavioral Verilog to balanced AQFP netlist
fluxsynth -i alu.v -o alu_synth.v --target aqfp --pdk mitll_sfq5ee --balance milp

# Run MIG logic optimization and export statistics
fluxsynth --opt mig --stats -i c432.v
```
