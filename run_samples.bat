@echo off
REM FluxSynth v2.0 Open-Source Quick-Start Build & Sample Synthesis Script (Windows)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
if not exist out mkdir out
.\build\Release\fluxsynth-cli.exe -i circuits\c17.json -o out\c17_legal.cir --algo legal --pdk mitll_sfq5ee --fcap 4 --tclk 40.0 --vectors 32 --cell-inc ..\circuits\mitll_sfq5ee_cells.inc --stats-json out\c17_stats.json
.\build\Release\fluxsynth-cli.exe -i circuits\adder1.json -o out\adder1_legal.cir --algo legal --pdk mitll_sfq5ee --fcap 4 --tclk 40.0 --vectors 8 --cell-inc ..\circuits\mitll_sfq5ee_cells.inc --stats-json out\adder1_stats.json
echo Done. Outputs written to out\
