#version 450
// Effects (particles): GS-window vertices from the VU output; depth near * Q when Q = 1/w is sent.
layout(location = 0) in vec4 aPos; // x, y: clip / w as on the VU; z: GS Z; w: Q
layout(location = 1) in vec4 aCol; // RGBA, 0x80 = 1.0
layout(location = 2) in vec2 aUv;
layout(push_constant) uniform PC
{
    vec4 a; // sx, sy, near, offY
    vec4 b; // offX, depth from Q (1) or none (0), FIX alpha (< 0: use As), alpha-test ref (< 0: off)
} pc;
layout(location = 0) out vec4 vCol;
layout(location = 1) out vec2 vUv;
void main()
{
    float d = pc.b.y > 0.5 ? clamp(pc.a.z * aPos.w, 0.0, 1.0) : 1.0;
    gl_Position = vec4(aPos.x * pc.a.x + pc.b.x, aPos.y * pc.a.y + pc.a.w, d, 1.0);
    vCol = aCol;
    vUv = aUv;
}
