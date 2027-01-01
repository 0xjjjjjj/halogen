#!/bin/sh
# HALOGEN_GPU_DRAW texture shader: GLSL to hosts/desktop/gpu_draw_tex_spv.h (own header: fewer merges).
set -e
src=hosts/desktop/shaders
out=hosts/desktop/gpu_draw_tex_spv.h
tmp=$(mktemp -d)
{
    echo "// Generated from shaders/gpu_draw_tex.frag by 'make gpudraw-shaders'; do not edit."
    echo "#pragma once"
    echo "#include <cstdint>"
} > "$out"
glslangValidator -V "$src/gpu_draw_tex.frag" --vn kGpuDrawTexFrag -o "$tmp/tex.h" > /dev/null
grep -E '^[[:space:]]*0x|^const|^};' "$tmp/tex.h" | sed 's/^const/static const/' >> "$out"
echo "wrote $out"
