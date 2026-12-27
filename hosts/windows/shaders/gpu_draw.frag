#version 450
// Untextured: normal shade times a 16-texel UV checker (geometry and UVs visible), times the VU colour.
layout(location = 0) in vec3 vNrm;
layout(location = 1) in vec2 vUv;
layout(location = 2) in vec4 vCol; // 1.0 = 0x80
layout(location = 0) out vec4 oColor;
void main()
{
    float l = length(vNrm) + 1e-6;
    float shade = 0.45 + 0.55 * abs(dot(vNrm / l, normalize(vec3(0.3, 0.4, 0.87))));
    float check = mod(floor(vUv.x / 16.0) + floor(vUv.y / 16.0), 2.0) < 1.0 ? 1.0 : 0.82;
    oColor = vec4(clamp(vec3(0.85, 0.80, 0.72) * shade * check * vCol.rgb, 0.0, 1.0), 1.0);
}
