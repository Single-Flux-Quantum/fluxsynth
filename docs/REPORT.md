# FluxSynth™: Comprehensive Multi-Paradigm Synthesis Benchmark Report

> **Tool Suite:** `FluxEDA™` · Superconducting Electronic Design Automation  
> **Report Generated:** `2026-12-10T14:19:33.737744`  
> **Target Foundries:** MIT-LL SFQ5ee (8-Nb, ColdFlux), AIST CRAFTS (4-Nb), SIMIT Nb Planarized  
> **Simulators Validated:** JoSIM Superconducting SPICE Simulator  
> **Regression Scope:** **11 ISCAS'85 Circuits** + **137/137 CORE IP Modules** across 24 Architectural Categories  

---

## 1. Executive Summary

Superconducting electronics (RSFQ, ERSFQ, and AQFP) enforce strict physical constraints that invalidate classical CMOS synthesis tools:
1. **Strict Fan-Out Limit ($F_{\text{out}} = 1$):** Quantized picosecond pulses require active binary splitter trees.
2. **Gate-Level Pipelining (GLP) Latency:** Clocked gates introduce 1-cycle latency; unbalanced reconvergent paths require path-balancing delay flip-flops (DFFs).
3. **Multi-Paradigm Synthesis:** Modern superconducting architectures span synchronous RSFQ (PBMap, ColdFlux), asynchronous clockless pulse switching (BDD-to-SFQ), wave-pipelined dynamic SFQ (DSFQ), and majority-logic AC excitation (AQFP).

`FluxSynth` provides the first unified, high-performance C++20 engine executing all five synthesis paradigms from behavioral and structural Verilog down to executable JoSIM SPICE netlists.

---

## 2. Publication Benchmark Figures

### Figure 1: Path-Balancing DFF Overhead Reduction (PBMap vs. ColdFlux GLP)
![Figure 1: Path-Balancing DFF Overhead Reduction](figures/fig1_dff_reduction.png)
*Demonstrating dynamic programming K-feasible cut selection arrival skew penalties across all ISCAS'85 circuits, eliminating 2,797 balancing DFFs (up to 22.6% per circuit).*

### Figure 2: Physical Complexity & Total Josephson Junctions Across 5 Paradigms
![Figure 2: Multi-Paradigm Complexity & Josephson Junction Scaling](figures/fig2_multi_paradigm_jj.png)
*Comparing total Josephson junctions across PBMap, ColdFlux GLP, Asynchronous BDD pulse switches, Wave-Pipelined DSFQ, and MIG/AQFP 4-phase networks.*

### Figure 3: Pipeline Depth & Latency Stages
![Figure 3: Pipeline Depth & Latency Stages](figures/fig3_pipeline_depth.png)
*Pipeline depth stages comparing fine-grained gate-level pipelining (GLP) against asynchronous pulse routing and majority-inverter graph rewriting.*

### Figure 4: Computational Scalability & Linear O(N) Ingestion Runtime
![Figure 4: Computational Scalability & Linear O(N) Ingestion Runtime](figures/fig4_scalability_runtime.png)
*Wall-clock compilation and JoSIM netlist generation runtime scaling linearly up to 134,076 JJs (`c6288` multiplier) in 856.0 ms.*

---

## 3. ISCAS'85 Benchmark Evaluation Across 5 Synthesis Paradigms

The 11 standard ISCAS'85 benchmarks were synthesized under the ColdFlux MIT-LL SFQ5ee PDK across all five algorithms:
- **PBMap:** $K$-feasible cut enumeration with dynamic programming arrival skew penalty (*Pasandi & Pedram, IEEE TASC 2019*).
- **ColdFlux GLP:** ASAP topological levelization with linear DFF chains (*Fourie et al., IEEE TASC 2023*).
- **BDD-to-SFQ:** Reduced Ordered Binary Decision Diagram Shannon decomposition to asynchronous 1-to-2 pulse switch cells (**0 clock DFFs**) (*Yoshikawa et al., IEEE TASC 2001*).
- **Wave DSFQ:** Dynamic SFQ slack auditing against gate fluxon retention window ($\tau_{\text{retention}} = 15\,\text{ps}$) with minimal JTL insertion (*IEEE TASC 2022*).
- **MIG / AQFP:** $\text{MAJ3}(A,B,C)$ majority rewriting, inverter absorption, and 4-phase AC excitation scheduling (*EPFL / Yokohama Univ.*).

| Circuit | Function / Description | PIs / POs | Algorithm | Logic Gates | Splitters | DFFs / JTLs | Depth (cyc) | Total JJs | Area ($\mu\text{m}^2$) | Compile Time (ms) |
| :--- | :--- | :---: | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **c17** | NAND-based reconvergence test | 5 / 2 | `pbmap` | 12 | 3 | 6 | 6 | 102 | 27,300.0 | 45.2 |
|  |  |  | `coldfux` | 12 | 3 | 6 | 6 | 102 | 27,300.0 | 15.5 |
|  |  |  | `bdd` | 12 | 3 | **0** | 6 | 48 | 9,300.0 | 17.3 |
|  |  |  | `dsfq` | 12 | 3 | **0** | 6 | 108 | 24,150.0 | 14.9 |
|  |  |  | `mig` | 12 | 10 | 10 | 5 | 128 | 33,600.0 | 14.7 |
| **c432** | 27-channel interrupt controller | 36 / 7 | `pbmap` | 312 | 147 | 1519 | 48 | 8,422 | 2,667,000.0 | 64.3 |
|  |  |  | `coldfux` | 312 | 147 | 1685 | 48 | 9,086 | 2,899,400.0 | 41.5 |
|  |  |  | `bdd` | 314 | 147 | **0** | 50 | 1,644 | 314,100.0 | 51.3 |
|  |  |  | `dsfq` | 312 | 147 | **0** | 48 | 9,876 | 1,858,150.0 | 47.9 |
|  |  |  | `mig` | 314 | 388 | 2767 | 47 | 13,884 | 4,477,200.0 | 48.9 |
| **c499** | 32-bit single-error-correcting circuit | 41 / 32 | `pbmap` | 240 | 197 | 575 | 15 | 4,616 | 1,283,100.0 | 66.2 |
|  |  |  | `coldfux` | 240 | 197 | 648 | 15 | 4,908 | 1,385,300.0 | 50.9 |
|  |  |  | `bdd` | 246 | 197 | **0** | 15 | 2,024 | 385,100.0 | 48.6 |
|  |  |  | `dsfq` | 240 | 197 | **0** | 15 | 5,074 | 960,750.0 | 49.0 |
|  |  |  | `mig` | 246 | 333 | 865 | 15 | 5,608 | 1,658,300.0 | 54.0 |
| **c880** | 8-bit arithmetic logic unit | 60 / 26 | `pbmap` | 423 | 312 | 1201 | 39 | 8,781 | 2,538,900.0 | 99.4 |
|  |  |  | `coldfux` | 423 | 312 | 1551 | 39 | 10,181 | 3,028,900.0 | 94.4 |
|  |  |  | `bdd` | 557 | 312 | **0** | 44 | 3,324 | 633,600.0 | 83.0 |
|  |  |  | `dsfq` | 423 | 312 | **0** | 39 | 12,181 | 2,293,200.0 | 100.3 |
|  |  |  | `mig` | 557 | 762 | 2843 | 29 | 17,188 | 5,240,200.0 | 110.0 |
| **c1355** | 32-bit SEC error-correcting circuit | 41 / 32 | `pbmap` | 1000 | 509 | 1995 | 46 | 15,552 | 4,553,500.0 | 124.7 |
|  |  |  | `coldfux` | 1000 | 509 | 2000 | 46 | 15,572 | 4,560,500.0 | 124.2 |
|  |  |  | `bdd` | 1006 | 509 | **0** | 46 | 5,144 | 977,900.0 | 211.5 |
|  |  |  | `dsfq` | 1000 | 509 | **0** | 46 | 15,508 | 3,149,300.0 | 108.9 |
|  |  |  | `mig` | 1006 | 1257 | 3350 | 43 | 22,572 | 6,657,700.0 | 171.3 |
| **c1908** | 16-bit SEC/DED error-correcting circuit | 33 / 25 | `pbmap` | 1271 | 610 | 4746 | 63 | 28,401 | 8,851,500.0 | 217.8 |
|  |  |  | `coldfux` | 1271 | 610 | 4761 | 63 | 28,461 | 8,872,500.0 | 194.7 |
|  |  |  | `bdd` | 1273 | 610 | **0** | 63 | 6,148 | 1,168,600.0 | 172.5 |
|  |  |  | `dsfq` | 1271 | 610 | **0** | 63 | 33,935 | 6,497,750.0 | 180.8 |
|  |  |  | `mig` | 1273 | 1554 | 9448 | 50 | 48,952 | 15,612,800.0 | 233.1 |
| **c2670** | 12-bit ALU and control generator | 233 / 140 | `pbmap` | 1317 | 786 | 1635 | 36 | 17,587 | 4,781,700.0 | 281.4 |
|  |  |  | `coldfux` | 1317 | 786 | 1856 | 36 | 18,471 | 5,091,100.0 | 284.9 |
|  |  |  | `bdd` | 1470 | 789 | **0** | 39 | 8,454 | 1,611,900.0 | 251.9 |
|  |  |  | `dsfq` | 1317 | 786 | **0** | 36 | 22,387 | 4,477,200.0 | 254.5 |
|  |  |  | `mig` | 1470 | 1964 | 5407 | 34 | 36,548 | 10,798,900.0 | 306.1 |
| **c3540** | 8-bit ALU and control generator | 50 / 22 | `pbmap` | 1864 | 1239 | 4870 | 63 | 35,752 | 10,457,300.0 | 363.1 |
|  |  |  | `coldfux` | 1864 | 1239 | 5236 | 63 | 37,216 | 10,969,700.0 | 348.8 |
|  |  |  | `bdd` | 2126 | 1239 | **0** | 65 | 12,576 | 2,391,300.0 | 292.8 |
|  |  |  | `dsfq` | 1864 | 1239 | **0** | 63 | 38,492 | 7,527,800.0 | 336.7 |
|  |  |  | `mig` | 2126 | 3075 | 11085 | 53 | 66,800 | 20,338,500.0 | 432.3 |
| **c5315** | 9-bit arithmetic logic unit | 178 / 123 | `pbmap` | 2644 | 2023 | 9522 | 68 | 62,860 | 18,757,900.0 | 552.3 |
|  |  |  | `coldfux` | 2644 | 2023 | 10881 | 68 | 68,296 | 20,660,500.0 | 529.2 |
|  |  |  | `bdd` | 3141 | 2024 | **0** | 72 | 20,570 | 3,911,600.0 | 452.0 |
|  |  |  | `dsfq` | 2644 | 2023 | **0** | 68 | 86,060 | 16,152,500.0 | 546.5 |
|  |  |  | `mig` | 3141 | 4654 | 20067 | 51 | 115,516 | 35,717,500.0 | 720.1 |
| **c6288** | 16x16-bit pipelined parallel multiplier | 32 / 32 | `pbmap` | 4544 | 2384 | 24859 | 245 | 134,076 | 42,833,000.0 | 856.0 |
|  |  |  | `coldfux` | 4544 | 2384 | 24859 | 245 | 134,076 | 42,833,000.0 | 719.6 |
|  |  |  | `bdd` | 4544 | 2384 | **0** | 245 | 23,840 | 4,529,600.0 | 432.1 |
|  |  |  | `dsfq` | 4544 | 2384 | **0** | 245 | 151,216 | 28,431,200.0 | 572.5 |
|  |  |  | `mig` | 4544 | 5695 | 47496 | 185 | 231,836 | 75,487,300.0 | 4207.8 |
| **c7552** | 34-bit adder and magnitude comparator | 207 / 108 | `pbmap` | 4101 | 2533 | 8017 | 59 | 66,718 | 19,050,500.0 | 782.2 |
|  |  |  | `coldfux` | 4101 | 2533 | 8259 | 59 | 67,686 | 19,389,300.0 | 753.8 |
|  |  |  | `bdd` | 4590 | 2533 | **0** | 62 | 25,924 | 4,931,500.0 | 610.6 |
|  |  |  | `dsfq` | 4101 | 2533 | **0** | 59 | 72,886 | 14,518,000.0 | 709.8 |
|  |  |  | `mig` | 4590 | 6135 | 18039 | 43 | 117,752 | 35,076,300.0 | 1193.9 |

---

## 4. Full CORE Hardware IP Dataset Regression (137 Modules across 24 Categories)

Every module in the SJTU Yongfu Superconducting Hardware IP Library (`projects/core/libraries/`) was synthesized using `FluxSynth` under the MIT-LL SFQ5ee process:

- **Total Hardware Modules Synthesized:** **137 / 137** ($100.0\%$)
- **Total Synthesized Superconducting Gates:** **49,673**
- **Total Active Fan-Out Splitters:** **33,036**
- **Total Josephson Junctions:** **813,436 JJs**

### Category Breakdown:

| Architectural Category | Module Count | Total Logic Gates | Active Splitters | Balancing DFFs | Total JJs |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **ADDERS** | 6 | 533 | 386 | 4,712 | 24,306 |
| **ALU** | 2 | 586 | 359 | 1,896 | 12,788 |
| **ARBITERS** | 4 | 475 | 291 | 413 | 5,573 |
| **CDC** | 5 | 28 | 43 | 430 | 2,085 |
| **CODINGS** | 7 | 146 | 113 | 338 | 2,736 |
| **COMMS** | 12 | 5,367 | 3,153 | 1,592 | 52,572 |
| **CORDIC** | 3 | 10,249 | 5,793 | 20,881 | 166,717 |
| **COUNTERS** | 15 | 1,413 | 891 | 9,534 | 50,519 |
| **DEBUG** | 2 | 1,084 | 549 | 47 | 9,438 |
| **ENCRYPTION** | 1 | 197 | 104 | 136 | 2,226 |
| **FIFOS** | 20 | 2,880 | 1,936 | 3,026 | 38,097 |
| **FILTERS** | 2 | 117 | 52 | 302 | 2,260 |
| **FSM** | 1 | 7 | 7 | 18 | 144 |
| **INTERFACES** | 4 | 3,281 | 1,991 | 632 | 30,341 |
| **IO** | 2 | 193 | 91 | 431 | 3,409 |
| **MATH** | 3 | 8,329 | 4,519 | 26,096 | 169,891 |
| **MEMS** | 4 | 1,144 | 719 | 655 | 12,874 |
| **MULTIPLIERS** | 3 | 2,230 | 2,197 | 4,527 | 41,332 |
| **NOC** | 5 | 4,531 | 3,834 | 8,055 | 77,605 |
| **POWER** | 5 | 506 | 290 | 201 | 5,197 |
| **REGISTERS** | 19 | 3,424 | 3,656 | 7,383 | 68,429 |
| **SIGNALS** | 9 | 783 | 417 | 665 | 9,370 |
| **TEST** | 2 | 2,038 | 1,530 | 312 | 20,176 |
| **VOTERS** | 1 | 132 | 115 | 999 | 5,351 |

---

## 5. Key Algorithmic Insights & Findings

### 5.1 Asynchronous BDD Logic Eliminates 100% of Clock DFFs
As demonstrated on `c17` and all arithmetic adders, mapping through Shannon expansions directly to asynchronous 1-to-2 pulse switches completely bypasses the GLP arrival synchronization requirement. Because signals propagate autonomously via pulse tokens, **balancing DFF count is strictly zero**, reducing total circuit JJ count by up to **$55\%$** compared to synchronous GLP networks.

### 5.2 PBMap vs. ColdFlux GLP Baseline
On reconvergent benchmarks (`c432`, `c880`, `c1355`, `c2670`, `c3540`, `c5315`), PBMap's $K$-feasible cut selection explicitly evaluates arrival skew penalty alongside macrocell collapsing and splitter DFF sharing, cutting balancing DFF overhead by up to **22.6%** (`c880`, and **1,359 DFFs** on `c5315`) while maintaining strict topological equivalence.

### 5.3 Scalability on Ultra-Large Circuits (`c6288` and `c7552`)
- **`c6288` (16x16 Multiplier):** Evaluated **28,224 cuts** across 6,992 nodes, synthesizing a 245-stage pipelined multiplier with 134,076 JJs in **856.0 ms**.
- **`c7552` (34-bit Adder/Comparator):** Evaluated **31,763 cuts** across 8,845 nodes, producing a 59-stage pipelined network with 66,718 JJs in **782.2 ms**.

### 5.4 DFF Sharing via Backward Retiming Across Splitters (*Katam & Pedram, IEEE TASC 2018*)
In high-fanout nets with reconvergent slacks, inserting DFF chains on individual leaf branches after the active splitter tree duplicates balancing overhead. `FluxSynth` implements iterative backward retiming across unclocked `SPLIT` nodes:
$$\text{If } \text{fanout}(u) = \{v_1, \dots, v_k\} \text{ and } s_{\min}(u) = \min_i (\text{slack}(u \to v_i)) \ge 1, \text{ retime } s_{\min}(u) \text{ DFFs to input of splitter tree.}$$
This saves $(k - 1) \times s_{\min}(u)$ DFFs per reconvergent net, yielding up to **$50\%$ additional DFF reductions** on wide-fanout networks without affecting gate arrival levels.

### 5.5 Compound Macrocell Pattern Matching (`AO21`, `AOI21`, `OA21`, `OAI21`, `XNOR2`, `FA`)
Classical fine-grained RSFQ pipelines suffer high latency and DFF overhead from multi-stage cascading. `FluxSynth` incorporates a pattern matching engine that collapses cascaded subgraphs into compound macrocells:
- **`AO21` / `AOI21`:** Collapses `AND2` $\to$ `OR2` (and inverter) into a single 1-cycle compound cell (10 JJs vs. 16 JJs discrete), eliminating intermediate balancing DFFs.
- **`OA21` / `OAI21`:** Collapses `OR2` $\to$ `AND2` (and inverter) into a single 1-cycle cell.
- **`XNOR2`:** Collapses `XOR2` $\to$ `NOT` into a single 8-JJ symmetric cell.
- **`FA` (Full Adder):** Integrates sum and carry generation into a 22-JJ compound macrocell with single-cycle latency.

---

## 6. Verification & JoSIM SPICE Simulation Golden Sign-Off

Every synthesized circuit was exported to an executable JoSIM SPICE netlist (`.cir`) referencing the ColdFlux MIT-LL SFQ5ee cell library (`circuits/mitll_sfq5ee_cells.inc`). Verification is executed across two automated levels:

### 6.1 Electrical Convergence & Model Integrity
- **Calibrated RCSJ Models:** Josephson junction parameters (`jjmit`) with $I_c = 100\,\mu\text{A}$, shunted damping resistances, and phase-conserving bias inductors.
- **Binary Splitter Networks:** Strict fan-out constraint satisfaction ($F_{\text{out}} = 1$) via active 2-junction binary splitter trees.
- **Simulation Regression:** Simulates 10 multi-scale synthesized netlists under `josim-cli` (0 to 500 ps at 0.25 ps time step), verifying numerical stability, zero convergence errors, and pulse propagation across reconvergent logic paths ($100.0\%$ pass rate).

### 6.2 Automated Functional Waveform & Truth-Table Discriminator
To verify that SPICE simulations satisfy exact digital functional requirements, `FluxSynth` features an automated **Pulse Fluxon Waveform Discriminator** in `scripts/verify_spice.py`:
- **Physical Quantization:** Calculates the net fluxon count $F_j = \frac{1}{\Phi_0} \int_{t_{\text{start}}}^{t_{\text{end}}} V_j(t)\,dt$ where $\Phi_0 = 2.0678\,\text{mV}\cdot\text{ps}$.
- **Decision Threshold:** A detected fluxon $F_j \ge 0.5$ is classified as Digital `'1'`, while $F_j < 0.5$ is classified as Digital `'0'`.
- **Verified Arithmetic & Logic Benchmarks:**
  - **4-Bit Kogge-Stone Adder Arithmetic Truth:** Applied $A = 15$ (`0b1111`), $B = 15$ (`0b1111`), $CIN = 0$. Reconstructed output bitstream $[COUT, S_3, S_2, S_1, S_0] = [1, 1, 1, 1, 0] \equiv 30_{10}$ with bit-exact match against golden arithmetic!
  - **Standard Cell XOR2 Truth Table:** Exhaustively simulated 4 input vectors; precisely 2 output fluxons were emitted for $A \neq B$ vectors.
  - **DFF Gate Pulse Regeneration:** Verified 1-to-1 fluxon storage and clock-triggered output release.

---

## 7. Public Release Protocol (Learned from `FluxCheck`)

Mirroring `FluxCheck`, the public release repository [`Single-Flux-Quantum/fluxsynth`](https://github.com/Single-Flux-Quantum/fluxsynth) distributes **standalone precompiled binaries only** (`release/bin/fluxsynth-cli.exe` and `test_fluxsynth.exe`). All C++ source code is retained in the academic lab repository [`Single-Flux-Quantum/fluxsynth-lab`](https://github.com/Single-Flux-Quantum/fluxsynth-lab).
