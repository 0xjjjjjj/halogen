#!/usr/bin/env bash
# Records grind traces: det run to character creation with HALOGEN_TRACE_FUNCS set (about 25 minutes).
# Usage: tools/grind_trace.sh 0xADDR[,0xADDR...] [calls per function, default 32]
cd "$(dirname "$0")/.." || exit 1
[ -n "$1" ] || { echo "usage: $0 0xADDR[,0xADDR...] [N]"; exit 2; }
runs=build-render/runs/grind
mkdir -p "$runs" oracle/traces
log="$runs/trace_$(date +%Y%m%d-%H%M%S).log"
make -C build-render -j8 halogen-render > "$runs/trace_build.txt" 2>&1 || { echo "BUILD FAILED"; exit 1; }
(cd build-render && HALOGEN_TRACE_FUNCS="$1" HALOGEN_TRACE_N="${2:-32}" timeout 1500 ./halogen-render \
  ../bin/disc/SLUS_205.65 --det-every 1 \
  --pad-script "1000:CROSS,1600:CROSS,2200:CROSS,2800:CROSS,3400:CROSS,4000:CROSS,4600:START" \
  --dump-frames "../$runs/trace_frames" --dump-frames-ranges "4850-4850" > "../$log" 2>&1)
echo "exit=$? log=$log"
grep "\[grind\] trace 0x" "$log" | head -100
echo "functions whose trace filled up: $(grep -c '\[grind\] trace 0x' "$log")"
