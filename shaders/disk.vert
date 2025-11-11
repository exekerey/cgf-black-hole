#version 410 core

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec2 inPolar;

uniform mat4 model;
uniform mat4 vp;
uniform vec3 camDir;
uniform vec2 diskRadius;
uniform float lensStrength;

out vec3 vWorldPos;
out vec2 vPolar;
out float vFarSide;

vec2 safeNormalize(vec2 v) {
    float len = length(v);
    if (len < 1e-4) {
        return vec2(1.0, 0.0);
    }
    return v / len;
}

void main() {
    vec3 warped = inPos;
    float radius = length(warped.xz);
    float t = clamp((radius - diskRadius.x) / max(diskRadius.y - diskRadius.x, 1e-4), 0.0, 1.0);

    vec2 radialDir = safeNormalize(warped.xz);
    vec2 camHoriz = safeNormalize(vec2(camDir.x, camDir.z));
    float facing = dot(radialDir, camHoriz);
    float farSide = max(-facing, 0.0);
    float nearSide = max(facing, 0.0);

    float lensLift = lensStrength * pow(farSide, 1.15) * (0.65 + 0.35 * (1.0 - t));
    float wrap = lensStrength * 0.45 * pow(farSide, 2.0) * (1.0 - t);
    float nearDip = lensStrength * 0.25 * pow(nearSide, 1.4) * (0.4 + 0.6 * (1.0 - t));
    warped.y += (lensLift + wrap - nearDip);

    vec4 world = model * vec4(warped, 1.0);
    vWorldPos = world.xyz;
    vPolar = inPolar;
    vFarSide = farSide;
    gl_Position = vp * world;
}
