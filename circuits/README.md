# Demonstration Circuit 3: Optimal Pipelined ISCAS-85 c432 Benchmark & 32-bit Priority Encoder

[![Circuit: ISCAS c432 & Priority Encoder](https://img.shields.io/badge/Circuit-c432%20%2B%2032b%20Encoder-indigo.svg)]()
[![Method: PBMap + MILP](https://img.shields.io/badge/Method-PBMap%20%2B%20MILP-10b981.svg)]()
[![Metric: Zero Race Hazards](https://img.shields.io/badge/Race%20Hazards-0-brightgreen.svg)]()

This directory contains the paired demonstration circuit for **`FluxSynth`** (Tool 3).

## Circuit Overview
1. **Pipelined ISCAS-85 c432 Benchmark (27-channel interrupt controller):**
   - Synthesized from behavioral Verilog into Majority-Inverter Graph (MIG) representation.
   - Decomposed and path-balanced using PBMap fanout-aware cut matching.
   - Minimal DFF insertion verified via Mixed-Integer Linear Programming (MILP) balancing.
2. **32-Bit Cryogenic Priority Encoder:**
   - Deeply pipelined GLP architecture for ultra-high-speed event handling ($> 40\text{ GHz}$).
   - Balances all 32 reconvergent data paths with minimal buffer overhead.
