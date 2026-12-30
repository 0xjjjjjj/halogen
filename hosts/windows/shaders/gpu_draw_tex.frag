#version 450
// GS texture function, alpha test and blend input (docs/native-render.md section 5, textures).
layout(location = 0) in vec3 vNrm;
layout(location = 1) in vec2 vUv;
layout(location = 2) in vec4 vCol; // vertex RGBAQ, 1.0 = 0x80
layout(location = 0) out vec4 oColor;
layout(set = 1, binding = 0) uniform sampler2D uTex;
layout(push_constant) uniform PC
{
    // x: bit0 tex, bit1 TCC, bits2-3 TFX, bit4 ATE, bit5/6 clamp U/V, bit7 unlit; y/z/w: ATST, AREF, AFAIL
    layout(offset = 96) ivec4 mode; // 96 + 32 = Granite's 128-byte push block (no room for more)
    vec4 blend;                     // x: FIX / 128, y: 1 when the blend C is FIX, zw: crop origin (texels)
} pc;
void main()
{
    vec3 rgb;
    float a; // GS scale: 128 = 1.0
    vec3 cf = floor(vCol.rgb * 128.0 + 0.5); // vertex colour, 0-255
    float af = floor(vCol.a * 128.0 + 0.5);
    bool unlit = (pc.mode.x & 128) != 0; // HALOGEN_GPU_DRAW_LIGHT=0: texel as is, alpha 0x80 without TCC
    if (unlit) { cf = vec3(128.0); af = 128.0; }
    if ((pc.mode.x & 1) != 0)
    {
        vec2 sz = vec2(textureSize(uTex, 0));
        vec2 uv = (vUv - pc.blend.zw) / sz;
        vec2 lo = 0.5 / sz, hi = 1.0 - lo;
        if ((pc.mode.x & 32) != 0) uv.x = clamp(uv.x, lo.x, hi.x);
        if ((pc.mode.x & 64) != 0) uv.y = clamp(uv.y, lo.y, hi.y);
        vec4 t = texture(uTex, uv);
        vec3 ct = t.rgb * 255.0;
        float at = t.a * 255.0;
        bool tcc = (pc.mode.x & 2) != 0;
        int tfx = unlit ? 0 : (pc.mode.x >> 2) & 3; // GS TFX: 0 MODULATE, 1 DECAL, 2 HIGHLIGHT, 3 HIGHLIGHT2
        vec3 c = tfx == 1 ? ct : floor(ct * cf / 128.0);
        if (tfx >= 2) c += af;
        rgb = clamp(c, 0.0, 255.0) / 255.0;
        a = !tcc ? af : tfx == 0 ? floor(at * af / 128.0) : tfx == 2 ? at + af : at;
        a = min(a, 255.0);
    }
    else
    { // untextured GS primitive: the vertex colour
        rgb = clamp(cf, 0.0, 255.0) / 255.0;
        a = af;
    }
    if ((pc.mode.x & 16) != 0)
    {
        float ai = floor(a + 0.5), r = float(pc.mode.z);
        int f = pc.mode.y;
        bool pass = f == 1 || (f == 2 && ai < r) || (f == 3 && ai <= r) || (f == 4 && ai == r) ||
                    (f == 5 && ai >= r) || (f == 6 && ai > r) || (f == 7 && ai != r);
        if (!pass && (pc.mode.w == 0 || pc.mode.w == 2)) discard; // KEEP and ZB_ONLY write no colour
    }
    oColor = vec4(rgb, clamp(pc.blend.y > 0.5 ? pc.blend.x : a / 128.0, 0.0, 1.0));
}
