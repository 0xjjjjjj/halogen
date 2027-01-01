#version 450
// Effects: GS TFX (MODULATE, DECAL, HIGHLIGHT(2)) and TCC on the vertex colour, 0x80 = 1.0; alpha test.
layout(location = 0) in vec4 vCol;
layout(location = 1) in vec2 vUv;
layout(set = 0, binding = 0) uniform sampler2D uTex;
layout(push_constant) uniform PC { vec4 a; vec4 b; vec4 c; ivec4 m; } pc;
layout(location = 0) out vec4 oColor;
void main()
{
    vec4 f = vCol * (255.0 / 128.0); // GS colour scale: 1.0 = 0x80
    vec3 rgb = f.rgb;
    float as = f.a;
    if ((pc.m.x & 1) != 0)
    {
        vec2 uv = vUv;
        if (pc.m.w > 0)
        { // tile m.z of an m.w x m.w atlas (blob shadow targets), clamped inside the tile
            vec2 hv = 0.5 * float(pc.m.w) / vec2(textureSize(uTex, 0));
            uv = (clamp(uv, hv, 1.0 - hv) + vec2(pc.m.z % pc.m.w, pc.m.z / pc.m.w)) / float(pc.m.w);
        }
        vec4 t = texture(uTex, uv);
        float ta = t.a * (255.0 / 128.0), tc = t.r; // texels keep the GS alpha scale
        int tfx = (pc.m.x >> 2) & 3;
        bool tcc = (pc.m.x & 2) != 0;
        if (tfx == 0) { rgb = t.rgb * f.rgb; as = tcc ? ta * f.a : f.a; }
        else if (tfx == 1) { rgb = t.rgb; as = tcc ? ta : f.a; }
        else { rgb = t.rgb * f.rgb + (tfx == 2 ? vec3(f.a) : vec3(f.a)); as = tcc ? (tfx == 2 ? ta + f.a : ta) : f.a; }
    }
    int atst = pc.m.y; // 0 never .. 7 notequal; FB_ONLY failures still draw, so only reject when it keeps nothing
    if (pc.c.w >= 0.0)
    {
        float r = pc.c.w;
        bool pass = atst == 1 || (atst == 2 && as < r) || (atst == 3 && as <= r) || (atst == 4 && abs(as - r) < 0.004)
                    || (atst == 5 && as >= r) || (atst == 6 && as > r) || (atst == 7 && abs(as - r) >= 0.004);
        if (!pass) discard;
    }
    oColor = vec4(min(rgb, vec3(1.0)), pc.c.z >= 0.0 ? pc.c.z : min(as, 1.0));
}
