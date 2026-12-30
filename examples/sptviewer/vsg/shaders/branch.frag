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
    float hasCanopyShadow;
};
layout(set = 0, binding = 2) uniform sampler2D colourMap;
layout(set = 0, binding = 3) uniform sampler2D normalMap;
layout(set = 0, binding = 4) uniform sampler2D canopyPattern;
layout(set = 0, binding = 5) uniform sampler2D canopyMask;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec3 tangent;
layout(location = 3) in vec3 binormal;
layout(location = 4) in vec2 textureCoordinates;
layout(location = 6) in float shade;
layout(location = 8) in vec4 canopyCoordinates;
layout(location = 9) in vec3 fogPoint;

layout(location = 0) out vec4 outColour;

vec3 normalised(vec3 vector)
{
    float size = length(vector);
    return size > 0.0 ? vector / size : vector;
}

vec3 inTangentSpace(vec3 direction)
{
    return normalised(vec3(dot(tangent, direction), dot(binormal, direction), dot(normal, direction)));
}

float getFogAmount(float fogDistance)
{
    return pow(1.0 - clamp((fogEnd - fogDistance) / (fogEnd - fogStart), 0.0, 1.0), fogPower);
}

void main()
{
    vec4 texel = texture(colourMap, textureCoordinates);
    vec4 normalTexel = texture(normalMap, textureCoordinates);

    vec3 bump = normalised(normalTexel.rgb - 0.5);
    vec3 toCamera = normalised(cameraPosition - position);
    vec3 halfway = normalised(unitVectorToSun + toCamera);
    float facing = dot(bump, inTangentSpace(unitVectorToSun));

    float shine = normalTexel.a * pow(clamp(dot(bump, inTangentSpace(halfway)), 0.0, 1.0), gloss);
    if (facing <= 0.2)
        shine *= max(facing + 0.5, 0.0);

    float mask = hasCanopyShadow * texture(canopyMask, clamp(canopyCoordinates.zw, 0.0, 1.0)).r;
    vec3 shadow = mix(vec3(1.0), texture(canopyPattern, canopyCoordinates.xy).rgb, mask);
    vec3 light = max(ambientColour + sunColour * shadow * clamp(facing, 0.0, 1.0), 0.0);
    vec3 colour = light * texel.rgb * shade + clamp(sunColour * shine * sunHighlightFactor, 0.0, 1.0) * shadow;
    if (hasFog > 0.0)
        colour = mix(colour, fogColour, getFogAmount(length(fogPoint)));
    outColour = vec4(colour, 1.0);
}
