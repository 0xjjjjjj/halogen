#version 450
// Untextured effects: vertex colour; GS alpha 0x80 = 1.0, FIX replaces As when C = 2.
layout(location = 0) in vec4 vCol;
layout(location = 1) in vec2 vUv;
layout(push_constant) uniform PC { vec4 a; vec4 b; } pc;
layout(location = 0) out vec4 oColor;
void main()
{
    float as = vCol.a * (255.0 / 128.0);
    if (pc.b.w >= 0.0 && as < pc.b.w) discard;
    oColor = vec4(min(vCol.rgb * 2.0, vec3(1.0)), pc.b.z >= 0.0 ? pc.b.z : min(as, 1.0));
}
