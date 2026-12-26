#!/usr/bin/env bash
# Det boot check for the function grind: overrides on vs HALOGEN_GENERATED_ONLY=1, same binary.
# Usage: tools/grind_det_check.sh [LABEL]   (about 25 minutes; both runs go in parallel and are waited on)
cd "$(dirname "$0")/.." || exit 1
label=${1:-grind}
runs=build-render/runs/grind
mkdir -p "$runs"
stamp=$(date +%Y%m%d-%H%M%S)_$label
out="$runs/$stamp"
mkdir -p "$out"
if ! make -C build-render -j8 halogen-render halogen-grind-replay > "$out/build.txt" 2>&1; then
  echo "BUILD FAILED"; grep -E 'error' "$out/build.txt" | head -15; exit 1
fi
cp build-render/halogen-render "$out/halogen-render"
pads="1000:CROSS,1600:CROSS,2200:CROSS,2800:CROSS,3400:CROSS,4000:CROSS,4600:START"
ranges="1500-1510,4800-4850"
run() {
  tag=$1; shift
  (cd build-render && env "$@" timeout 1500 "../$out/halogen-render" ../bin/disc/SLUS_205.65 --det-every 1 \
    --pad-script "$pads" --dump-frames "../$out/frames_$tag" --dump-frames-ranges "$ranges" \
    > "../$out/run_$tag.log" 2>&1)
}
run ov HALOGEN_GENERATED_ONLY=0 &
p1=$!
run gen HALOGEN_GENERATED_ONLY=1 &
p2=$!
wait $p1; wait $p2
rm -f "$out/halogen-render"
(cd "$out/frames_ov" && md5sum * | sort -k2) > "$out/md5_ov.txt" 2>/dev/null
(cd "$out/frames_gen" && md5sum * | sort -k2) > "$out/md5_gen.txt" 2>/dev/null
n_ov=$(wc -l < "$out/md5_ov.txt"); n_gen=$(wc -l < "$out/md5_gen.txt")
grep -h "\[grind\]" "$out/run_ov.log" "$out/run_gen.log" | head -2
echo "frames dumped: overrides=$n_ov generated=$n_gen (want 124 each: 22 + 102)"
if [ "$n_ov" -gt 0 ] && [ "$n_ov" = "$n_gen" ] && diff -q "$out/md5_ov.txt" "$out/md5_gen.txt" > /dev/null; then
  echo "DET CHECK PASS: all $n_ov frame hashes identical ($out)"
  exit 0
fi
echo "DET CHECK FAIL ($out); first differing frames:"
diff "$out/md5_ov.txt" "$out/md5_gen.txt" | head -6
exit 1
