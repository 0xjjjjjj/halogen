#version 450
// HUD pass: positions are NDC (mapped on the CPU from buffer pixels), colour = vertex RGBA / 128
layout(location = 0) in vec2 inPos;
layout(location = 1) in vec2 inUv;
layout(location = 2) in vec4 inColor;
layout(location = 3) in float inMode;
layout(location = 4) in vec4 inRect;
layout(location = 5) in float inGy;
layout(location = 0) out vec4 vColor;
layout(location = 1) out vec2 vUv;
layout(location = 2) flat out int vMode;
layout(location = 3) flat out vec4 vRect;
layout(location = 4) out float vGy;
void main()
{
    vColor = inColor;
    vUv = inUv;
    vMode = int(inMode);
    vRect = inRect;
    vGy = inGy;
    gl_Position = vec4(inPos, 0.0, 1.0);
}
