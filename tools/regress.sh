#!/usr/bin/env bash
# One-command regression suite (QUEUE round 6, item 36).
# Usage: tools/regress.sh [LABEL] [--only det,replay,sigdb,smoke]
# Builds halogen-render + halogen-grind-replay, then runs (det/replay/sigdb in parallel):
#   det    : tools/grind_det_check.sh - overrides vs generated frames, default windows
#   replay : halogen-grind-replay --all oracle/traces
#   sigdb  : tools/sigdb.py selftest
# then four load-save smokes (s10:0 s04:1 s10:3 s12:0), 60 s each in fast config, in parallel.
# Smoke pass = "[profile] ok" logged, engine fps > 0 over the last 15 s, no fplog gap > 10 s.
# Prints a PASS/FAIL table and appends one row to docs/results.tsv. Exit 0 iff all selected rows pass.
set -u
cd "$(dirname "$0")/.." || exit 1
label=${1:-regress}
only=det,replay,sigdb,smoke
while [ $# -gt 0 ]; do
  case "$1" in
    --only) only="$2"; shift ;;
    *) label="$1" ;;
  esac
  shift
done
want() { case ",$only," in *",$1,"*) return 0 ;; *) return 1 ;; esac; }

t_start=$(date +%s)
out="build-render/runs/regress/$(date +%Y%m%d-%H%M%S)_${label}"
mkdir -p "$out"
pids=()
echo "== regress build (halogen-render halogen-grind-replay)"
if ! cmake --build build-render -j8 --target halogen-render halogen-grind-replay > "$out/build.txt" 2>&1; then
  # Sandbox note: ccache's default dir (~/.cache) can be read-only; retry with /tmp.
  if ! CCACHE_DIR=/tmp/ccache cmake --build build-render -j8 --target halogen-render halogen-grind-replay > "$out/build2.txt" 2>&1; then
    echo "BUILD FAIL"; grep -E 'error' "$out/build.txt" "$out/build2.txt" 2>/dev/null | head -15; exit 2
  fi
fi
echo "== build ok, starting checks (det/replay/sigdb in parallel)"

# --- det charcreate: overrides vs generated (grind_det_check.sh builds too; that make is a no-op here)
if want det; then
  ( tools/grind_det_check.sh "regress-$label" > "$out/det.log" 2>&1; echo $? > "$out/det.rc" ) &
  pids+=($!)
fi
# --- replay of every recorded override trace
if want replay; then
  ( cd build-render && timeout 1500 ./halogen-grind-replay --all ../oracle/traces \
      > "../$out/replay.log" 2>&1; echo $? > "../$out/replay.rc" ) &
  pids+=($!)
fi
# --- signature database selftest
if want sigdb; then
  ( python3 tools/sigdb.py selftest > "$out/sigdb.log" 2>&1; echo $? > "$out/sigdb.rc" ) &
  pids+=($!)
fi
for p in "${pids[@]:-}"; do [ -n "$p" ] && wait "$p"; done

# --- load-save smokes, fast config, 60 s each. Serial on purpose: four concurrent renders
# inflate EE busy ~3x and depress efps (measured 2026-12-28), which would blur the very
# numbers this row logs.
smoke_res=()
if want smoke; then
  for s in s10:0 s04:1 s10:3 s12:0; do
    tag=${s/:/_}
    ( cd build-render && env HALOGEN_HOSTCLOCK=1 HALOGEN_ENGINE_DRAW=replace HALOGEN_FPLOG=1 \
        timeout 75 ./halogen-render ../bin/disc/SLUS_205.65 --max-calls 0 --load-save "../oracle/saves/$s" \
        > "../$out/smoke_$tag.log" 2>&1 )
  done

  # Parse each smoke log: profile ok?, tail efps, largest fplog gap.
  parse_smoke() { # $1 = tag -> prints "status efps busy_ms maxgap profoil"
    local f="$out/smoke_$1.log"
    local prof
    prof=$(grep -ac "\[profile\].*ok [0-9]" "$f")
    grep -a "fplog t=" "$f" |
      sed -nE 's/.*fplog t=([0-9.]+) (present|vb)=([0-9]+) ef=([0-9]+).* busy_ms=([0-9.]+).*/\1 \4 \5/p' > "$out/smoke_$1.fp"
    awk -v prof="$prof" '
      { t[NR]=$1; ef[NR]=$2; b[NR]=$3; tmax=$1 }
      END {
        if (NR < 2) { print "FAIL nan nan nan " (prof+0); exit }
        # A freeze means the ENGINE stopped: a fplog gap only counts when the engine
        # advanced fewer than 30 frames across it (a level-load pause with the engine
        # running is not a freeze; seen on s04:1, 2026-12-28).
        gap = 0; frozen = 0
        for (i = 2; i <= NR; i++) {
          g = t[i] - t[i-1]
          if (g > gap) gap = g
          if (g > 10 && ef[i] - ef[i-1] < 30 && g > frozen) frozen = g
        }
        # tail efps: samples within the last 15 s of the run
        first = NR
        while (first > 1 && tmax - t[first-1] <= 15) first--
        n = NR - first + 1
        if (n < 2) { first = 1; n = NR }  # short log: use everything
        efps = (t[NR] - t[first] > 0) ? (ef[NR] - ef[first]) / (t[NR] - t[first]) : 0
        bs = 0; for (i = first; i <= NR; i++) bs += b[i]
        st = "PASS"
        if (prof + 0 < 1) st = "FAIL(profile)"
        else if (efps <= 0) st = "FAIL(efps)"
        else if (frozen > 0) st = "FAIL(freeze " sprintf("%.1f", frozen) "s)"
        printf "%s %.2f %.2f %.1f %d\n", st, efps, bs/n, gap, prof+0
      }' "$out/smoke_$1.fp"
  }
  for s in s10:0 s04:1 s10:3 s12:0; do
    tag=${s/:/_}
    r=$(parse_smoke "$tag")
    smoke_res+=("$s $r")
  done
fi

# --- table
t_end=$(date +%s); wall=$((t_end - t_start))
echo
printf "%-8s %-6s %s\n" "check" "state" "detail"
npass=0; ntot=0
record() { # name rc-string detail
  local name="$1" st="$2" detail="$3"; ntot=$((ntot+1))
  case "$st" in PASS*) npass=$((npass+1));; esac
  printf "%-8s %-6s %s\n" "$name" "${st%% *}" "$detail"
}
if want det; then
  rc=$(cat "$out/det.rc" 2>/dev/null || echo 1)
  st=$([ "$rc" = 0 ] && echo PASS || echo FAIL)
  record det "$st" "$(tail -2 "$out/det.log" | tr '\n' ' ')"
fi
if want replay; then
  rc=$(cat "$out/replay.rc" 2>/dev/null || echo 1)
  st=$([ "$rc" = 0 ] && echo PASS || echo FAIL)
  record replay "$st" "$(grep -a '^ALL:' "$out/replay.log" | tail -1)"
fi
if want sigdb; then
  rc=$(cat "$out/sigdb.rc" 2>/dev/null || echo 1)
  st=$([ "$rc" = 0 ] && echo PASS || echo FAIL)
  record sigdb "$st" "$(tail -1 "$out/sigdb.log")"
fi
smoke_efps=""; smoke_busy=""
if want smoke; then
  for line in "${smoke_res[@]}"; do
    s=${line%% *}; rest=${line#* }; st=${rest%% *}; rest=${rest#* }
    efps=${rest%% *}; rest=${rest#* }; busy=${rest%% *}
    record "smoke-$s" "$st" "efps $efps busy ${busy}ms"
    smoke_efps="$smoke_efps$s:$efps"; smoke_busy="$smoke_busy$s:$busy"
  done
fi
budget=ok; [ "$wall" -gt 1200 ] && budget="OVER-20min"
record budget PASS "wall ${wall}s ($budget)"
echo "== $npass/$ntot checks pass; wall ${wall}s; logs: $out"

# --- results.tsv row (median column carries the suite state, p90 = wall seconds)
prev=$(grep -c "	r6.36	" docs/results.tsv 2>/dev/null || true)
attempt="A$(( ${prev:-0} + 1 ))"
state=$([ "$npass" = "$ntot" ] && echo PASS || echo FAIL)
printf '%s\t%s\t%s\tregress\t%s\t%ds\tregress\tsuite %s (%s/%s, --only %s): det+replay+sigdb parallel then 4 load-save smokes 60s fast config; efps %s busy ms %s; logs %s\n' \
  "$(date +%F)" r6.36 "$attempt" "$state" "$wall" "$state" "$npass" "$ntot" "$only" "${smoke_efps:-none}" "${smoke_busy:-none}" "$out" >> docs/results.tsv
[ "$npass" = "$ntot" ] && exit 0 || exit 1
