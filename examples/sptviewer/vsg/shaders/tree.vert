// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#version 450

layout(push_constant) uniform Matrices
{
    mat4 eyeToClip;
    mat4 worldToEye;
};

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec3 tangent;
layout(location = 3) in vec3 binormal;
layout(location = 4) in vec2 textureCoordinates;
layout(location = 5) in vec3 light;
layout(location = 6) in float shade;
layout(location = 7) in float fogAmount;
layout(location = 8) in vec4 canopyCoordinates;

layout(location = 0) out vec3 outPosition;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outTangent;
layout(location = 3) out vec3 outBinormal;
layout(location = 4) out vec2 outTextureCoordinates;
layout(location = 5) out vec3 outLight;
layout(location = 6) out float outShade;
layout(location = 7) out float outFogAmount;
layout(location = 8) out vec4 outCanopyCoordinates;
layout(location = 9) out vec3 outFogPoint;

void main()
{
    vec4 seen = worldToEye * vec4(position, 1.0);
    gl_Position = eyeToClip * seen;
    outFogPoint = vec3(seen.x * eyeToClip[0][0], seen.y * eyeToClip[1][1], seen.z); // SptViewer::getFogDistance
    outPosition = position;
    outNormal = normal;
    outTangent = tangent;
    outBinormal = binormal;
    outTextureCoordinates = textureCoordinates;
    outLight = light;
    outShade = shade;
    outFogAmount = fogAmount;
    outCanopyCoordinates = canopyCoordinates;
}
