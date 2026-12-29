#!/usr/bin/env bash
# Item 37: load every slot of every card in oracle/saves once (fast config) and tabulate.
# Usage: tools/all_slots.sh OUTDIR [SECONDS=120] [JOBS=6] [CARD:SLOT ...]
# Prints "card:slot zone play efps busy_ms ef" per slot; logs in OUTDIR/<card>_<slot>.log.
# busy_ms is inflated by the parallel runs (regress.sh runs its smokes serially for that reason).
set -u
out=${1:?outdir}; secs=${2:-120}; jobs=${3:-6}; shift $(( $# < 3 ? $# : 3 ))
root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$out"
slots=("$@")
if [ ${#slots[@]} -eq 0 ]; then
  for f in "$root"/oracle/saves/s*/mc0/BASLUS-20565/BASLUS-20565_slot?; do
    c=$(basename "$(dirname "$(dirname "$(dirname "$f")")")"); slots+=("$c:${f: -1}")
  done
fi
run() { # $1 = card:slot
  local tag=${1/:/_}
  ( cd "$root/build-render" && HALOGEN_HOSTCLOCK=1 HALOGEN_ENGINE_DRAW=replace HALOGEN_GS_NORASTER=1 \
      HALOGEN_FPLOG=1 timeout "$secs" ./halogen-render ../bin/disc/SLUS_205.65 \
      --load-save "../oracle/saves/$1" > "$out/$tag.log" 2>&1 )
}
export -f run; export root out secs
printf '%s\n' "${slots[@]}" | xargs -P "$jobs" -I{} bash -c 'run {}'
printf '%-7s %-10s %-4s %-6s %-8s %s\n' slot zone play efps busy_ms ef
for s in "${slots[@]}"; do
  f="$out/${s/:/_}.log"
  zone=$(grep -a 'scePrintf: to level' "$f" | tail -1 | awk '{print $NF}')
  play=$(grep -aq '\[load-save\] play mode' "$f" && echo y || echo n)
  # refused, as the game itself does
  grep -aq "is a gameComplete save" "$f" && { zone=gameComplete; play=-; }
  last=$(grep -a 'fplog t=' "$f" | tail -1)
  efps=$(sed -nE 's/.*efps=([0-9.]+).*/\1/p' <<<"$last"); busy=$(sed -nE 's/.*busy_ms=([0-9.]+).*/\1/p' <<<"$last")
  ef=$(sed -nE 's/.* ef=([0-9]+).*/\1/p' <<<"$last")
  printf '%-7s %-10s %-4s %-6.1f %-8.2f %s\n' "$s" "${zone:-?}" "$play" "${efps:-0}" "${busy:-0}" "${ef:-0}"
done
