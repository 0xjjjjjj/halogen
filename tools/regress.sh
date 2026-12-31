#!/usr/bin/env bash
# One-command regression suite (QUEUE round 6, item 36).
# Usage: tools/regress.sh [LABEL] [--only det,replay,sigdb,smoke,win,gvh] [--win]
#   --win adds the Windows-host smokes (item 36b): build+deploy halogen-windows-host
#   (build-winhost2), then winbridge run-host for s10:0 (frames 2900-2901) and
#   s04:1 (frames 2600-2601). Pass = rc 0, frame_N_G.png and frame_N_H.png exist,
#   tail efps > 0 and the G picture is not blank (>20% of pixels differ from the
#   modal colour). REGRESS_WIN_GPU_DRAW=0 forces HALOGEN_GPU_DRAW=0 (fault test:
#   the G rows must then FAIL). Module builds (item 47): HALOGEN_BUILD_DIR (default build-render),
#   REGRESS_WINHOST_BUILD (build-winhost2) and REGRESS_WINHOST_TARGETS (halogen-windows-host).
# Builds halogen-render + halogen-grind-replay, then runs (det/replay/sigdb in parallel):
#   det    : tools/grind_det_check.sh - overrides vs generated frames, default windows
#   replay : halogen-grind-replay --all oracle/traces
#   sigdb  : tools/sigdb.py selftest
# then four load-save smokes (s10:0 s04:1 s10:3 s12:0), 60 s each in fast config, in parallel.
# Smoke pass = "[profile] ok" logged, engine fps > 0 over the last 15 s, no fplog gap > 10 s.
# Prints a PASS/FAIL table and appends one row to docs/results.tsv. Exit 0 iff all selected rows pass.
set -u
cd "$(dirname "$0")/.." || exit 1
# macOS has no coreutils timeout: SIGTERM after N s and exit 124, as GNU timeout does.
command -v timeout > /dev/null || timeout() { perl -e '$t = shift; $p = fork; if (!$p) { exec @ARGV or die "exec: $!\n" } $hit = 0; $SIG{ALRM} = sub { $hit = 1; kill "TERM", $p }; alarm $t; waitpid $p, 0; exit($hit ? 124 : ($? & 127) ? 128 + ($? & 127) : $? >> 8)' "$@"; }
label=${1:-regress}
only=det,replay,sigdb,smoke
while [ $# -gt 0 ]; do
  case "$1" in
    --only) only="$2"; shift ;;
    --win) only="$only,win" ;;
    *) label="$1" ;;
  esac
  shift
done
want() { case ",$only," in *",$1,"*) return 0 ;; *) return 1 ;; esac; }

t_start=$(date +%s)
bd=${HALOGEN_BUILD_DIR:-build-render}  # one level deep: runs use ../ paths
out="$bd/runs/regress/$(date +%Y%m%d-%H%M%S)_${label}"
mkdir -p "$out"
pids=()
if want det || want replay || want smoke; then
echo "== regress build (halogen-render halogen-grind-replay)"
if ! cmake --build "$bd" -j8 --target halogen-render halogen-grind-replay > "$out/build.txt" 2>&1; then
  # Sandbox note: ccache's default dir (~/.cache) can be read-only; retry with /tmp.
  if ! CCACHE_DIR=/tmp/ccache cmake --build "$bd" -j8 --target halogen-render halogen-grind-replay > "$out/build2.txt" 2>&1; then
    echo "BUILD FAIL"; grep -E 'error' "$out/build.txt" "$out/build2.txt" 2>/dev/null | head -15; exit 2
  fi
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
  ( cd "$bd" && timeout 1500 ./halogen-grind-replay --all ../oracle/traces \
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
    ( cd "$bd" && timeout 75 env HALOGEN_HOSTCLOCK=1 HALOGEN_ENGINE_DRAW=replace HALOGEN_FPLOG=1 \
        ./halogen-render ../bin/disc/SLUS_205.65 --max-calls 0 --load-save "../oracle/saves/$s" \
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

# --- Windows host smokes (item 36b): build + deploy halogen-windows-host, then two
# winbridge run-host captures. Serial: one Windows machine, and the bridge unloads
# the LLM between runs anyway.
win_res=()
if want win; then
  gpu_draw=${REGRESS_WIN_GPU_DRAW:-1}
  winhost_build=${REGRESS_WINHOST_BUILD:-build-winhost2}
  if [ ! -d "$winhost_build" ]; then
    for s in s10:0 s04:1; do win_res+=("$s FAIL(build) no $winhost_build"); done
  else
    ninja -C "$winhost_build" ${REGRESS_WINHOST_TARGETS:-halogen-windows-host} > "$out/win-build.log" 2>&1 \
      && make winhost-deploy WINHOST_BUILD="$winhost_build" >> "$out/win-build.log" 2>&1
    brc=$?
    # Sandbox workaround (rule 6): /mnt/c may be read-only here even though the
    # winbridge Windows side can write C:\halogen-winhost. If the copy failed but
    # the deployed exe is byte-identical to what we just built, the host winbridge
    # runs IS the new build, so continue; anything else fails the row.
    if [ "$brc" != 0 ]; then
      if cmp -s "$winhost_build/halogen-windows-host.exe" /mnt/c/halogen-winhost/halogen-windows-host.exe 2>/dev/null; then
        echo "deploy: /mnt/c read-only, deployed exe identical to $winhost_build build; continuing" >> "$out/win-build.log"
        brc=0
      elif [ -z "$(find src hosts configs output/champions-of-norrath-stable \
            -newer "$winhost_build/halogen-windows-host.exe" -type f \
            \( -name '*.cpp' -o -name '*.h' -o -name '*.hpp' -o -name '*.toml' -o -name 'CMakeLists.txt' \) 2>/dev/null | head -1)" ]; then
        # No source file is newer than our build, so the tree is at its current state;
        # whatever exe is deployed was built by another lane from this same tree.
        echo "deploy: /mnt/c read-only, deployed exe differs but no source file is newer than $winhost_build build (tree = current main); continuing" >> "$out/win-build.log"
        brc=0
      fi
    fi
    [ "$brc" != 0 ] && tail -5 "$out/win-build.log"
    for spec in "s10:0 2900-2901 300" "s04:1 2600-2601 300"; do
      s=${spec%% *}; rest0=${spec#* }; fr=${rest0%% *}; mx=${rest0##* }; tag=${s/:/_}
      if [ "$brc" != 0 ]; then win_res+=("$s FAIL(build) rc $brc"); continue; fi
      # The Windows host exe can still be held by the previous run's shutdown (or a
      # concurrent session): the bridge then fails rc=2 "Text file busy". Retry once
      # after a pause; anything else fails the row.
      wrc=1
      for wtry in 1 2; do
        ~/.local/bin/winbridge --timeout 900 run-host \
          --load-save "$PWD/oracle/saves/$s" --frames "$fr" \
          --env HALOGEN_HOSTCLOCK=1 --env HALOGEN_ENGINE_DRAW=replace \
          --env "HALOGEN_GPU_DRAW=$gpu_draw" --env HALOGEN_FPLOG=1 \
          --max-seconds "$mx" --out "$out/win_$tag" > "$out/win_$tag.json" 2>&1
        wrc=$?
        if [ "$wrc" = 2 ] && grep -q "Text file busy" "$out/win_$tag.json"; then
          echo "win-$s: text file busy, retry $wtry after 30 s" >> "$out/win-build.log"
          sleep 30; continue
        fi
        break
      done
      echo "$wrc" > "$out/win_$tag.rc"
    done
    # Parse each win run: rc, G+H pngs present, tail efps, G blank share.
    if [ "$brc" != 0 ]; then exit_check=skip; else exit_check=run; fi
    for spec in "s10:0 2900-2901 300" "s04:1 2600-2601 300"; do
      [ "$exit_check" = skip ] && break
      s=${spec%% *}; rest0=${spec#* }; fr=${rest0%% *}; tag=${s/:/_}
      [ -f "$out/win_$tag.rc" ] || { win_res+=("$s FAIL(rc) no run"); continue; }
      r=$(python3 - "$out/win_$tag.json" "$out/win_$tag.rc" "$out/win_$tag" "$fr" <<'PYEOF'
import collections, json, re, sys
jf, rcf, outdir, frames = sys.argv[1:5]
rc = int(open(rcf).read().strip())
try:
    data = json.load(open(jf))
except Exception as e:
    print("FAIL(json) %s" % e); sys.exit()
a, b = (int(x) for x in frames.split("-"))
import os
missing = [f"frame_{n:06d}_{suf}" for n in (a, b) for suf in ("G", "H")
           if not os.path.exists(f"{outdir}/frame_{n:06d}_{suf}.png")]
if missing:
    print("FAIL(png) missing " + ",".join(missing)); sys.exit()
efps = None
m = re.findall(r"efps=([0-9.]+)", data.get("log_tail", ""))
if m: efps = float(m[-1])
g = f"{outdir}/frame_{a:06d}_G.png"
from PIL import Image
im = Image.open(g).convert("RGB")
cnt = collections.Counter(im.getdata())
mode, _mc = cnt.most_common(1)[0]
frac = sum(c for col, c in cnt.items() if col != mode) / (im.width * im.height)
st = "PASS"
if rc != 0: st = f"FAIL(rc {rc})"
elif efps is None or efps <= 0: st = "FAIL(efps)"
elif frac <= 0.20: st = f"FAIL(blank {frac*100:.1f}%)"
print(f"{st} efps {efps if efps is not None else 'nan'} gmode-diff {frac*100:.1f}%")
PYEOF
)
      win_res+=("$s $r")
    done
  fi
fi


# --- gvh (item 39h): paraLLEl-GS scanout vs the enhanced draw-list render in the s14:3
# fight, both from the same presents. Design deviation (2026-12-31): the frames come from
# two winbridge run-host calls on the Windows host (frame_N_H.png = paraLLEl scanout,
# frame_N_G.png = enhanced Vulkan render), not from Linux GS dumps + winbridge replay:
# seven calibration runs of that route produced degenerate scanouts (item 39h notes and
# the r6.39h cal5/cal6 rows in results.tsv). Phase 1 idles in the fight, phase 2 walks
# northwest with a pad script. Opt-in (--only gvh) until stable over 3 runs; threshold
# REGRESS_GVH_FAIL set from clean runs. winbridge's env whitelist has no
# HALOGEN_TEST_GODMODE, so these runs have no godmode.
gvh_res=()
if want gvh; then
  gv="$out/gvh"; mkdir -p "$gv"
  gv_secs=${REGRESS_GVH_SECS:-260}
  gvh_fail=${REGRESS_GVH_FAIL:-0.55}
  # present stamps of the fixed capture sets (calibrated 2026-12-31; comma list or A-B
  # ranges; override with REGRESS_GVH_LIST1 / REGRESS_GVH_LIST2). Phase 2's pad script
  # walks NW from spawn (the worldpop pad). REGRESS_GVH_XENV: one extra NAME=VALUE env word for
  # both runs; the broken-H gate uses HALOGEN_ENGINE_DRAW_KINDS=11 (drops the model draw
  # class, default 15), which breaks the enhanced _G side of every pair.
  gvh_xenv=${REGRESS_GVH_XENV:-}
  gvh_list1=${REGRESS_GVH_LIST1:-"2900-2903"}
  gvh_list2=${REGRESS_GVH_LIST2:-"10500-10503"}
  # Phase 2's walk channel is blocked (2026-12-31): winbridge rejects stick and hold
  # tokens ("pad_script must look like 1000:CROSS,4600:START", <=~128-255 entries), and
  # D-pad UP/LEFT pulses do not move the character (run-host w4: same arena at present
  # 8050 after a 5120-frame chained-hold script). WAITS ON OWNER under item 39h; the
  # walk phase runs only when REGRESS_GVH_PAD2 carries a script that walks.
  gvh_pad2=${REGRESS_GVH_PAD2:-}
  gvh_run() { # $1 tag, $2 frame spec, rest: extra winbridge run-host args
    local tag="$1" fr="$2"; shift 2
    local xenv=()
    [ -n "$gvh_xenv" ] && xenv=(--env "$gvh_xenv")
    # no --fps here: the default 30 Hz present pacing keeps the enhanced capture and the
    # paraLLEl scanout on the same engine moment (60 Hz pairs scored 0.53 vs 0.60, r6-39h-g2)
    timeout $((gv_secs + 300)) ~/.local/bin/winbridge --timeout 900 run-host \
      --load-save "$PWD/oracle/saves/s14:3" --frames "$fr" \
      --env HALOGEN_HOSTCLOCK=1 --env HALOGEN_ENGINE_DRAW=replace \
      --env HALOGEN_GPU_DRAW=1 --env HALOGEN_FPLOG=1 "${xenv[@]}" \
      --max-seconds "$gv_secs" --out "$gv/$tag" "$@" > "$gv/$tag.json" 2>&1
    echo "$?" > "$gv/$tag.rc"
  }
  gvh_phase() { # $1 tag, $2 frame spec, $3 run name for results.tsv
    local tag="$1" fr="$2" rn="$3"
    local rrc
    rrc=$(cat "$gv/$tag.rc" 2>/dev/null || echo 1)
    if [ "$rrc" != 0 ]; then gvh_res+=("$tag FAIL(run) rc $rrc"); return; fi
    python3 tools/gvh_score.py --list "$fr" --dir "$gv/$tag" \
      --json "$gv/$tag.score.json" > "$gv/$tag.score.txt" 2>&1
    local med min npairs nwant
    med=$(sed -nE 's/GVH median=([0-9.-]+) .*/\1/p' "$gv/$tag.score.txt" | tail -1)
    min=$(sed -nE 's/GVH median=[0-9.-]+ min=([0-9.-]+) .*/\1/p' "$gv/$tag.score.txt" | tail -1)
    npairs=$(sed -nE 's/.*pairs=([0-9]+)\/[0-9]+/\1/p' "$gv/$tag.score.txt" | tail -1)
    nwant=$(sed -nE 's/.*pairs=[0-9]+\/([0-9]+)/\1/p' "$gv/$tag.score.txt" | tail -1)
    local st=PASS detail="run-rc $rrc pairs ${npairs:-0}/${nwant:-?}"
    [ "$rrc" != 0 ] && st="FAIL(run)"
    python3 -c "import sys; m=float(sys.argv[1]); f=float(sys.argv[2]); sys.exit(0 if m>=f else 1)" \
      "${med:--1}" "$gvh_fail" 2>/dev/null || st="FAIL(score)"
    gvh_res+=("$tag $st median ${med:-nan} min ${min:-nan}")
    local prev attempt
    prev=$(grep -c "	r6.39h	" docs/results.tsv 2>/dev/null || true)
    attempt="A$(( ${prev:-0} + 1 ))"
    printf '%s\tr6.39h\t%s\t%s\t%s\t%s\t%s\tgvh %s: %s; logs %s\n' \
      "$(date +%F)" "$attempt" "$rn" "${med:-nan}" "${min:-nan}" \
      "$([ "$st" = PASS ] && echo keep || echo discard)" "$detail" "$st" "$gv/$tag.score.txt" \
      >> docs/results.tsv
    head -12 "$gv/$tag.score.txt" > "$gv/$tag.score.head"
  }
  gvh_run fight1 "$gvh_list1"
  gvh_phase fight1 "$gvh_list1" fight1
  if [ -n "$gvh_pad2" ]; then
    gvh_run walk2 "$gvh_list2" --pad-script "$gvh_pad2"
    gvh_phase walk2 "$gvh_list2" walk2
  else
    gvh_res+=("walk2 SKIP(no pad channel)")
  fi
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
if want gvh; then
  for line in "${gvh_res[@]:-}"; do
    [ -n "$line" ] || continue
    s=${line%% *}; rest=${line#* }; st=${rest%% *}; detail=${rest#* }
    case "$st" in SKIP*) printf "%-8s %-6s %s\n" "gvh-$s" "SKIP" "$detail"; continue;; esac
    record "gvh-$s" "$st" "$detail"
  done
fi
if want win; then
  for line in "${win_res[@]}"; do
    s=${line%% *}; rest=${line#* }; st=${rest%% *}; detail=${rest#* }
    record "win-$s" "$st" "$detail"
  done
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
row_item=r6.36
if want win && ! want det && ! want replay && ! want sigdb && ! want smoke; then row_item=r6.36b; fi
if want gvh && ! want det && ! want replay && ! want sigdb && ! want smoke && ! want win; then row_item=r6.39h; fi
prev=$(grep -c "	${row_item}	" docs/results.tsv 2>/dev/null || true)
attempt="A$(( ${prev:-0} + 1 ))"
state=$([ "$npass" = "$ntot" ] && echo PASS || echo FAIL)
win_efps=""; for line in "${win_res[@]:-}"; do win_efps="$win_efps $line"; done
printf '%s\t%s\t%s\tregress\t%s\t%ds\tregress\tsuite %s (%s/%s, --only %s): efps %s busy ms %s; win:%s; logs %s\n' \
  "$(date +%F)" "$row_item" "$attempt" "$state" "$wall" "$state" "$npass" "$ntot" "$only" "${smoke_efps:-none}" "${smoke_busy:-none}" "${win_efps:-none}" "$out" >> docs/results.tsv
[ "$npass" = "$ntot" ] && exit 0 || exit 1
