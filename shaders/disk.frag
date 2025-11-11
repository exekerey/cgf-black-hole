#version 410 core

in vec3 vWorldPos;
in vec2 vPolar;
in float vFarSide;

out vec4 FragColor;

uniform float time;
uniform vec3 camDir;
uniform vec2 diskRadius;
uniform float orbitalSpeed;
uniform float lensStrength;

float saturate(float value) {
    return clamp(value, 0.0, 1.0);
}

vec2 safeNormalize(vec2 v) {
    float len = length(v);
    if (len < 1e-4) {
        return vec2(1.0, 0.0);
    }
    return v / len;
}

void main() {
    float radius = vPolar.x;
    float angle = vPolar.y;
    float inner = diskRadius.x;
    float outer = diskRadius.y;
    float span = max(outer - inner, 1e-3);
    float radiusNorm = saturate((radius - inner) / span);

    float rotatedAngle = angle - time * orbitalSpeed;
    vec2 radialDir = vec2(cos(angle), sin(angle));
    vec2 tangent = vec2(-radialDir.y, radialDir.x);
    vec2 camHorizontal = safeNormalize(vec2(camDir.x, camDir.z));
    float dopplerView = dot(tangent, camHorizontal);

    float beta = mix(0.62, 0.18, radiusNorm);
    float gamma = inversesqrt(max(1e-3, 1.0 - beta * beta));
    float beaming = pow(clamp(gamma * (1.0 - beta * dopplerView), 0.1, 4.0), -3.0);

    float orbitalFilament = sin(rotatedAngle * 10.0 + radiusNorm * 8.0);
    float highFreq = sin(rotatedAngle * 24.0 - radiusNorm * 28.0);
    float streak = 0.5 + 0.5 * sin(radiusNorm * 90.0 + rotatedAngle * 2.5 + time * 6.0);
    float turbulence = mix(orbitalFilament, highFreq, 0.4 + 0.6 * streak);

    float innerFade = smoothstep(inner * 0.9, inner * 1.04, radius);
    innerFade *= smoothstep(inner * 1.08, inner * 1.16, radius);
    float horizonFade = 1.0 - smoothstep(inner, inner * 1.03, radius);
    float thermal = pow(1.0 - radiusNorm, 1.15);

    vec3 innerColor = vec3(2.8, 1.9, 1.2);
    vec3 midColor = vec3(1.1, 0.45, 0.22);
    vec3 outerColor = vec3(0.25, 0.08, 0.05);
    vec3 color = mix(innerColor, midColor, radiusNorm);
    color = mix(color, outerColor, radiusNorm * radiusNorm);
    color *= (0.5 + 0.5 * thermal);

    float emissive = innerFade * (0.6 + 0.4 * streak) * (0.8 + 0.2 * turbulence);
    emissive *= beaming;

    float photonRingRadius = mix(inner * 1.02, inner * 1.25, radiusNorm);
    float photonBand = exp(-pow((radius - photonRingRadius) * 12.0, 2.0));
    vec3 photonColor = vec3(3.0, 2.1, 1.2);
    color = color * emissive + photonColor * photonBand;

    color.rg *= 1.0 + dopplerView * 0.45;
    color.b *= 1.0 - dopplerView * 0.3;

    float lensGlow = lensStrength * pow(vFarSide, 1.4) * exp(-radiusNorm * 3.0);
    color += vec3(1.4, 1.1, 0.7) * lensGlow;

    float screenFade = exp(-abs(vWorldPos.y) * 3.0);
    color *= 0.85 + 0.15 * screenFade;
    color *= (1.0 - horizonFade * 0.9);

    FragColor = vec4(clamp(color, vec3(0.0), vec3(18.0)), 1.0);
}
