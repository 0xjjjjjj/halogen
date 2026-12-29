#version 450
// mode: bit0 textured, bit1 TCC, bits2-3 TFX, bit4 sharp; texels keep the GS alpha scale (0x80 = 1.0)
layout(location = 0) in vec4 vColor;
layout(location = 1) in vec2 vUv;
layout(location = 2) flat in int vMode;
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
    vec4 c = vColor;
    if ((vMode & 1) != 0)
    {
        vec4 t = texture(uTex, (vMode & 16) != 0 ? sharpUv(vUv) : vUv);
        float ta = t.a * 255.0 / 128.0;
        int tfx = (vMode >> 2) & 3;
        bool tcc = (vMode & 2) != 0;
        if (tfx == 1) c = vec4(t.rgb, tcc ? ta : c.a);
        else c = vec4(t.rgb * c.rgb, tcc ? ta * c.a : c.a);
    }
    outColor = clamp(c, 0.0, 1.0);
}
