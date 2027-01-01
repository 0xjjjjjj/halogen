#version 450
// World objects and characters: the VU1 0x210 bone blend on the GPU (docs/native-render.md 3c, 5).
layout(location = 0) in vec3 aPos;    // raw s16 position
layout(location = 1) in vec3 aNrm;    // s8 normal
layout(location = 2) in vec2 aUv;     // texels
layout(location = 3) in vec4 aBone;   // VU data rows of up to 4 palette matrices
layout(location = 4) in vec4 aWeight; // header weights (times scale); x < 0: one bone, weight 1
layout(location = 5) in vec4 aCol;    // RGBAQ bytes from the VU lighting (UNORM: 0x80 = 128/255)
// Also the light rows of GPU-lit draws (instance 1 + 2 * row + env): vf5, vf6-8, vf9-12, (cap, env x, y)
layout(std430, set = 0, binding = 0) readonly buffer Palette { vec4 rows[]; } pal;
layout(push_constant) uniform PC
{
    ivec4 info;  // x: palette index of VU row 0
    vec4 scale;  // x, y: GS pixels to NDC; z: near; w: weight scale (VU qword 1023.y)
    vec4 off;    // x, y: NDC offset of the display centre
} pc;
layout(location = 0) out vec3 vNrm;
layout(location = 1) out vec2 vUv;
layout(location = 2) out vec4 vCol; // GS scale: 1.0 = 0x80
mat4 bone(float r)
{
    int b = pc.info.x + int(r);
    return mat4(pal.rows[b], pal.rows[b + 1], pal.rows[b + 2], pal.rows[b + 3]); // columns = VU rows
}
void main()
{
    precise mat4 m;
    if (aWeight.x < 0.0) m = bone(aBone.x);
    else
    {
        vec4 w = aWeight * pc.scale.w;
        m = bone(aBone.x) * w.x + bone(aBone.y) * w.y + bone(aBone.z) * w.z + bone(aBone.w) * w.w;
    }
    vec4 c = m * vec4(aPos / 16.0, 1.0); // palette rows are already clip space
    gl_Position = vec4(c.x * pc.scale.x + pc.off.x * c.w, c.y * pc.scale.y + pc.off.y * c.w, pc.scale.z, c.w);
    vNrm = mat3(m) * aNrm;
    vUv = aUv;
    vCol = aCol * (255.0 / 128.0);
    if (gl_InstanceIndex > 0)
    { // engine_draw.cpp bones(): rotated normal, 4 directional lights, cap; 0x220 env UV
        int b = (gl_InstanceIndex - 1) >> 1;
        vec3 n = aNrm / 32768.0;
        precise vec3 nr = vec3(m[0].x * n.x + m[1].x * n.y + m[2].x * n.z, m[0].y * n.x + m[1].y * n.y + m[2].y * n.z,
                               m[0].z * n.x + m[1].z * n.y + m[2].z * n.z);
        vec4 k = pal.rows[b + 8];
        precise vec4 d = max(pal.rows[b + 1] * nr.x + pal.rows[b + 2] * nr.y + pal.rows[b + 3] * nr.z, 0.0);
        precise vec4 v = min(pal.rows[b] + (pal.rows[b + 4] * d.x + pal.rows[b + 5] * d.y + pal.rows[b + 6] * d.z +
                                            pal.rows[b + 7] * d.w), k.x);
        vCol = vec4(floatBitsToUint(v) & 0xFFu) / 128.0;
        if (((gl_InstanceIndex - 1) & 1) != 0)
        {
            precise vec2 e = vec2(nr.x * k.y + 524480.0, nr.y * k.z + 524480.0);
            vUv = e - 524288.0;
        }
    }
}
