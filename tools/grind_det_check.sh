#!/usr/bin/env bash
# Det boot check for the function grind: overrides on vs HALOGEN_GENERATED_ONLY=1, same binary.
# Usage: tools/grind_det_check.sh [LABEL]   (about 25 minutes; both runs go in parallel and are waited on)
# Dump windows come from $GRIND_DET_RANGES when set; the default covers the old
# 1500-1510/4800-4850 windows plus the f1600-1700 blind spot (an owner regression at
# f1673 was invisible to the old windows) and sparse probes across 1511-4799.
cd "$(dirname "$0")/.." || exit 1
# macOS has no coreutils timeout: SIGTERM after N s and exit 124, as GNU timeout does.
command -v timeout > /dev/null || timeout() { perl -e '$t = shift; $p = fork; if (!$p) { exec @ARGV or die "exec: $!\n" } $hit = 0; $SIG{ALRM} = sub { $hit = 1; kill "TERM", $p }; alarm $t; waitpid $p, 0; exit($hit ? 124 : ($? & 127) ? 128 + ($? & 127) : $? >> 8)' "$@"; }
label=${1:-grind}
bd=${HALOGEN_BUILD_DIR:-build-render}  # one level deep: runs use ../ paths
runs=$bd/runs/grind
mkdir -p "$runs"
stamp=$(date +%Y%m%d-%H%M%S)_$label
out="$runs/$stamp"
mkdir -p "$out"
if ! cmake --build "$bd" -j8 --target halogen-render halogen-grind-replay > "$out/build.txt" 2>&1; then
  echo "BUILD FAILED"; grep -E 'error' "$out/build.txt" | head -15; exit 1
fi
cp "$bd/halogen-render" "$out/halogen-render"
pads="1000:CROSS,1600:CROSS,2200:CROSS,2800:CROSS,3400:CROSS,4000:CROSS,4600:START"
ranges=${GRIND_DET_RANGES:-"1500-1510,1600-1700,1850-1850,2150-2150,2450-2450,2750-2750,3050-3050,3350-3350,3650-3650,3950-3950,4250-4250,4550-4550,4800-4850"}
run() {
  tag=$1; shift
  (cd "$bd" && timeout 1500 env "$@" "../$out/halogen-render" ../bin/disc/SLUS_205.65 --det-every 1 \
    --pad-script "$pads" --dump-frames "../$out/frames_$tag" --dump-frames-ranges "$ranges" \
    > "../$out/run_$tag.log" 2>&1)
}
run ov HALOGEN_GENERATED_ONLY=0 &
p1=$!
run gen HALOGEN_GENERATED_ONLY=1 &
p2=$!
wait $p1; wait $p2
rm -f "$out/halogen-render"
(cd "$out/frames_ov" && md5sum * | LC_ALL=C sort -k2) > "$out/md5_ov.txt" 2>/dev/null
(cd "$out/frames_gen" && md5sum * | LC_ALL=C sort -k2) > "$out/md5_gen.txt" 2>/dev/null
n_ov=$(wc -l < "$out/md5_ov.txt"); n_gen=$(wc -l < "$out/md5_gen.txt")
grep -h "\[grind\]" "$out/run_ov.log" "$out/run_gen.log" | head -2
want=$(echo "$ranges" | awk -F, '{t=0; for(i=1;i<=NF;i++){split($i,a,"-"); t+=a[2]-a[1]+1} print t}')
echo "frames dumped: overrides=$n_ov generated=$n_gen (want $want each)"
if [ "$n_ov" -gt 0 ] && [ "$n_ov" = "$n_gen" ] && diff -q "$out/md5_ov.txt" "$out/md5_gen.txt" > /dev/null; then
  echo "DET CHECK PASS: all $n_ov frame hashes identical ($out)"
  exit 0
fi
echo "DET CHECK FAIL ($out); first differing frames:"
diff "$out/md5_ov.txt" "$out/md5_gen.txt" | head -6
exit 1
