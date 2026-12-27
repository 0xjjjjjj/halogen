#!/bin/sh
# HALOGEN_GPU_DRAW effect shaders to hosts/windows/gpu_draw_fx_spv.h (separate from gpu_draw_spv.h).
set -e
src=hosts/windows/shaders
out=hosts/windows/gpu_draw_fx_spv.h
tmp=$(mktemp -d)
{
    echo "// Generated from shaders/gpu_draw_fx.{vert,frag} by 'make gpudraw-shaders'; do not edit."
    echo "#pragma once"
    echo "#include <cstdint>"
} > "$out"
for pair in gpu_draw_fx.vert:FxVert gpu_draw_fx.frag:FxFrag; do
    file=${pair%%:*}
    name=kGpuDraw${pair##*:}
    glslangValidator -V "$src/$file" --vn "$name" -o "$tmp/$file.h" > /dev/null
    grep -E '^[[:space:]]*0x|^const|^};' "$tmp/$file.h" | sed 's/^const/static const/' >> "$out"
done
echo "wrote $out"
