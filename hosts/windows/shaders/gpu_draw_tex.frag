#version 450
// GS texture function, alpha test and blend input (docs/native-render.md section 5, textures).
layout(location = 0) in vec3 vNrm;
layout(location = 1) in vec2 vUv;
layout(location = 0) out vec4 oColor;
layout(set = 1, binding = 0) uniform sampler2D uTex;
layout(push_constant) uniform PC
{
    layout(offset = 96) ivec4 mode; // x: bit0 tex, bit1 TCC, bits2-3 TFX, bit4 ATE, bit5/6 clamp U/V
    vec4 blend;                     // x: FIX / 128, y: 1 when the blend C is FIX
    ivec4 test;                     // x: ATST, y: AREF, z: AFAIL
} pc;
void main()
{
    vec3 rgb;
    float a; // GS scale: 128 = 1.0
    if ((pc.mode.x & 1) != 0)
    {
        vec2 sz = vec2(textureSize(uTex, 0));
        vec2 uv = vUv / sz;
        vec2 lo = 0.5 / sz, hi = 1.0 - lo;
        if ((pc.mode.x & 32) != 0) uv.x = clamp(uv.x, lo.x, hi.x);
        if ((pc.mode.x & 64) != 0) uv.y = clamp(uv.y, lo.y, hi.y);
        vec4 t = texture(uTex, uv);
        rgb = t.rgb;
        a = (pc.mode.x & 2) != 0 ? t.a * 255.0 : 128.0;
        // MODULATE / HIGHLIGHT with vertex colour 0x80 (unlit) leave the texel; lighting is not on the GPU yet
    }
    else
    {
        float l = length(vNrm) + 1e-6;
        float shade = 0.45 + 0.55 * abs(dot(vNrm / l, normalize(vec3(0.3, 0.4, 0.87))));
        rgb = vec3(0.85, 0.80, 0.72) * shade;
        a = 128.0;
    }
    if ((pc.mode.x & 16) != 0)
    {
        float ai = floor(a + 0.5), r = float(pc.test.y);
        int f = pc.test.x;
        bool pass = f == 1 || (f == 2 && ai < r) || (f == 3 && ai <= r) || (f == 4 && ai == r) ||
                    (f == 5 && ai >= r) || (f == 6 && ai > r) || (f == 7 && ai != r);
        if (!pass && (pc.test.z == 0 || pc.test.z == 2)) discard; // KEEP and ZB_ONLY write no colour
    }
    oColor = vec4(rgb, clamp(pc.blend.y > 0.5 ? pc.blend.x : a / 128.0, 0.0, 1.0));
}
