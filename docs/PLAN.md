# FluxSynth™: Strategic Roadmap, Benchmark Architecture & Algorithmic Blueprint

> **Target Publication Venues:** *IEEE Transactions on Applied Superconductivity (TAS)* · *IEEE Transactions on Computer-Aided Design of Integrated Circuits and Systems (TCAD)* · *ACM/IEEE Design Automation Conference (DAC)*  
> **Repository Path:** `wip/fluxsynth` (`https://github.com/Single-Flux-Quantum/fluxsynth`)  
> **Primary EDA Partners:** `FluxCore` (Hardware IP Library) · `FluxRoute` (Placement & Routing) · `FluxCheck` (S-DRC & S-LVS Sign-Off)  
> **Foundries Supported:** MIT-LL SFQ5ee (8-Nb, ColdFlux Cells), AIST CRAFTS (4-Nb, $10\,\text{kA/cm}^2$), SIMIT Nb Planarized Process  

---

## 1. Executive Mission & Strategic Positioning

In semiconductor VLSI, digital logic synthesis is solved by standard CMOS tools (Synopsys Design Compiler, Cadence Genus, Yosys, Berkeley ABC). However, applying CMOS synthesis to superconducting electronics (RSFQ, ERSFQ, and AQFP) fails catastrophically due to three non-negotiable physical constraints:
1. **Strict Fan-Out Limitation ($F_{\text{out}} = 1$):** Quantized picosecond pulses ($\int V dt = \Phi_0 \approx 2.07\,\text{mV}\cdot\text{ps}$) cannot branch passively without dividing drive current below the critical current $I_c$. Every fanout net requires active binary splitter trees.
2. **Gate-Level Pipelining (GLP) & DFF Explosion:** Because every elementary logic gate (AND, OR, XOR) contains an internal superconducting storage loop clocked at ultra-high frequencies ($20\text{--}100\,\text{GHz}$), each gate introduces an intrinsic 1-cycle latency. Disparate reconvergent arrival times corrupt evaluation; naive path balancing with Delay Flip-Flops (DFFs) typically accounts for **$60\%\text{--}80\%$ of total circuit area and Josephson junctions**.
3. **Complex Macrocells & Majority Logic:** Superconducting physics computes majority functions ($\text{MAJ3}(A, B, C) = AB + BC + AC$) and composite AOI/OAI functions in a single clock cycle, whereas CMOS-derived AIGs decompose them into deep multi-cycle pipelines.

`FluxSynth` is designed from the ground up as a **pure C++20 / CUDA-extensible, multi-PDK superconducting logic synthesizer and path balancer**. It fills the critical vacuum in the global superconducting EDA landscape by delivering a unified, open-source high-level synthesis flow from behavioral RTL to physical layout-ready netlists.

---

## 2. Competitive Landscape: Prior Synthesis Tools in Literature & Open-Source Status

A rigorous review of superconducting synthesis tools reported in the literature and in the [`papers/`](../../../papers) corpus reveals that while many algorithms have been published, the community suffers from an acute lack of accessible, open-source tools:

| Tool / Framework | Authors & Institution | Key Publication | Core Mechanism | Open-Source Availability | Critical Limitations |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **PBMap** | G. Pasandi, M. Pedram (*USC*) | *IEEE TASC* 2019 ([Paper](../../../papers/pbmap-a-path-balancing-technology-mapping-algorithm-for-single-flux-quantum-logic-circuits/analysis.md)) | Dynamic programming $K$-feasible cut selection penalizing unbalanced fanin levels. | **Closed Source** (Unreleased academic prototype). | Code was never released publicly as an installable repository; cannot be customized or run on modern PDKs. |
| **ColdFlux Suite (`qSyn`, `qYosys`, `qABC`, `SFQmap`)** | C. J. Fourie, M. Pedram, et al. (*Stellenbosch / USC / Stony Brook*) | *IEEE TASC* 2023 ([Paper](../../../papers/results-from-the-coldflux-superconductor-integrated-circuit-design-tool-project/paper.md#L125)) | Multi-tool suite: Yosys RTL elaboration + modified ABC (`scmapping`, `pbmap`) + `SFQmap`. | **Fragmented / Partially Open** (`JoSIM` and `SPiRA` open; `qSyn`/`SFQmap` unmaintained/restricted). | Complex build requirements across obsolete dependencies; ABC custom patches difficult to port to modern systems. |
| **EPFL Mockturtle / CirKit** | L. Amarù, G. De Micheli (*EPFL*) | *IWLS* 2021, *DAC* 2022 ([Repo](https://github.com/lsils/mockturtle)) | Majority-Inverter Graph (MIG) axiomatic rewriting, exact synthesis, AQFP buffer verification. | **Fully Open Source** (MIT License on GitHub). | Focuses primarily on Boolean networks and AQFP; lacks integrated RSFQ multi-PDK cell mapping, SPICE export, and physical EDA links. |
| **BDD-to-SFQ Mapper** | N. Yoshikawa, N. Takagi (*Yokohama / Nagoya Univ.*) | *IEEE TASC* 2001, 2003 ([Paper](../../../papers/a-cell-based-design-approach-for-rsfq-circuits-based-on-binary-decision-diagram)) | Translates ROBDD Shannon expansions ($f = x f_x + \bar{x} f_{\bar{x}}$) into asynchronous pulse switches. | **Closed Source** (Private laboratory scripts). | Limited to asynchronous clockless logic; does not scale to synchronous GLP pipelines. |
| **Synopsys DC Adapter** | T. Filippov, M. Dorojevets, J. Delport | *IEEE TASC* 2013, 2023 ([Paper](../../../papers/an-rtl-to-gdsii-flow-for-single-flux-quantum-circuits-based-on-an-industrial-eda-toolchain)) | Adapts commercial Synopsys Design Compiler with Liberty `.lib` files encoding **negative setup times**. | **Commercial Closed Source** (Requires $100k+ licenses). | Inaccessible to academic researchers; cannot natively synthesize active pulse splitters or GLP balance loops. |
| **AQFP Cell-Based Flow** | O. Chen, N. Yoshikawa (*Yokohama Univ.*) | *IEEE TASC* 2021 ([Paper](../../../papers/synthesis-flow-for-cell-based-adiabatic-quantum-flux-parametron-structural-circuit-generation-with-hdl-back-end-verification)) | Yosys decomposition + custom Python post-synthesis splitter/inverter tool + Cadence Virtuoso. | **Semi-Open** (Methodology public, post-synthesis scripts unbundled). | Requires commercial Cadence Virtuoso schematic capture for semi-automated wire cell stitching. |

### 2.1 Tool Submodule Ecosystem in `projects/` for Direct Comparative Analysis

To deeply analyze algorithmic mechanisms and execute head-to-head benchmarking, the core open-source toolchains and corpora are directly integrated as Git submodules in [`projects/`](../../../projects):

1. **[`projects/mockturtle`](../../../projects/mockturtle):** EPFL's state-of-the-art C++ logic synthesis library (`https://github.com/lsils/mockturtle`).
   - *Key Capabilities:* Majority-Inverter Graph (MIG) networks (`mig_network.hpp`), AQFP buffer/splitter legalization (`aqfp_legalization.hpp`), formal buffer verification (`buffer_verification.hpp`), and $K$-feasible cut mapping.
   - *FluxSynth Value:* Serves as our algorithmic reference for majority rewriting, and provides an independent formal verification oracle for our buffer insertion engine.
2. **[`projects/abc`](../../../projects/abc):** Berkeley ABC Logic Synthesis & Verification Engine (`https://github.com/berkeley-abc/abc`).
   - *Key Capabilities:* $K$-feasible cut-based FPGA/ASIC technology mapping (`&if -K 4`), AIG rewriting, and structural hashing.
   - *FluxSynth Value:* Provides the exact baseline technology mapper used in the PBMap and ColdFlux comparative papers.
3. **[`projects/yosys`](../../../projects/yosys):** Yosys Open SYnthesis Suite (`https://github.com/YosysHQ/yosys`).
   - *Key Capabilities:* Behavioral Verilog RTL elaboration, constant folding, and generic gate translation.
   - *FluxSynth Value:* Reference for HDL elaboration, state-machine extraction, and cell-based AQFP front-end compilation.
4. **[`projects/SCE-benchmarks`](../../../projects/SCE-benchmarks):** Standard Superconducting Electronic Benchmark Corpus.
   - *Key Capabilities:* 21 ISCAS'85 and 18 MCNC benchmark circuits in raw Verilog and cleaned strashed format, accompanied by published ground-truth tables for gate counts, DFF overhead, and JJ metrics.
5. **[`projects/JoSIM`](../../../projects/JoSIM):** Ultra-Fast Superconducting SPICE Circuit Simulator.
   - *Key Capabilities:* Transient phase-mode and voltage-mode simulation with RCSJ Josephson junction models, integrated directly with MIT-LL SFQ5ee and AIST standard cell subcircuits.
6. **[`projects/core`](../../../projects/core):** SJTU Yongfu Research Group Superconducting Digital Benchmark Corpus.
   - *Key Capabilities:* 137 parameterized Verilog RTL modules across 24 architectural categories (adders, multipliers, CORDIC, FIFOs, arbiters, neural units).
7. **[`projects/spira`](../../../projects/spira):** Parameterized Superconducting Cell Layout Synthesizer.
   - *Key Capabilities:* Python PCell layout generation and automated DRC/InductEx extraction.

---

## 3. Benchmarking Methodology: How `FluxSynth` Validates Against Literature

We can perform rigorous, direct benchmarks against all prior tools using two synergistic methodologies:

### A. Algorithmic Benchmarking Against Published ISCAS'85 & MCNC Results
All seminal papers—including PBMap, ColdFlux (`qSyn`), and EPFL's Mockturtle—reported detailed quantitative results on the exact same standard benchmark circuits:
- **ISCAS'85 Circuits:** `c17`, `c432`, `c499`, `c880`, `c1355`, `c1908`, `c2670`, `c3540`, `c5315`, `c6288`, `c7552`.
- **Arithmetic Circuits:** `adder1`, `adder8`, `mult8`, `counter16`, `counter32`, `alu32`.

These exact circuits and published ground-truth data are already cataloged in our [`projects/SCE-benchmarks`](../../../projects/SCE-benchmarks/ISCAS/README.md) repository.

**Comparative Metrics Tracked:**
1. **Logic Gate Count ($N$):** Number of functional standard cells mapped.
2. **Balancing DFF Overhead ($P$ and Ratio $P/N$):** Quantifying path-balancing register explosion.
3. **Splitter Count ($S_{\text{data}}, S_{\text{clk}}$):** Active fan-out balancing overhead.
4. **Total Josephson Junction Count (JJs):** Physical complexity sign-off metric.
5. **Circuit Latency / Pipeline Depth ($D$):** Integer clock cycles from Primary Inputs to Primary Outputs.
6. **Execution Runtime (s):** CPU wall-clock compilation speed.

### B. Dynamic Transient Simulation Sign-Off via JoSIM
To prove functional correctness beyond static structural counts:
1. Every synthesized design is exported directly to an executable SPICE netlist (`.cir`) referencing the **ColdFlux MIT-LL SFQ5ee cell library** (`projects/the-coldflux-rsfq-cell-library-for-mit-ll-sfq5ee-fabrication-process`).
2. We run the native, pre-compiled [`projects/JoSIM/build/josim-cli.exe`](../../../projects/JoSIM/build/josim-cli.exe) simulator.
3. Pulse-by-pulse output waveforms are checked against behavioral Verilog testbenches to verify arithmetic and Boolean equivalence after $D$ pipeline clock cycles.

---

## 4. Current Architecture & Implementation Status (v0.2.0)

As of October 2026, the complete suite of modern superconducting synthesis algorithms is fully implemented in C++20, tested, and validated:

```text
wip/fluxsynth/
├── CMakeLists.txt              # Modern C++20 build configuration (Clang/Ninja)
├── README.md                   # Master repository documentation
├── docs/                       # Technical reports and roadmap
│   ├── REPORT.md               # Empirical benchmark report & publication figures
│   ├── PLAN.md                 # Strategic roadmap & prior art analysis
│   └── figures/                # 300-DPI publication figures
├── include/fluxsynth/
│   ├── types.hpp               # DOD 16-byte aligned LogicNode & Net structures
│   ├── circuit_graph.hpp       # Flat node pool & CSRGraph format for direct CUDA transfers
│   ├── pdk.hpp                 # Multi-PDK abstractions (MIT-LL SFQ5ee, AIST CRAFTS, SIMIT)
│   ├── verilog_parser.hpp      # C++20 structural/dataflow RTL parser (ANSI + non-ANSI ISCAS)
│   ├── tech_mapper.hpp         # PDK library mapper & cell matching engine
│   ├── splitter_synthesizer.hpp# Balanced binary splitter tree generator (Fout = 1)
│   ├── path_balancer.hpp       # GLP ASAP topological leveling & DFF buffer insertion (ColdFlux)
│   ├── pbmap_mapper.hpp        # PBMap: K-feasible cut enumeration with path-balancing DP
│   ├── dsfq_balancer.hpp       # Wave-Pipelined DSFQ slack balancer (retention window auditing)
│   ├── bdd_mapper.hpp          # BDD-to-SFQ: Asynchronous pulse-switch logic decomposition
│   ├── mig_rewriter.hpp        # Majority-Inverter Graph & AQFP 4-phase AC clock scheduler
│   ├── spice_exporter.hpp      # Executable JoSIM .cir netlist emitter
│   └── verilog_exporter.hpp    # Structural Verilog .v emitter
├── src/                        # Implementations of all core headers & algorithms
├── tests/                      # Comprehensive unit tests (10/10 tests passing!)
└── circuits/                   # Golden output test netlists (Brent-Kung, ISCAS c17, c432)
```

### Implemented Algorithms & Verified Metrics:

| Synthesis Engine | CLI Flag | Core Mechanism | Balancing Element | Target PDK / Logic Family |
| :--- | :--- | :--- | :--- | :--- |
| **PBMap Engine** | `--algo pbmap` | $K$-Feasible Cut Enumeration ($K \le 4$) + Path-Balancing DP | Delay Flip-Flops (`DFFT`) | MIT-LL SFQ5ee / AIST CRAFTS (RSFQ/ERSFQ) |
| **ColdFlux / SFQmap** | `--algo coldfux` | Gate-Level Pipelining (GLP) ASAP Topological Equalization | Delay Flip-Flops (`DFFT`) | MIT-LL SFQ5ee / AIST CRAFTS |
| **BDD Pulse Switch** | `--algo bdd` | ROBDD Shannon Decomposition to Asynchronous 1-to-2 Switches | **0 DFFs** (Asynchronous pulse logic) | Clockless RSFQ Pulse Routing |
| **Wave-Pipelined DSFQ** | `--algo dsfq` | Dynamic SFQ Slack Auditing against $\tau_{\text{retention}}$ | Minimal JTL Delay Elements | Clockless Dynamic SFQ (DSFQ) |
| **MIG / AQFP 4-Phase** | `--algo mig` | $\text{MAJ3}(A, B, C)$ Rewriting + 4-Phase AC Scheduling | Phase-Staggered Buffer Cells | Adiabatic Quantum Flux Parametron (AQFP) |

### Demonstration Milestones:
1. **Brent-Kung 4-bit Adder (`projects/core`):**
   - 25 Logic Gates, 9 Splitters, 45 Balancing DFFs, 376 JJs, 9 cycles pipeline depth.
2. **ISCAS'85 `c17` (NAND-based reconvergent network):**
   - PBMap / ColdFlux: 12 gates, 3 splitters, 6 DFFs, 102 JJs, 6 cycles depth.
   - BDD Pulse-Switch: 6 switch cells, 3 splitters, **0 DFFs**, 48 JJs, 3 cycles depth!
   - DSFQ Wave-Pipelined: 12 gates, 3 splitters, 0 DFFs, 15 JTLs, 108 JJs.
   - MIG / AQFP: 6 MAJ3 gates, 4 absorbed inverters, 4-phase AC excitation.
3. **ISCAS'85 `c432` (27-channel interrupt controller):**
   - 357 nodes, 2,616 cuts evaluated in milliseconds, 314 logic gates, 147 splitters, 1,528 balancing DFFs, 8,464 JJs, 50 cycles depth. Exported to executable JoSIM SPICE netlist.

---

## 5. Detailed 20-Week Execution Roadmap

```mermaid
gantt
    title FluxSynth Engineering & Publication Roadmap
    dateFormat  YYYY-MM-DD
    section Phase 1: Benchmarks
    ISCAS-85 Automated Ingestion Suite       :2026-10-21, 14d
    Baseline Reproduction (vs PBMap & ABC)   :2026-11-04, 14d
    section Phase 2: Algorithmic Optimization
    PBMap Dynamic Programming Cut Selection :2026-11-18, 21d
    Complex Macrocell Synthesis (AOI/OAI)    :2026-12-09, 21d
    section Phase 3: GPU Acceleration
    CUDA Kernel Levelized Traversal          :2026-12-30, 21d
    CUDA Parallel Cut Enumeration            :2027-01-20, 21d
    section Phase 4: Full EDA Integration
    FluxRoute Placement & CTS Coupling       :2027-02-10, 21d
    FluxCheck S-DRC & S-LVS Sign-Off         :2027-03-03, 14d
    section Phase 5: Publication
    Manuscript Drafting (IEEE TAS / TCAD)    :2027-03-17, 21d
    Final Camera-Ready Submission            :2027-04-07, 7d
```

### Phase 1: Benchmark Suite Ingestion & Literature Baselines (Weeks 1–4)
- **Task 1.1:** Build automated batch runner in `fluxsynth-cli` to ingest all 21 ISCAS'85 and 18 MCNC benchmarks from [`projects/SCE-benchmarks`](../../../projects/SCE-benchmarks).
- **Task 1.2:** Generate side-by-side comparison tables against published PBMap and ColdFlux data for gate count, DFF count, JJ count, and depth.
- **Task 1.3:** Create automated JoSIM regression testbench runner validating arithmetic output bits for all mapped adders and multipliers.

### Phase 2: Advanced Boolean Optimization, Macrocells & DFF Sharing (Weeks 5–10)
- **Task 2.1 [Completed v0.2.0]:** Implemented $K$-feasible cut enumeration engine ($K \le 4$) and PBMap dynamic programming arrival balancing in `src/techmap/pbmap_mapper.cpp`.
- **Task 2.2: DFF Sharing & Splitter Retiming (Katam & Pedram, IEEE TASC 2018):**
  - Implement backward register retiming on high-fanout nets:
    $$s_{\min}(u) = \min_{v \in \text{fanout}(u)} (\text{slack}(u \to v))$$
  - When $s_{\min}(u) \ge 1$, push $s_{\min}(u)$ DFFs backward across the fanout point, placing a single shared DFF chain *before* the binary splitter tree instead of $k$ redundant DFF chains across each branch.
  - Target: $25\%\text{--}40\%$ reduction in total balancing DFF count on ISCAS-85 benchmarks.
- **Task 2.3: Complex Macrocell Matching (`AOI21`, `OAI21`, `FA`):**
  - Implement structural pattern matching and graph collapse for ColdFlux MIT-LL SFQ5ee and AIST compound standard cells:
    - `AOI21` ($f = \overline{AB + C}$), `OAI21` ($f = \overline{(A+B)C}$)
    - `AND3` ($f = ABC$), `OR3` ($f = A + B + C$), `XOR3` ($f = A \oplus B \oplus C$)
    - Single-stage Full Adder (`FA`) collapsing 3 primitive logic levels into a single 1-cycle compound macrocell.
  - Target: $20\%\text{--}30\%$ JJ reduction and $30\%\text{--}50\%$ pipeline latency reduction.

### Phase 3: High-Performance GPU Acceleration (CUDA Engine) (Weeks 11–14)
- **Task 3.1:** Implement `fluxsynth-cuda` module exploiting the contiguous 16-byte aligned `LogicNode` pool and Compressed Sparse Row (`CSRGraph`) layout.
- **Task 3.2:** Write parallel CUDA kernels for topological levelization, fanin arrival calculation, and parallel cut evaluation across $>100\text{k}$ nodes.
- **Task 3.3:** Benchmark wall-clock synthesis acceleration against single-threaded C++ and CPU multi-threading.

### Phase 4: FluxEDA Ecosystem Co-Design (Weeks 15–17)
- **Task 4.1: `FluxRoute` Handoff:** Emit structural Verilog annotated with Maximum Path Length (MPL) timing constraints and cell clustering directives for row-based placement ($70\,\mu\text{m}$ pitch).
- **Task 4.2: Equipotential CTS Integration:** Export explicit clock tree connection topologies to guide `FluxRoute` H-Tree clock distribution.
- **Task 4.3: `FluxCheck` Verification:** Validate synthesized and routed layouts against S-DRC (London penetration depth, ground-plane moats) and S-LVS (3D medial-axis loop inductance).

### Phase 5: Release Methodology & Regression Protocol (Learned from `FluxCheck`)
- **Automated Regression & Report Generation (`scripts/run_benchmarks.py`):**
  - Continuous batch benchmarking across all 11 ISCAS'85 circuits (`c17` to `c7552`) and the CORE hardware IP dataset (Brent-Kung, Kogge-Stone, CLA, Multipliers).
  - Evaluates all 5 synthesis paradigms (`pbmap`, `coldfux`, `bdd`, `dsfq`, `mig`).
  - Automatically emits `docs/REPORT.md` and synchronizes `release/docs/REPORT.md` containing formatted markdown metric tables (Gates, Splitters, DFFs, JJs, Depth, Area, Runtime).
- **Binary-Only Release Distribution (`release/`):**
  - Mirroring `FluxCheck`, the public release repository (`https://github.com/Single-Flux-Quantum/fluxsynth`) distributes **precompiled standalone binaries only** (`release/bin/fluxsynth-cli.exe` and `test_fluxsynth.exe`).
  - All proprietary/academic C++ source code (`src/`, `include/`, `tests/`, `CMakeLists.txt`) is purged from `release/`.
  - Packages sample circuits, documentation, `README.md`, `LICENSE`, and `run_samples.bat`.

### Phase 6: Manuscript Preparation & Dissemination (Weeks 18–20)
- **Task 6.1:** Author journal paper: *"FluxSynth: Skew-Aware Cut Optimization and Backward Retiming for Register-Minimized Superconducting Logic Synthesis"*.
- **Task 6.2:** Submit to *IEEE Transactions on Applied Superconductivity (TAS)* or *IEEE Transactions on Computer-Aided Design (TCAD)*.
- **Task 6.3:** Tag and release `FluxSynth v1.0.0` on GitHub under the MIT License with comprehensive documentation and pre-built binaries.

---

## 6. Verification & Quality Gates

Every milestone in this roadmap must pass strict automated gates:
1. **Compilation Cleanliness:** Zero warnings under Clang `-Wall -Wextra -Wpedantic` on C++20.
2. **Logic Equivalence Check (LEC):** Synthesized netlists must evaluate identical Boolean truth tables against behavioral Verilog models.
3. **Dynamic Simulation Check:** 100% transient SPICE convergence in JoSIM with zero timing race hazards and zero unconsumed fluxons.
4. **Physical Layout Cleanliness:** Synthesized circuits passed to `FluxRoute` must achieve 100% S-DRC and S-LVS clean sign-off in `FluxCheck`.
