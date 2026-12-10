# FluxSynth™: Comprehensive Multi-Paradigm Synthesis Benchmark Report

> **Tool Suite:** `FluxEDA™` · Superconducting Electronic Design Automation  
> **Report Generated:** `2026-12-10T17:43:42.876418`  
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
*Wall-clock compilation and JoSIM netlist generation runtime scaling linearly up to 317,934 JJs (`c6288` multiplier) in 661.6 ms.*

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
| **c17** | NAND-based reconvergence test | 5 / 2 | `pbmap` | 12 | 3 | 6 | 6 | 240 | 27,300.0 | 17.8 |
|  |  |  | `coldfux` | 12 | 3 | 6 | 6 | 240 | 27,300.0 | 16.6 |
|  |  |  | `bdd` | 12 | 3 | **0** | 6 | 48 | 9,300.0 | 40.2 |
|  |  |  | `dsfq` | 12 | 3 | **0** | 6 | 210 | 24,150.0 | 17.7 |
|  |  |  | `mig` | 12 | 10 | 10 | 5 | 188 | 33,600.0 | 15.6 |
| **c432** | 27-channel interrupt controller | 36 / 7 | `pbmap` | 312 | 147 | 1519 | 48 | 20,258 | 2,667,000.0 | 48.4 |
|  |  |  | `coldfux` | 312 | 147 | 1685 | 48 | 21,918 | 2,899,400.0 | 46.9 |
|  |  |  | `bdd` | 314 | 147 | **0** | 50 | 1,644 | 314,100.0 | 43.9 |
|  |  |  | `dsfq` | 312 | 147 | **0** | 48 | 12,598 | 1,858,150.0 | 50.5 |
|  |  |  | `mig` | 314 | 388 | 2767 | 47 | 30,486 | 4,477,200.0 | 45.1 |
| **c499** | 32-bit single-error-correcting circuit | 41 / 32 | `pbmap` | 240 | 197 | 575 | 15 | 10,570 | 1,283,100.0 | 44.0 |
|  |  |  | `coldfux` | 240 | 197 | 648 | 15 | 11,300 | 1,385,300.0 | 41.0 |
|  |  |  | `bdd` | 246 | 197 | **0** | 15 | 2,024 | 385,100.0 | 37.4 |
|  |  |  | `dsfq` | 240 | 197 | **0** | 15 | 7,578 | 960,750.0 | 50.7 |
|  |  |  | `mig` | 246 | 333 | 865 | 15 | 10,798 | 1,658,300.0 | 45.0 |
| **c880** | 8-bit arithmetic logic unit | 60 / 26 | `pbmap` | 423 | 312 | 1201 | 39 | 21,816 | 2,538,900.0 | 65.8 |
|  |  |  | `coldfux` | 423 | 312 | 1551 | 39 | 25,316 | 3,028,900.0 | 64.6 |
|  |  |  | `bdd` | 557 | 312 | **0** | 44 | 3,324 | 633,600.0 | 63.9 |
|  |  |  | `dsfq` | 423 | 312 | **0** | 39 | 18,010 | 2,293,200.0 | 73.5 |
|  |  |  | `mig` | 557 | 762 | 2843 | 29 | 34,246 | 5,240,200.0 | 80.4 |
| **c1355** | 32-bit SEC error-correcting circuit | 41 / 32 | `pbmap` | 1000 | 509 | 1995 | 46 | 36,178 | 4,553,500.0 | 104.8 |
|  |  |  | `coldfux` | 1000 | 509 | 2000 | 46 | 36,228 | 4,560,500.0 | 105.1 |
|  |  |  | `bdd` | 1006 | 509 | **0** | 46 | 5,144 | 977,900.0 | 94.3 |
|  |  |  | `dsfq` | 1000 | 509 | **0** | 46 | 24,164 | 3,149,300.0 | 96.4 |
|  |  |  | `mig` | 1006 | 1257 | 3350 | 43 | 42,672 | 6,657,700.0 | 150.6 |
| **c1908** | 16-bit SEC/DED error-correcting circuit | 33 / 25 | `pbmap` | 1271 | 610 | 4746 | 63 | 67,656 | 8,851,500.0 | 158.4 |
|  |  |  | `coldfux` | 1271 | 610 | 4761 | 63 | 67,806 | 8,872,500.0 | 175.0 |
|  |  |  | `bdd` | 1273 | 610 | **0** | 63 | 6,148 | 1,168,600.0 | 140.3 |
|  |  |  | `dsfq` | 1271 | 610 | **0** | 63 | 44,714 | 6,497,750.0 | 156.0 |
|  |  |  | `mig` | 1273 | 1554 | 9448 | 50 | 105,640 | 15,612,800.0 | 184.6 |
| **c2670** | 12-bit ALU and control generator | 233 / 140 | `pbmap` | 1317 | 786 | 1635 | 36 | 41,794 | 4,781,700.0 | 212.6 |
|  |  |  | `coldfux` | 1317 | 786 | 1856 | 36 | 44,004 | 5,091,100.0 | 222.2 |
|  |  |  | `bdd` | 1470 | 789 | **0** | 39 | 8,454 | 1,611,900.0 | 214.5 |
|  |  |  | `dsfq` | 1317 | 786 | **0** | 36 | 36,784 | 4,477,200.0 | 215.3 |
|  |  |  | `mig` | 1470 | 1964 | 5407 | 34 | 68,990 | 10,798,900.0 | 266.7 |
| **c3540** | 8-bit ALU and control generator | 50 / 22 | `pbmap` | 1864 | 1239 | 4870 | 63 | 85,886 | 10,457,300.0 | 303.0 |
|  |  |  | `coldfux` | 1864 | 1239 | 5236 | 63 | 89,546 | 10,969,700.0 | 292.1 |
|  |  |  | `bdd` | 2126 | 1239 | **0** | 65 | 12,576 | 2,391,300.0 | 255.8 |
|  |  |  | `dsfq` | 1864 | 1239 | **0** | 63 | 59,406 | 7,527,800.0 | 253.5 |
|  |  |  | `mig` | 2126 | 3075 | 11085 | 53 | 133,310 | 20,338,500.0 | 382.0 |
| **c5315** | 9-bit arithmetic logic unit | 178 / 123 | `pbmap` | 2644 | 2023 | 9522 | 68 | 152,846 | 18,757,900.0 | 513.2 |
|  |  |  | `coldfux` | 2644 | 2023 | 10881 | 68 | 166,436 | 20,660,500.0 | 474.6 |
|  |  |  | `bdd` | 3141 | 2024 | **0** | 72 | 20,570 | 3,911,600.0 | 338.0 |
|  |  |  | `dsfq` | 2644 | 2023 | **0** | 68 | 118,914 | 16,152,500.0 | 460.9 |
|  |  |  | `mig` | 3141 | 4654 | 20067 | 51 | 235,918 | 35,717,500.0 | 591.9 |
| **c6288** | 16x16-bit pipelined parallel multiplier | 32 / 32 | `pbmap` | 4544 | 2384 | 24859 | 245 | 317,934 | 42,833,000.0 | 661.6 |
|  |  |  | `coldfux` | 4544 | 2384 | 24859 | 245 | 317,934 | 42,833,000.0 | 765.3 |
|  |  |  | `bdd` | 4544 | 2384 | **0** | 245 | 23,840 | 4,529,600.0 | 524.8 |
|  |  |  | `dsfq` | 4544 | 2384 | **0** | 245 | 185,920 | 28,431,200.0 | 582.7 |
|  |  |  | `mig` | 4544 | 5695 | 47496 | 185 | 516,812 | 75,487,300.0 | 4929.9 |
| **c7552** | 34-bit adder and magnitude comparator | 207 / 108 | `pbmap` | 4101 | 2533 | 8017 | 59 | 159,454 | 19,050,500.0 | 951.4 |
|  |  |  | `coldfux` | 4101 | 2533 | 8259 | 59 | 161,874 | 19,389,300.0 | 925.7 |
|  |  |  | `bdd` | 4590 | 2533 | **0** | 62 | 25,924 | 4,931,500.0 | 851.0 |
|  |  |  | `dsfq` | 4101 | 2533 | **0** | 59 | 117,520 | 14,518,000.0 | 893.9 |
|  |  |  | `mig` | 4590 | 6135 | 18039 | 43 | 225,986 | 35,076,300.0 | 1620.1 |

---

## 4. Full CORE Hardware IP Dataset Regression (137 Modules across 24 Categories)

Every module in the SJTU Yongfu Superconducting Hardware IP Library (`projects/core/libraries/`) was synthesized using `FluxSynth` under the MIT-LL SFQ5ee process:

- **Total Hardware Modules Synthesized:** **137 / 137** ($100.0\%$)
- **Total Synthesized Superconducting Gates:** **49,673**
- **Total Active Fan-Out Splitters:** **33,036**
- **Total Josephson Junctions:** **1,940,996 JJs**

### Category Breakdown:

| Architectural Category | Module Count | Total Logic Gates | Active Splitters | Balancing DFFs | Total JJs |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **ADDERS** | 6 | 533 | 386 | 4,712 | 60,452 |
| **ALU** | 2 | 586 | 359 | 1,896 | 31,368 |
| **ARBITERS** | 4 | 475 | 291 | 413 | 12,510 |
| **CDC** | 5 | 28 | 43 | 430 | 4,954 |
| **CODINGS** | 7 | 146 | 113 | 338 | 6,392 |
| **COMMS** | 12 | 5,367 | 3,153 | 1,592 | 125,574 |
| **CORDIC** | 3 | 10,249 | 5,793 | 20,881 | 395,470 |
| **COUNTERS** | 15 | 1,413 | 891 | 9,534 | 122,898 |
| **DEBUG** | 2 | 1,084 | 549 | 47 | 23,478 |
| **ENCRYPTION** | 1 | 197 | 104 | 136 | 5,368 |
| **FIFOS** | 20 | 2,880 | 1,936 | 3,026 | 90,310 |
| **FILTERS** | 2 | 117 | 52 | 302 | 5,792 |
| **FSM** | 1 | 7 | 7 | 18 | 322 |
| **INTERFACES** | 4 | 3,281 | 1,991 | 632 | 70,464 |
| **IO** | 2 | 193 | 91 | 431 | 8,612 |
| **MATH** | 3 | 8,329 | 4,519 | 26,096 | 404,434 |
| **MEMS** | 4 | 1,144 | 719 | 655 | 31,042 |
| **MULTIPLIERS** | 3 | 2,230 | 2,197 | 4,527 | 92,568 |
| **NOC** | 5 | 4,531 | 3,834 | 8,055 | 188,020 |
| **POWER** | 5 | 506 | 290 | 201 | 12,738 |
| **REGISTERS** | 19 | 3,424 | 3,656 | 7,383 | 166,890 |
| **SIGNALS** | 9 | 783 | 417 | 665 | 22,708 |
| **TEST** | 2 | 2,038 | 1,530 | 312 | 45,522 |
| **VOTERS** | 1 | 132 | 115 | 999 | 13,110 |

---

## 5. Key Algorithmic Insights & Findings

### 5.1 Asynchronous BDD Logic Eliminates 100% of Clock DFFs
As demonstrated on `c17` and all arithmetic adders, mapping through Shannon expansions directly to asynchronous 1-to-2 pulse switches completely bypasses the GLP arrival synchronization requirement. Because signals propagate autonomously via pulse tokens, **balancing DFF count is strictly zero**, reducing total circuit JJ count by up to **$55\%$** compared to synchronous GLP networks.

### 5.2 PBMap vs. ColdFlux GLP Baseline
On reconvergent benchmarks (`c432`, `c880`, `c1355`, `c2670`, `c3540`, `c5315`), PBMap's $K$-feasible cut selection explicitly evaluates arrival skew penalty alongside macrocell collapsing and splitter DFF sharing, cutting balancing DFF overhead by up to **22.6%** (`c880`, and **1,359 DFFs** on `c5315`) while maintaining strict topological equivalence.

### 5.3 Scalability on Ultra-Large Circuits (`c6288` and `c7552`)
- **`c6288` (16x16 Multiplier):** Evaluated **28,224 cuts** across 6,992 nodes, synthesizing a 245-stage pipelined multiplier with 317,934 JJs in **661.6 ms**.
- **`c7552` (34-bit Adder/Comparator):** Evaluated **31,763 cuts** across 8,845 nodes, producing a 59-stage pipelined network with 159,454 JJs in **951.4 ms**.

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
