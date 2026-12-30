// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_OSG_SHADERS_HPP
#define SPTVIEWER_OSG_SHADERS_HPP

namespace SptViewer
{
    inline constexpr const char* sPerPixelVertexShader = R"(#version 120
attribute vec3 position;
attribute vec2 textureCoordinates;
attribute vec3 normal;
attribute vec3 tangent;
attribute vec3 binormal;
attribute float shade;
attribute vec4 canopyCoordinates;

varying vec3 worldPosition;
varying vec2 texturePoint;
varying vec3 worldNormal;
varying vec3 worldTangent;
varying vec3 worldBinormal;
varying float pointShade;
varying vec4 canopyPoint;
varying vec3 fogPoint;

void main()
{
    gl_Position = gl_ModelViewProjectionMatrix * vec4(position, 1.0);
    worldPosition = position;
    texturePoint = textureCoordinates;
    worldNormal = normal;
    worldTangent = tangent;
    worldBinormal = binormal;
    pointShade = shade;
    canopyPoint = canopyCoordinates;
    // SptViewer::getFogDistance
    vec4 seen = gl_ModelViewMatrix * vec4(position, 1.0);
    fogPoint = vec3(seen.x * gl_ProjectionMatrix[0][0], seen.y * gl_ProjectionMatrix[1][1], seen.z);
}
)";

    // Spt::shadeBranch in the high range, with the sun alone and the canopy shadow
    inline constexpr const char* sPerPixelFragmentShader = R"(#version 120
uniform sampler2D colourTexture;
uniform sampler2D normalTexture;
uniform sampler2D canopyPattern;
uniform sampler2D canopyMask;
uniform bool hasCanopyShadow;
uniform vec3 cameraPosition;
uniform vec3 ambientColour;
uniform vec3 unitVectorToSun;
uniform vec3 sunColour;
uniform bool hasHighlights;
uniform float gloss;
uniform float sunHighlightFactor;
uniform bool hasFog;
uniform vec3 fogColour;
uniform vec2 fogRange;
uniform float fogPower;

varying vec3 worldPosition;
varying vec2 texturePoint;
varying vec3 worldNormal;
varying vec3 worldTangent;
varying vec3 worldBinormal;
varying float pointShade;
varying vec4 canopyPoint;
varying vec3 fogPoint;

vec3 unit(vec3 v)
{
    float size = length(v);
    return size > 0.0 ? v / size : v;
}

float power(float base, float exponent)
{
    if (exponent == 0.0)
        return 1.0;
    return base > 0.0 ? pow(base, exponent) : 0.0;
}

vec3 inTangentSpace(vec3 direction)
{
    return unit(vec3(dot(worldTangent, direction), dot(worldBinormal, direction), dot(worldNormal, direction)));
}

void main()
{
    vec4 texel = texture2D(colourTexture, texturePoint);
    vec4 bump = texture2D(normalTexture, texturePoint);

    vec3 bumpNormal = unit(bump.rgb - 0.5);
    vec3 halfway = unit(unitVectorToSun + unit(cameraPosition - worldPosition));
    float facing = dot(bumpNormal, inTangentSpace(unitVectorToSun));
    float shine = bump.a * power(clamp(dot(bumpNormal, inTangentSpace(halfway)), 0.0, 1.0), gloss);
    if (facing <= 0.2)
        shine *= max(facing + 0.5, 0.0);

    vec3 shadow = vec3(1.0);
    if (hasCanopyShadow)
    {
        float mask = texture2D(canopyMask, clamp(canopyPoint.zw, 0.0, 1.0)).r;
        shadow = mix(shadow, texture2D(canopyPattern, canopyPoint.xy).rgb, mask);
    }
    vec3 light = max(ambientColour + sunColour * shadow * clamp(facing, 0.0, 1.0), 0.0);
    vec3 colour = light * texel.rgb * pointShade;
    if (hasHighlights)
        colour += clamp(sunColour * shine * sunHighlightFactor, 0.0, 1.0) * shadow;
    if (hasFog)
    {
        float share = clamp((fogRange.y - length(fogPoint)) / (fogRange.y - fogRange.x), 0.0, 1.0);
        colour = mix(colour, fogColour, power(1.0 - share, fogPower));
    }
    gl_FragColor = vec4(colour, 1.0);
}
)";

    inline constexpr const char* sPerVertexVertexShader = R"(#version 120
attribute vec3 position;
attribute vec2 textureCoordinates;
attribute vec3 light;
attribute float fogAmount;

varying vec2 texturePoint;
varying vec3 pointLight;
varying float pointFogAmount;

void main()
{
    gl_Position = gl_ModelViewProjectionMatrix * vec4(position, 1.0);
    texturePoint = textureCoordinates;
    pointLight = light;
    pointFogAmount = fogAmount;
}
)";

    // Spt::shadeLeafOrFrond
    inline constexpr const char* sPerVertexFragmentShader = R"(#version 120
uniform sampler2D colourTexture;
uniform float alphaTest;
uniform float opacity;
uniform float mipmapBias;
uniform bool hasFog;
uniform vec3 fogColour;

varying vec2 texturePoint;
varying vec3 pointLight;
varying float pointFogAmount;

void main()
{
    vec4 texel = texture2D(colourTexture, texturePoint, mipmapBias);
    if (!(texel.a * 255.0 > alphaTest))
        discard;

    vec3 colour = texel.rgb * pointLight;
    if (hasFog)
        colour = mix(colour, fogColour, pointFogAmount);
    gl_FragColor = vec4(colour, opacity);
}
)";
}

#endif
