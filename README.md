# FluxSynth v2.0 — Open-Source C++20 Superconducting SFQ Logic Synthesis & Physical Legalization Compiler

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![C++20: CMake](https://img.shields.io/badge/C%2B%2B20-CMake%203.20%2B-brightgreen.svg)]()
[![Formal CEC: 47/47](https://img.shields.io/badge/Formal%20CEC-47%2F47%20PASS-success.svg)]()
[![JoSIM v2.7: 1024/1024 Bits](https://img.shields.io/badge/JoSIM%20v2.7-1024%2F1024%20Bit--Exact-success.svg)]()
[![Target: IEEE TASC](https://img.shields.io/badge/Target-IEEE%20TASC-darkblue.svg)]()

**FluxSynth v2.0** is an open-source (MIT License) C++20 logic synthesis, exact network-flow retiming, tapped linear-pipeline splitter synthesis, and dual-constraint physical timing legalization compiler for gate-level-pipelined **Rapid Single-Flux-Quantum (RSFQ / ERSFQ)** superconducting integrated circuits.

## Key Capabilities

1. **SPICE-Calibrated Multi-Foundry ColdFlux PDK Models:** Exact ColdFlux RSFQlib v2.1 PTL timing, JJ count, area, and 4.2 K bias-current power models (`MIT-LL SFQ5ee`, `SIMIT Nb03P`, `AIST CRAFTS`), including physics-aware pruning of the low-margin `XNORT` cell (`clk->Q = 21.9 ps`, `t_hold = 17.5 ps`, direct `SPLIT -> XNORT` pulse attenuation) to the verified four-gate basis (`AND2T`, `OR2T`, `XORT`, `NOTT`).
2. **Native C++20 Exact Primal-Dual Min-Cost Flow Retimer:** Zero external LP/ILP solver dependencies. Solves the totally unimodular dual minimum-cost flow via Dinic blocking flows + binary-heap Dijkstra SSP + SPFA primal recovery, certifying **47/47 (100%) strong duality (`Primal == Dual`)** in `0.2 ms` to `1.75 s` within `3.8–10.3 MB` peak OS RSS.
3. **Dual-Engine Algebraic Portfolio + Tapped Linear-Pipeline Splitters:** Combines Yosys/ABC depth-oriented AIG rewriting with compiled EPFL `mockturtle` XAG rewriting under exact post-legalization core JJ selection, paired with tapped linear-pipeline splitter trees along shared DFF chains.
4. **Iterative Dual-Constraint Physical Timing Legalizer:** Enforces both a configurable setup fan-out ceiling ($F_{\mathrm{cap}} \in \{2, 4, 8\}$ via clocked `BUF_DFF` insertion) and a zero-cycle hold/interface floor (via unclocked `JTLT` buffers), lifting worst-case frequency from `11.4` to `23.4 GHz` (`30.2 GHz` at $F_{\mathrm{cap}}=2$) with zero remaining hold violations.
5. **100% Formal CEC & Authentic JoSIM v2.7 SPICE Sign-Off:** Exports formal combinational equivalence Verilog (`--cec-verilog`, `47/47` verified via Yosys-ABC `cec` / SAT miter `fraig; dprove`) and matched-PTL JoSIM `.cir` decks (`1,024/1,024` verified output bits across 7 circuits and 3 foundry PDKs at `0.9997–1.0000 Phi_0`).

---

## Headline Benchmark Summary (47 Formally Verified Circuits)

| Cohort | Modules (CEC / Dual) | Bal. DFFs (ASAP $\to$ PBMap $\to$ Flow $\to$ Legal) | Core JJs (ASAP $\to$ PBMap $\to$ Flow $\to$ Legal) | Worst $f_{\max}$ | Hold Viols Rem. |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **ISCAS-85 (11)** | 11/11 / 11/11 | 37,176 $\to$ 20,790 $\to$ **12,169** $\to$ **14,662** | 493,998 $\to$ 330,138 $\to$ **253,680** $\to$ **278,856** | 11.4 $\to$ **23.4 GHz** | **0** |
| **SCE Arithmetic (10)** | 10/10 / 10/10 | 21,532 $\to$ 9,904 $\to$ **8,750** $\to$ **8,964** | 294,948 $\to$ 178,668 $\to$ **165,424** $\to$ **167,606** | 12.7 $\to$ **23.4 GHz** | **0** |
| **SCE + ISCAS-85 (21)** | 21/21 / 21/21 | 58,708 $\to$ 30,694 $\to$ **20,919** $\to$ **23,626** | 788,946 $\to$ 508,806 $\to$ **419,104** $\to$ **446,462** | 11.4 $\to$ **23.4 GHz** | **0** |
| **CORE Comb. RTL (26)** | 26/26 / 26/26 | 80,193 $\to$ 41,581 $\to$ **22,176** $\to$ **24,266** | 1,026,790 $\to$ 640,670 $\to$ **456,314** $\to$ **477,688** | 12.3 $\to$ **23.4 GHz** | **0** |
| **All Verified (47)** | **47/47 / 47/47** | 138,901 $\to$ 72,275 $\to$ **43,095 (-69.0%)** $\to$ **47,892 (-65.5%)** | 1,815,736 $\to$ 1,149,476 $\to$ **875,418 (-51.8%)** $\to$ **924,150 (-49.1%)** | 11.4 $\to$ **23.4 GHz** | **0** |

---

## Quick Start: Build from Source & Run Tests

```bash
# 1. Configure and build C++20 engine (requires CMake >= 3.20, GCC >= 10 / Clang >= 13 / MSVC 2022)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

# 2. Run C++20 verification unit test suite (6/6 tests)
ctest --test-dir build --output-on-failure

# 3. Synthesize and legalize a Yosys JSON circuit into JoSIM SPICE & formal CEC Verilog
./build/fluxsynth-cli -i circuits/c17.json -o out_c17.cir \
    --algo legal --pdk mitll_sfq5ee --fcap 4 --tclk 40.0 \
    --vectors 32 --cell-inc circuits/mitll_sfq5ee_cells.inc \
    --cec-verilog out_c17_cec.v --stats-json out_c17_stats.json

# Or run the one-click sample build & verification script:
./run_samples.sh
```

## CLI Reference

```text
Usage: fluxsynth-cli -i <input.json|.v> [-o <output.cir|.v>] [options]

Options:
  --algo <mode>         asap | linsplit | flow | legal (default: legal)
  --pdk <name>          mitll_sfq5ee (default) | simit_nb | aist_crafts
  --fcap <int>          Local fan-out setup ceiling F_cap (default: 4; use 2 for >=25 GHz)
  --no-hold-fix         Disable zero-cycle JTLT hold/interface buffering (ablation mode)
  --tclk <ps>           Clock period in picoseconds (default: 50.0 = 20 GHz)
  --vectors <int>       Number of auto-generated SPICE verification vectors (default: 8)
  --vectors-json <file> Export golden stimulus/output truth table JSON for JoSIM audit
  --cec-verilog <file>  Export combinational Verilog for formal Yosys-ABC CEC
  --stats-json <file>   Export complete JSON metrics (gates, DFFs, JJs, power, STA, duality)
  --cell-inc <path>     Path to ColdFlux SPICE cell library include file
```

## Repository Layout

```text
fluxsynth/
├── CMakeLists.txt               # Standalone C++20 CMake build & CTest configuration
├── include/fluxsynth/           # Public C++20 headers (CircuitGraph, ExactFlowRetimer, PhysicalLegalizer, PDK, Exporters)
├── src/                         # Native C++20 implementation + EPFL mockturtle XAG front-end source
├── tests/test_fluxsynth.cpp     # 6-test C++20 unit test suite (PDK, strong duality, F_cap, hold JTLT, CEC, SPICE)
├── scripts/
│   ├── run_benchmarks_v2.py     # 47-benchmark formal CEC, portfolio, and F_cap Pareto runner
│   └── verify_spice_v2.py       # Authentic JoSIM v2.7 RTL-to-SPICE sign-off, bias margin & PVT suite
├── circuits/                    # ColdFlux RSFQlib v2.1 cells + sample JSON/Verilog/SPICE decks
├── docs/figures/                # Publication-grade IEEE vector figures (PDF, SVG, PNG)
├── benchmark_results_v2.json    # Complete 47-benchmark single-source-of-truth results
├── spice_verification_v2.json   # Complete JoSIM v2.7 functional, bias margin & PVT sign-off log
├── run_samples.sh / .bat        # One-click build, test, and sample synthesis scripts
└── LICENSE                      # MIT License
```

## Citation

If you use FluxSynth in your research, please cite:

> Y. Hou and Y. Li, "FluxSynth: Exact Network-Flow Retiming, Algebraic Rewriting, and Dual-Constraint Physical Legalization for Single-Flux-Quantum Logic Synthesis," *IEEE Transactions on Applied Superconductivity*, submitted, 2026.

## License

Released under the [MIT License](LICENSE).
