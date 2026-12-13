#!/usr/bin/env bash
set -u
cd "$(dirname "$0")/.." || exit 1

label="${1:-run}"; shift || true
build=1; secs=25; extra=""
while [ $# -gt 0 ]; do
  case "$1" in
    --no-build) build=0 ;;
    --seconds) secs="$2"; shift ;;
    --extra) extra="$2"; shift ;;
    *) echo "usage: tools/boot_check.sh <label> [--no-build] [--seconds N] [--extra '<render args>']" >&2; exit 2 ;;
  esac
  shift
done

# build-render/runs survives reboots (WSL clears /tmp) and is gitignored via build*/
runs=build-render/runs
mkdir -p "$runs"
prev=$(ls -t "$runs"/*.log 2>/dev/null | head -1)
log="$runs/$(date +%Y%m%d-%H%M%S)_${label}.log"

if [ "$build" = 1 ]; then
  if ! (cd build-render && make -j8 halogen-render > "../$runs/last_build.txt" 2>&1); then
    echo "BUILD FAILED. Errors:"; grep -E 'error' "$runs/last_build.txt" | head -15; exit 1
  fi
fi

(cd build-render && timeout "$secs" ./halogen-render ../bin/disc/SLUS_205.65 --max-calls 100000 $extra > "../$log" 2>&1)
code=$?

metrics() {
  local f="$1"
  echo "frames $(grep -ac 'FRAME .* extracted' "$f")"
  echo "frames_with_pixels $(grep -aoE 'non-black pixels: [0-9]+' "$f" | awk '$3>0' | wc -l)"
  echo "max_nonblack $(grep -aoE 'non-black pixels: [0-9]+' "$f" | awk '{if($3>m)m=$3} END{print m+0}')"
  echo "GsSetCrt $(grep -ac 'GsSetCrt' "$f")"
  echo "gs_kick_lines $(grep -ac '\[gs:kick\]' "$f")"
  local fbp; fbp=$(grep -aoE 'displayFbp=[0-9]+' "$f" | tail -1 | cut -d= -f2)
  echo "display_fbp ${fbp:--}"
  echo "lump_not_found $(grep -ac 'lump not found' "$f")"
  echo "sceCdSearchFile $(grep -ac 'sceCdSearchFile' "$f")"
  echo "exceptions $(grep -acE 'EXCEPTION|Unimplemented PS2 stub' "$f")"
  echo "dispatch_lines $(grep -ac 'dispatch: PC' "$f")"
  local sps
  sps=$(grep -aoE 'dispatch: PC=0x[0-9a-f]+ RA=0x[0-9a-f]+ SP=0x[0-9a-f]+' "$f" | sed 's/.*SP=//' | sort -u)
  local lo="${sps%%$'\n'*}" hi="${sps##*$'\n'}"
  echo "SP_min ${lo:--}"
  echo "SP_max ${hi:--}"
}

printf '%-20s %-14s %s\n' "metric" "previous" "this run ($label)"
paste <(metrics "${prev:-/dev/null}") <(metrics "$log") | awk '{printf "%-20s %-14s %s\n", $1, $2, $4}'
echo
echo "exit code: $code (124 = stopped by timeout, normal)"
echo "top dispatch PCs:"; grep -aoE 'dispatch: PC=0x[0-9a-f]+' "$log" | sort | uniq -c | sort -rn | head -3
echo "first exception:"; grep -a -m1 -E 'EXCEPTION|Unimplemented PS2 stub' "$log" || echo "  none"
echo "logs: this=$log previous=${prev:-none}"
grep -E 'PS2X_ENABLE_(RUNTIME|AGRESSIVE)_LOGS' build-render/CMakeCache.txt | sed 's/:BOOL//' | tr '\n' ' '; echo
