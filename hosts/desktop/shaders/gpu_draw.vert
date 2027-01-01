#version 450
// World polyset: the VU1 0x230 transform on the GPU (docs/native-render.md section 5).
layout(location = 0) in vec3 aPos; // raw s16 position as stored in the packet
layout(location = 1) in vec3 aNrm; // s8 normal
layout(location = 2) in vec2 aUv;  // texels
layout(location = 5) in vec4 aCol; // RGBAQ bytes from the VU lighting (UNORM: 0x80 = 128/255)
layout(push_constant) uniform PC
{
    mat4 clip;   // columns = VU rows vf1-vf4
    vec4 row;    // STROW (xyz); w: NDC x offset of the display centre
    vec4 scale;  // x, y: GS pixels to NDC; z: near (reverse Z = near / w); w: NDC y offset
} pc;
layout(location = 0) out vec3 vNrm;
layout(location = 1) out vec2 vUv;
layout(location = 2) out vec4 vCol; // GS scale: 1.0 = 0x80
void main()
{
    vec4 c = pc.clip * vec4((aPos + pc.row.xyz) / 16.0, 1.0);
    gl_Position = vec4(c.x * pc.scale.x + pc.row.w * c.w, c.y * pc.scale.y + pc.scale.w * c.w, pc.scale.z, c.w);
    vNrm = aNrm;
    vUv = aUv;
    vCol = aCol * (255.0 / 128.0);
}
