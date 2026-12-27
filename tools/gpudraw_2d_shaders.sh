#!/bin/sh
# HALOGEN_GPU_DRAW HUD shaders: GLSL to the embedded SPIR-V header hosts/windows/gpu_draw_2d_spv.h.
set -e
src=hosts/windows/shaders
out=hosts/windows/gpu_draw_2d_spv.h
tmp=$(mktemp -d)
{
    echo "// Generated from shaders/gpu_draw_2d.{vert,frag} by tools/gpudraw_2d_shaders.sh; do not edit."
    echo "#pragma once"
    echo "#include <cstdint>"
} > "$out"
for pair in gpu_draw_2d.vert:Vert gpu_draw_2d.frag:Frag; do
    file=${pair%%:*}
    name=kGpuDraw2D${pair##*:}
    glslangValidator -V "$src/$file" --vn "$name" -o "$tmp/$file.h" > /dev/null
    grep -E '^[[:space:]]*0x|^const|^};' "$tmp/$file.h" | sed 's/^const/static const/' >> "$out"
done
echo "wrote $out"
