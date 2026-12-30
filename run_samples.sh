#!/usr/bin/env bash
# FluxSynth v2.0 Open-Source Quick-Start Build, Unit Test & Sample Synthesis Script
set -euo pipefail

echo "================================================================"
echo "  FluxSynth v2.0: Building C++20 Engine from Source (CMake)"
echo "================================================================"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

echo ""
echo "[1/3] Running C++20 Unit Test Suite (ctest)..."
ctest --test-dir build --output-on-failure

echo ""
echo "[2/3] Synthesizing Sample Circuits (c17, adder1) across Modes..."
mkdir -p out
./build/fluxsynth-cli -i circuits/c17.json -o out/c17_legal.cir --algo legal --pdk mitll_sfq5ee --fcap 4 --tclk 40.0 --vectors 32 --cell-inc ../circuits/mitll_sfq5ee_cells.inc --cec-verilog out/c17_cec.v --stats-json out/c17_stats.json
./build/fluxsynth-cli -i circuits/adder1.json -o out/adder1_legal.cir --algo legal --pdk mitll_sfq5ee --fcap 4 --tclk 40.0 --vectors 8 --cell-inc ../circuits/mitll_sfq5ee_cells.inc --cec-verilog out/adder1_cec.v --stats-json out/adder1_stats.json

echo ""
echo "[3/3] Checking JoSIM v2.7 SPICE Simulation (if installed)..."
if command -v josim-cli &>/dev/null; then
    josim-cli -o out/c17_josim.csv out/c17_legal.cir >/dev/null
    echo "  -> JoSIM v2.7 simulated out/c17_legal.cir cleanly!"
else
    echo "  -> josim-cli not found in PATH; SPICE netlists exported to out/*.cir."
fi
echo "================================================================"
echo "  DONE! Outputs written to out/"
echo "================================================================"
