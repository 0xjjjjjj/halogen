#!/bin/sh

# HALOGEN_GPU_DRAW shaders: GLSL to the embedded SPIR-V header hosts/windows/gpu_draw_spv.h.
set -e
src=hosts/windows/shaders
out=hosts/windows/gpu_draw_spv.h
tmp=$(mktemp -d)
{
    echo "// Generated from shaders/gpu_draw.{vert,frag} by 'make gpudraw-shaders'; do not edit."
    echo "#pragma once"
    echo "#include <cstdint>"
} > "$out"
for pair in vert:Vert frag:Frag; do
    stage=${pair%%:*}
    name=kGpuDraw${pair##*:}
    glslangValidator -V "$src/gpu_draw.$stage" --vn "$name" -o "$tmp/$stage.h" > /dev/null
    grep -E '^[[:space:]]*0x|^const|^};' "$tmp/$stage.h" | sed 's/^const/static const/' >> "$out"
done
echo "wrote $out"
