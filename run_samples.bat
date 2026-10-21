@echo off 
echo ======================================================== 
echo   FluxSynth: High-Performance Superconducting Logic Synthesizer 
echo ======================================================== 
echo [*] Synthesizing ISCAS'85 c17 with PBMap [K-Feasible Cuts]... 
.\bin\fluxsynth-cli.exe -i circuits\c17.v -o c17_pbmap.cir --algo pbmap 
echo. 
echo [*] Synthesizing ISCAS'85 c17 with Asynchronous BDD Pulse-Switch Logic... 
.\bin\fluxsynth-cli.exe -i circuits\c17.v -o c17_bdd.cir --algo bdd 
echo. 
echo [*] Synthesizing ISCAS'85 c17 with Wave-Pipelined DSFQ... 
.\bin\fluxsynth-cli.exe -i circuits\c17.v -o c17_dsfq.cir --algo dsfq 
echo. 
echo [*] Synthesizing ISCAS'85 c17 with Majority-Inverter Graph AQFP... 
.\bin\fluxsynth-cli.exe -i circuits\c17.v -o c17_mig.cir --algo mig 
echo. 
echo [*] Running full test suite on precompiled binary... 
.\bin\test_fluxsynth.exe 
