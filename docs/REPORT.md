# FluxSynth v2.0 Benchmark & Verification Report

## 1. Executive Summary

FluxSynth v2.0 was evaluated across **47 combinational benchmarks** (11 ISCAS-85 + 10 EPFL/USC SCE arithmetic benchmarks + 26 CORE pure-combinational RTL modules) under the calibrated four-gate ColdFlux RSFQlib v2.1 PTL basis (`AND2T`, `OR2T`, `XORT`, `NOTT`) targeting MIT-LL SFQ5ee, SIMIT Nb03P, and AIST CRAFTS.

- **Formal Combinational Equivalence (`yosys-abc cec` / SAT miter `fraig; dprove`):** **47/47 (100.0%) PASS**
- **Primal-Dual Network-Flow Strong Duality (`Primal == Dual`):** **47/47 (100.0%) EXACT (0.000% optimality gap vs. HiGHS)**
- **Balancing DFF Reduction (All 47 Benchmarks):** `138,901` (ASAP) $\to$ `72,275` (PBMap) $\to$ **`43,095` (-69.0% Flow)** $\to$ **`47,892` (-65.5% Portfolio+Legal; -33.7% vs. PBMap)**
- **Core JJ Reduction (All 47 Benchmarks):** `1,815,736` (ASAP) $\to$ `1,149,476` (PBMap) $\to$ **`875,418` (-51.8% Flow)** $\to$ **`924,150` (-49.1% Portfolio+Legal; -19.6% vs. PBMap)**
- **Portfolio Dominance:** Dual-engine AIG+XAG portfolio (`26` Yosys Depth-Opt wins, `21` EPFL `mockturtle` XAG wins) reduces total core JJs by **10.9%** over standalone Yosys DOpt+Flow (`983,006` JJs) and **14.6%** over standalone EPFL `mockturtle` XAG+Flow (`1,025,540` JJs).
- **Dual-Constraint Physical Legalization ($F_{\mathrm{cap}}=4$ + zero-cycle `JTLT`):** Lifts worst-case frequency from **`11.4` to `23.4 GHz` (+105%)** (`30.2 GHz` at $F_{\mathrm{cap}}=2$) while eliminating all **254 hold violations** (`0` remaining) at only **+5.57%** core JJ overhead.
- **Native C++20 Performance:** `0.2 ms` (`adder1`) to `1,748.3 ms` (`c6288`, `66,092` JJs) and `1,096.1 ms` (`alu32`, `103,197` JJs) within **`3.8–10.3 MB`** peak OS RSS.
- **Authentic JoSIM v2.7 RTL-to-SPICE Sign-Off:** **12/12 legalized configurations PASS (`1,024/1,024` output bits bit-exact, `0.9997–1.0000 Phi_0`, leakage $\le 0.0010\,\Phi_0$)** across 7 benchmarks (`adder1`, `c17`, `brent_kung_4b`, `adder8`, `counter16`, `c499`, `c432`) and all 3 foundry PDKs (`MIT-LL SFQ5ee`, `SIMIT Nb03P`, `AIST CRAFTS`), plus 3/3 expected hardware ablation failures (`c432` Flow `52/56`, `c499` XNORT Flow `75/128`, `c499` XNORT Setup-Only `74/128`).

## 2. $F_{\mathrm{cap}}$ Setup-vs-Area Pareto Sweep (21 SCE/ISCAS-85)

| Configuration | Max $h_{\mathrm{split}}$ | Min $f_{\max}$ [GHz] | Bal. DFFs | Buf DFFs / Hold JTLs | Core JJs ($\Delta$ vs. Flow) | Remaining Hold Viols |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| Uncapped (Exact Flow) | 7 | 11.4 | 20,919 | 0 / 0 | 419,104 (0.0%) | 97 |
| $F_{\mathrm{cap}}=8$ ($h \le 3$) | 3 | 20.1 | 22,265 | 199 / 93 | 432,843 (+3.3%) | 0 |
| **$F_{\mathrm{cap}}=4$ ($h \le 2$, Sweet Spot)** | **2** | **23.4** | **23,626** | **593 / 96** | **446,462 (+6.5%)** | **0** |
| $F_{\mathrm{cap}}=2$ ($h \le 1$, High-Margin) | 1 | 30.2 | 34,135 | 4,218 / 96 | 551,552 (+31.6%) | 0 |

## 3. Authentic JoSIM v2.7 Functional Sign-Off & DC Bias Margins

| Circuit | Mode / PDK | $f_{\mathrm{clk}}$ [GHz] | Core JJs | Verified Bits | Mean `1` [$\Phi_0$] | Status |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: |
| `adder1` | Portfolio+Legal ($F_4$, MIT-LL) | 25.0 | 128 | 16/16 (8/8) | 0.9997 | **PASS** |
| `c17` | Portfolio+Legal ($F_4$, MIT-LL) | 25.0 | 186 | 64/64 (32/32) | 0.9999 | **PASS** |
| `brent_kung_4b` | Portfolio+Legal ($F_4$ / $F_2$, MIT-LL) | 20.0 / 25.0 | 860 / 1,000 | 80/80 / 80/80 | 1.0000 / 0.9997 | **PASS** |
| `adder8` | Portfolio+Legal ($F_4$, MIT-LL) | 20.0 | 2,668 | 108/108 (12/12) | 0.9999 | **PASS** |
| `adder8` | Portfolio+Legal ($F_2$, MIT-LL / SIMIT / AIST) | 25.0 / 20.0 / 20.0 | 3,028 | 108/108 each | 0.9997–0.9999 | **PASS (3/3 PDKs)** |
| `counter16` | Portfolio+Legal ($F_4$, MIT-LL) | 25.0 | 930 | 40/40 (8/8) | 0.9998 | **PASS** |
| `c499` | MT-XAG+Legal (4-Gate, MIT-LL) | 20.0 | 8,185 | 128/128 (4/4) | 0.9999 | **PASS** |
| `c499` (`XNORT`) | Flow $\to$ Setup-Only $\to$ Dual-Legal (MIT-LL) | 20.0 | 7,874 $\to$ 9,240 | 75/128 $\to$ 74/128 $\to$ **128/128** | 0.9998 | **Ablation Confirmed** |
| `c432` | Flow $\to$ Dual-Legal ($F_4$+JTL, MIT-LL) | 20.0 | 10,568 $\to$ 12,071 | 52/56 $\to$ **56/56** | 1.0000 | **Ablation Confirmed** |

**Full-Circuit DC Bias Margins ($\Delta I_b$):**
- `c17` ($F_{\mathrm{cap}}=4$, 20 GHz): **`[-10%, +4%]`** (14% span)
- `brent_kung_4b` ($F_{\mathrm{cap}}=2$, 25 GHz): **`[-8%, +6%]`** (14% span, **7x wider** than `XNORT`)
- `brent_kung_4b` ($F_{\mathrm{cap}}=2$, 20 GHz): **`[-8%, +2%]`** (10% span, **5x wider** than `XNORT`)
- `brent_kung_4b` ($F_{\mathrm{cap}}=4$, 20 GHz): **`[-2%, +2%]`** (4% span, cascaded splitter narrowing)
- `brent_kung_4b` (`XNORT`, 20 GHz): **`[0%, +2%]`** (2% span, `XNORT` collapse)

Full machine-readable JSON logs are provided in `../benchmark_results_v2.json` and `../spice_verification_v2.json`, and all 5 IEEE vector figures are located in `figures/`.
