#version 450
// Effects (particles): GS-window vertices from the VU output; depth near / w from the GS Z (zA, zB).
layout(location = 0) in vec4 aPos; // x, y: clip / w as on the VU; z: GS Z (24 bit); w: Q
layout(location = 1) in vec4 aCol; // RGBA, 0x80 = 1.0
layout(location = 2) in vec2 aUv;  // FST: texels; else S, T
layout(push_constant) uniform PC
{
    vec4 a; // sx, sy, offX, offY
    vec4 b; // zA, zB, near, depth on (1)
    vec4 c; // texture w, h, FIX alpha (< 0: use As), alpha-test ref (< 0: off)
    ivec4 m; // bit0 textured, bit1 TCC, bits2-3 TFX, bit4 FST, bit5 STQ per pixel; m.y ATST; m.zw atlas tile
} pc;
layout(location = 0) out vec4 vCol;
layout(location = 1) out vec2 vUv;
void main()
{
    float d = 1.0;
    if (pc.b.w > 0.5 && pc.b.y != 0.0) d = clamp(pc.b.z * (aPos.z - pc.b.x) / pc.b.y, 0.0, 1.0);
    gl_Position = vec4(aPos.x * pc.a.x + pc.a.z, aPos.y * pc.a.y + pc.a.w, d, 1.0);
    vCol = aCol;
    if ((pc.m.x & 16) != 0) vUv = aUv / max(pc.c.xy, vec2(1.0));
    else vUv = aUv / (aPos.w != 0.0 ? aPos.w : 1.0);
    // clip w = 1 / Q: the rasterizer then divides S and T by Q per pixel, as the GS does
    if ((pc.m.x & 32) != 0 && aPos.w > 0.0) gl_Position *= 1.0 / aPos.w;
}
