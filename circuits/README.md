# Sample Circuits & ColdFlux RSFQlib v2.1 PTL Cell Library

- `mitll_sfq5ee_cells.inc`: Calibrated ColdFlux RSFQlib v2.1 PTL standard cell definitions (`AND2T`, `OR2T`, `XORT`, `XNORT`, `NOTT`, `DFFT`, `SPLIT`, `JTLT`) for MIT-LL SFQ5ee.
- `c17.v` / `c17.json` / `c17_mitll.cir`: ISCAS-85 `c17` RTL, Yosys JSON, and FluxSynth v2.0 dual-legalized JoSIM SPICE deck (25 GHz, 32/32 exhaustive verification).
- `adder1.json` / `adder1_mitll.cir`: 1-bit full adder Yosys JSON and FluxSynth v2.0 dual-legalized JoSIM SPICE deck (25 GHz, 8/8 exhaustive verification).
- `c432_mitll.cir`: ISCAS-85 `c432` (27-channel interrupt controller) synthesized via EPFL Mockturtle XAG + FluxSynth v2.0 Exact Dual Min-Cost Flow + Dual-Constraint Setup/Hold Legalizer (20 GHz, bit-exact JoSIM v2.7 verified).
