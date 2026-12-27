#!/usr/bin/env bash
set -u
cd "$(dirname "$0")/.." || exit 1
usage() {
  cat >&2 <<'U'
tools/bench.sh linux|win LABEL [--seconds S] [--from T] [--runs N] [--env NAME=VALUE ...] [--no-row]
Kelethin s10:0, fast config (HALOGEN_HOSTCLOCK=1 HALOGEN_ENGINE_DRAW=replace), picture drawn.
Prints the median engine fps of N runs, the mean EE busy ms per engine frame (fplog busy_ms) and the
load average and presents/s (pps; linux: vblanks/s); appends a row to docs/results.tsv (median column = efps, p90 column = busy ms).
linux: build-render/halogen-render, runs in parallel (the CPU GS rasterizer draws the picture).
win: winbridge run-host on the deployed C:\halogen-winhost build, runs one after another.
efps = engine-frame delta over fplog lines with t >= T (default 90 s: in Kelethin); a stalled
Windows host loop prints no fplog lines, so such runs show nan (host thread saturated).
U
  exit 2
}
plat="${1:-}"; label="${2:-}"
[ -n "$label" ] || usage
shift 2
secs=150; from=90; runs=2; row=1; envs=()
while [ $# -gt 0 ]; do
  case "$1" in
    --seconds) secs="$2"; shift ;;
    --from) from="$2"; shift ;;
    --runs) runs="$2"; shift ;;
    --env) envs+=("$2"); shift ;;
    --no-row) row=0 ;;
    *) usage ;;
  esac
  shift
done
data="${HALOGEN_DATA:-$HOME/git/halogen}"
card="$data/oracle/saves/s10"
out="build-render/runs/bench/$(date +%Y%m%d-%H%M%S)_${plat}_${label}"
mkdir -p "$out"
base=(HALOGEN_HOSTCLOCK=1 HALOGEN_ENGINE_DRAW=replace HALOGEN_FPLOG=1)

if [ "$plat" = linux ]; then
  for i in $(seq 1 "$runs"); do
    (cd build-render && env "${base[@]}" "${envs[@]}" timeout "$secs" ./halogen-render \
       "$data/bin/disc/SLUS_205.65" --max-calls 0 --load-save "$card:0" > "../$out/run$i.log" 2>&1) &
  done
  wait
elif [ "$plat" = win ]; then
  wargs=()
  for e in "${base[@]}" "${envs[@]}"; do wargs+=(--env "$e"); done
  smi=/mnt/c/Windows/System32/nvidia-smi.exe # GPU sharing: the local LLM may reload mid-run
  ( while :; do echo "$(date +%T) $(timeout 5 "$smi" --query-gpu=utilization.gpu,memory.used \
      --format=csv,noheader 2>/dev/null)"; sleep 5; done > "$out/gpu.txt" ) & smipid=$!
  for i in $(seq 1 "$runs"); do
    winbridge run-host --load-save "$card:0" --frames 1-1 --max-frames 200000 --max-seconds "$secs" \
      --host-timeout $((secs + 300)) "${wargs[@]}" --out "$out/run$i" > "$out/run$i.json" 2>&1
    id=$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["id"])' "$out/run$i.json")
    cp "/tmp/winbridge/results/$id/host.log" "$out/run$i.log" || echo "no host.log for run $i" >&2
  done
  kill "$smipid"
  gpu=$(awk '{ u += $2; m += $4; n++ } END { if (n) printf "gpu %.0f%% %.0f MiB", u/n, m/n }' "$out/gpu.txt")
else
  usage
fi
load=$(cut -d' ' -f1-3 /proc/loadavg)

stats=$(for f in "$out"/run*.log; do
  grep -a "fplog t=" "$f" |
    sed -E 's/.*fplog t=([0-9.]+) (present|vb)=([0-9]+) ef=([0-9]+).* busy_ms=([0-9.]+).*/\1 \4 \5 \3/' |
    awk -v from="$from" '$1 >= from { if (!n) { t0 = $1; e0 = $2; p0 = $4 } n++; t1 = $1; e1 = $2; p1 = $4; b += $3 }
      END { if (n > 1) printf "%.2f %.2f %d %.2f\n", (e1 - e0) / (t1 - t0), b/n, n, (p1 - p0) / (t1 - t0);
            else print "nan nan 0 nan" }'
done)
echo "$stats" | awk '{ printf "run %d: efps %s busy_ms %s pps %s (%s samples)\n", NR, $1, $2, $4, $3 }'
med=$(echo "$stats" | awk '{print $1}' | sort -g |
  awk '{a[NR]=$1} END { if (NR%2) print a[(NR+1)/2]; else printf "%.2f\n", (a[NR/2]+a[NR/2+1])/2 }')
busy=$(echo "$stats" | awk '{ s += $2; n++ } END { printf "%.2f\n", s/n }')
per=$(echo "$stats" | awk '{print $1}' | paste -sd/)
pps=$(echo "$stats" | awk '{print $4}' | paste -sd/)
echo "median efps $med, pps $pps, mean busy $busy ms/frame, load $load ${gpu:-} ($plat $label, t>=$from of ${secs}s, $out)"
if [ "$row" = 1 ] && [ "$med" != nan ]; then
  printf '%s\t%s\t%s\tbench-%s\t%s\t%s\tbench\t%s\n' "$(date +%F)" "${BENCH_ROUND:-pgsstall}" "$label" "$plat" "$med" "$busy" \
    "Kelethin s10:0 fast config, $plat; median col = efps ($per), pps $pps, p90 col = EE busy ms/engine frame; t>=$from of ${secs}s; load $load; ${gpu:-}; env ${envs[*]:-none}; $out" \
    >> docs/results.tsv
fi
