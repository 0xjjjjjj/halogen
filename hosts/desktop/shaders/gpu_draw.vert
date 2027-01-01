#version 450
// World polyset: the VU1 0x230 transform on the GPU (docs/native-render.md section 5).
layout(location = 0) in vec3 aPos; // raw s16 position as stored in the packet
layout(location = 1) in vec3 aNrm; // s8 normal
layout(location = 2) in vec2 aUv;  // texels
layout(location = 5) in vec4 aCol; // RGBAQ bytes from the VU lighting (UNORM: 0x80 = 128/255)
// Light rows of GPU-lit draws (instance index 1 + 2 * row): base, vf6-8, vf5, vf15, vf18, vf9-12, (vi13, lit)
layout(std430, set = 0, binding = 0) readonly buffer Rows { vec4 rows[]; } pal;
layout(push_constant) uniform PC
{
    mat4 clip;   // columns = VU rows vf1-vf4
    vec4 row;    // STROW (xyz); w: NDC x offset of the display centre
    vec4 scale;  // x, y: GS pixels to NDC; z: near (reverse Z = near / w); w: NDC y offset
} pc;
layout(location = 0) out vec3 vNrm;
layout(location = 1) out vec2 vUv;
layout(location = 2) out vec4 vCol; // GS scale: 1.0 = 0x80
// engine_draw.cpp emit(): 4 point lights, falloff, N.L for the vi13 lanes, as the EE computed them
vec4 light(int b)
{
    vec4 base = pal.rows[b];
    ivec4 info = floatBitsToInt(pal.rows[b + 11]);
    if (info.y == 0) return vec4(floatBitsToUint(base) & 0xFFu) / 128.0;
    precise vec3 p = (aPos + pc.row.xyz) / 16.0;
    vec3 n = aNrm / 32768.0;
    vec4 lx = pal.rows[b + 1], ly = pal.rows[b + 2], lz = pal.rows[b + 3];
    vec4 off = pal.rows[b + 4], fall = pal.rows[b + 5], floor_ = pal.rows[b + 6];
    precise vec4 att;
    for (int l = 0; l < 4; ++l)
    {
        precise float dx = lx[l] - p.x, dy = ly[l] - p.y, dz = lz[l] - p.z;
        precise float d2 = dx * dx + dy * dy + dz * dz;
        precise float a = max((d2 - off[l]) * fall[l], 0.0);
        if ((info.x & (0x80 >> l)) != 0 && d2 > 0.0)
        {
            precise float k = 255.0 / sqrt(d2);
            precise float dt = (dx * k) * n.x + (dy * k) * n.y + (dz * k) * n.z;
            a *= min(max(dt, floor_[l]), 1.0);
        }
        att[l] = min(a, 1.0);
    }
    precise vec4 v = base;
    for (int l = 0; l < 4; ++l) v += pal.rows[b + 7 + l] * att[l];
    v = clamp(v, 8388608.0, 8388863.0);
    return vec4(floatBitsToUint(v) & 0xFFu) / 128.0;
}
void main()
{
    vec4 c = pc.clip * vec4((aPos + pc.row.xyz) / 16.0, 1.0);
    gl_Position = vec4(c.x * pc.scale.x + pc.row.w * c.w, c.y * pc.scale.y + pc.scale.w * c.w, pc.scale.z, c.w);
    vNrm = aNrm;
    vUv = aUv;
    vCol = gl_InstanceIndex > 0 ? light((gl_InstanceIndex - 1) >> 1) : aCol * (255.0 / 128.0);
}
