#!/usr/bin/env bash
# run_lap.sh NAME EXE FPLOG: one offscreen Kelethin run on the laptop, only when the owner's game is not running
name=$1; exe=$2; fpl=$3
if ssh sleeperblade "tasklist /fi \"imagename eq halogen-windows-host.exe\"" | grep -q halogen-windows-host.exe; then
  echo "owner game running: skip"; exit 3; fi
ssh sleeperblade "mkdir C:\\halogen-winhost\\runs\\$name" > /dev/null 2>&1
ssh sleeperblade "cd /d C:\\halogen-winhost && set HALOGEN_HOSTCLOCK=1&& set HALOGEN_ENGINE_DRAW=replace&& set HALOGEN_GPU_DRAW=1&& set HALOGEN_FPLOG=$fpl&& set HALOGEN_FPS_MODE=30&& $exe C:\\halogen\\bin\\disc\\SLUS_205.65 --cd-root C:\\halogen\\bin\\disc --fps 30 --load-save C:\\halogen\\saves\\s10:0 --png-dir C:\\halogen-winhost\\runs\\$name --png-frames ${FRAMES:-2900-2901} --max-seconds 150 > C:\\halogen-winhost\\runs\\$name.log 2>&1"
mkdir -p /tmp/lap/lap_runs # local copies of the logs
ssh sleeperblade "type C:\\halogen-winhost\\runs\\$name.log" > /tmp/lap/lap_runs/$name.log 2>&1
grep -a "fplog t=" /tmp/lap/lap_runs/$name.log | sed -E 's/.*t=([0-9.]+) .*efps=([0-9.]+) pps=([0-9.]+).*gs_wait=([0-9.]+).*busy_ms=([0-9.]+).*/\1 \2 \3 \4 \5/' |
  awk '$1>=90 && $2>0 {e+=$2; p+=$3; b+=$5; c+=$5-$4*10/$2; n++} END {if (n) printf "t>=90: efps %.2f pps %.2f busy %.2f busy-gswait %.2f (%d)\n", e/n, p/n, b/n, c/n, n}'
