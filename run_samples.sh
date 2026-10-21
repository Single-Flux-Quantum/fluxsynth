#!/usr/bin/env bash
set -e

CLI_BIN=""
TEST_BIN=""

if [ -f "./bin/fluxsynth-cli" ]; then
    CLI_BIN="./bin/fluxsynth-cli"
    TEST_BIN="./bin/test_fluxsynth"
elif [ -f "../build_linux/fluxsynth-cli" ]; then
    CLI_BIN="../build_linux/fluxsynth-cli"
    TEST_BIN="../build_linux/test_fluxsynth"
elif [ -f "./build/fluxsynth-cli" ]; then
    CLI_BIN="./build/fluxsynth-cli"
    TEST_BIN="./build/test_fluxsynth"
else
    echo "[ERROR] No binary found. Please check bin/fluxsynth-cli." >&2
    exit 1
fi

chmod +x "${CLI_BIN}" "${TEST_BIN}" 2>/dev/null || true

echo "========================================================"
echo "  FluxSynth: High-Performance Superconducting Synthesizer"
echo "========================================================"
echo "[*] Using CLI binary: ${CLI_BIN}"
echo ""

echo "[*] Synthesizing ISCAS'85 c17 with PBMap [K-Feasible Cuts]..."
${CLI_BIN} -i circuits/c17.v -o c17_pbmap.cir --algo pbmap

echo ""
echo "[*] Synthesizing ISCAS'85 c17 with Asynchronous BDD Pulse-Switch Logic..."
${CLI_BIN} -i circuits/c17.v -o c17_bdd.cir --algo bdd

echo ""
echo "[*] Synthesizing ISCAS'85 c17 with Wave-Pipelined DSFQ..."
${CLI_BIN} -i circuits/c17.v -o c17_dsfq.cir --algo dsfq

echo ""
echo "[*] Synthesizing ISCAS'85 c17 with Majority-Inverter Graph AQFP..."
${CLI_BIN} -i circuits/c17.v -o c17_mig.cir --algo mig

# Cleanup temporary sample outputs
rm -f c17_pbmap.cir c17_bdd.cir c17_dsfq.cir c17_mig.cir 2>/dev/null || true

echo ""
echo "[*] Running built-in self-test suite on precompiled binary..."
${TEST_BIN}

echo ""
echo "========================================================"
echo "  [SUCCESS] All sample syntheses & regressions passed!"
echo "========================================================"
