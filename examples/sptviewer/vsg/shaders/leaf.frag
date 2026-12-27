// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#version 450

layout(set = 0, binding = 0) uniform Lighting
{
    vec3 cameraPosition;
    float gloss;
    vec3 ambientColour;
    float sunHighlightFactor;
    vec3 unitVectorToSun;
    float hasFog;
    vec3 sunColour;
    float fogPower;
    vec3 fogColour;
    float fogStart;
    float fogEnd;
};
layout(set = 0, binding = 1) uniform Part
{
    float alphaTest;
    float opacity;
    float mipmapBias;
};
layout(set = 0, binding = 2) uniform sampler2D colourMap;

layout(location = 4) in vec2 textureCoordinates;
layout(location = 5) in vec3 light;
layout(location = 7) in float fogAmount;

layout(location = 0) out vec4 outColour;

void main()
{
    vec4 texel = texture(colourMap, textureCoordinates, mipmapBias);
    if (!(texel.a * 255.0 > alphaTest))
        discard;
    outColour = vec4(mix(texel.rgb * light, fogColour, hasFog * fogAmount), opacity);
}
