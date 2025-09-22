#version 440 core

uniform mat4 modelview;
uniform mat4 projection;
uniform vec2 screenSize;
uniform float spriteSize;

// Input data
layout(location = 0) in vec4 position;
// Output data
layout(location = 0) out float eyeZ;

void main()
{
    vec4 eyePos = modelview * vec4(vec3(position), 1.0);
    vec4 projVoxel = projection * vec4(spriteSize,spriteSize,eyePos.z,eyePos.w);
    vec2 projSize = screenSize * projVoxel.xy / projVoxel.w;
    gl_PointSize = 0.25 * (projSize.x+projSize.y);
    gl_Position = projection * eyePos;
    eyeZ = -eyePos.z;
}