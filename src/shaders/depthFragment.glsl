#version 440 core

// Input data
layout(location = 0) in float eyeZ;
// Ouput data
layout(location = 0) out float fragColor;

in vec4 gl_FragCoord;

uniform sampler2D splattingTexture;
uniform float particleRadius;

uniform float near;
uniform float far;

void main()
{
    float texValue = texture(splattingTexture, gl_PointCoord).r;

    if (texValue < 0.001)
        discard;
    else
    {
        float particleZ = particleRadius * 255.0/254.0 * (texValue - 1.0/255.0);
        float fullZ = eyeZ - particleZ;
        float luminosity = (fullZ - near) / (far - near);
        fragColor = clamp(luminosity, 0.0, 1.0);
    }
}