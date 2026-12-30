#version 450
// mode: bit0 textured, bit1 TCC, bits2-3 TFX, bit4 sharp, bit5 clamp to vRect, bit6 SCANMSK, bit7 odd; texels keep the GS alpha scale (0x80 = 1.0)
layout(location = 0) in vec4 vColor;
layout(location = 1) in vec2 vUv;
layout(location = 2) flat in int vMode;
layout(location = 3) flat in vec4 vRect;
layout(location = 4) in float vGy; // HUD buffer row (GS pixels), for SCANMSK
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform sampler2D uTex;

// Nearest texels at a non-integer scale without uneven widths: flat interiors, one-pixel linear edges
vec2 sharpUv(vec2 uv)
{
    vec2 size = vec2(textureSize(uTex, 0));
    vec2 texel = uv * size;
    vec2 scale = max(1.0 / max(fwidth(texel), vec2(1e-6)), vec2(1.0));
    vec2 range = 0.5 - 0.5 / scale;
    vec2 d = fract(texel) - 0.5;
    vec2 f = (d - clamp(d, -range, range)) * scale + 0.5;
    return (floor(texel) + f) / size;
}

void main()
{
    float row = floor(vGy);
    if ((vMode & 64) != 0 && (int(row) & 1) == ((vMode >> 7) & 1))
        discard; // the GS row parity this prim never draws
    vec4 c = vColor;
    if ((vMode & 1) != 0)
    {
        vec2 uv0 = vUv;
        if ((vMode & 64) != 0)
        { // one texel row per GS row, as the GS samples it: the woven halves stay aligned at any offset
            float dgy = dFdy(vGy);
            if (abs(dgy) > 1e-6) uv0 += dFdy(vUv) / dgy * (row + 0.5 - vGy);
        }
        vec2 uv = (vMode & 16) != 0 ? sharpUv(uv0) : uv0;
        if ((vMode & 32) != 0)
        { // filtering stays inside the texels the GS reads for this prim (atlas neighbours, borders)
            vec2 size = vec2(textureSize(uTex, 0)), lo = vRect.xy * size + 0.5, hi = vRect.zw * size - 0.5;
            uv = clamp(uv * size, lo, max(lo, hi)) / size;
        }
        vec4 t = texture(uTex, uv);
        float ta = t.a * 255.0 / 128.0;
        int tfx = (vMode >> 2) & 3;
        bool tcc = (vMode & 2) != 0;
        if (tfx == 1) c = vec4(t.rgb, tcc ? ta : c.a);
        else c = vec4(t.rgb * c.rgb, tcc ? ta * c.a : c.a);
    }
    outColor = clamp(c, 0.0, 1.0);
}
