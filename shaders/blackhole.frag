#version 410 core

in vec2 vUv;

out vec4 FragColor;

uniform vec2 resolution;
uniform vec3 camPos;
uniform mat3 camBasis;
uniform float fovY;          // degrees
uniform float mass;
uniform float diskInner;
uniform float diskOuter;
uniform float temp0;
uniform float exposure;
uniform float time;
uniform int maxSteps;
uniform int maxHits;
uniform float stepScale;

const float PI = 3.14159265359;
const float EPS = 1e-5;

float saturate(float value) {
    return clamp(value, 0.0, 1.0);
}

vec3 planckApprox(float temperature) {
    const float minT = 2000.0;
    const float maxT = 12000.0;
    float t = clamp((temperature - minT) / (maxT - minT), 0.0, 1.0);
    vec3 c0 = vec3(1.0, 0.988, 0.92);     // blinding white-yellow
    vec3 c1 = vec3(1.0, 0.83, 0.28);      // golden
    vec3 c2 = vec3(1.0, 0.59, 0.2);       // orange
    vec3 c3 = vec3(0.72, 0.36, 0.16);     // burnt amber
    vec3 c4 = vec3(0.22, 0.11, 0.05);     // deep brown

    vec3 warm = mix(c0, c1, smoothstep(0.0, 0.35, t));
    vec3 mid = mix(c2, c3, smoothstep(0.35, 0.75, t));
    vec3 cool = mix(c3, c4, smoothstep(0.75, 1.0, t));

    vec3 color = mix(warm, mid, smoothstep(0.2, 0.6, t));
    color = mix(color, cool, smoothstep(0.6, 1.0, t));
    return color;
}

vec3 toneMap(vec3 color) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    color *= exposure;
    vec3 mapped = clamp((color * (a * color + b)) / (color * (c * color + d) + e), 0.0, 1.0);
    return pow(mapped, vec3(1.0 / 2.2));
}

vec3 diskColorCore(vec3 hitPos, vec3 dir, float radius, int order, float intensityScale, float tempScale, float haloScaleMul) {
    float normalizedRadius = clamp((radius - diskInner) / (diskOuter - diskInner), 0.0, 1.0);
    float temperature = temp0 * pow(radius / diskInner, -0.75) * tempScale;
    vec3 baseColor = planckApprox(temperature);

    vec3 tangent = normalize(vec3(-hitPos.z, 0.0, hitPos.x));
    vec3 view = normalize(-dir);
    float beta = clamp(sqrt(mass / max(radius, diskInner)) * 0.8, 0.0, 0.93);
    float gamma = inversesqrt(max(1e-4, 1.0 - beta * beta));
    float doppler = dot(tangent, view);
    float grav = sqrt(max(1e-4, 1.0 - 2.0 * mass / radius));
    float shift = grav / (gamma * max(1e-3, 1.0 - beta * doppler));
    float dopplerBoost = pow(max(shift, 1e-3), 3.0);

    float blueShift = saturate(doppler);
    float redShift = saturate(-doppler);
    baseColor.rg *= 1.0 + 0.55 * blueShift;
    baseColor.b *= 1.0 + 0.35 * blueShift;
    baseColor.r *= 1.0 + 0.45 * redShift;
    baseColor.gb *= 1.0 - 0.35 * redShift;

    float intensity = 1.2 * pow(diskInner / max(radius, diskInner), 3.0) * intensityScale;
    intensity *= exp(-normalizedRadius * 1.4);
    intensity *= smoothstep(diskInner * 0.98, diskInner * 1.02, radius);

    float filament = 0.6 + 0.4 * sin(radius * 3.5 + time * 3.1 + float(order) * 1.9);
    vec3 color = baseColor * intensity * dopplerBoost * filament;

    float haloScale = 0.35 * diskInner * haloScaleMul;
    float halo = exp(-pow(hitPos.y / max(haloScale, 1e-3), 2.0));
    color += baseColor * halo * 0.45 * intensity * haloScaleMul;

    return color;
}

vec3 diskEmission(vec3 hitPos, vec3 dir, float radius, int order) {
    float tempScale = (order > 1) ? 0.8 : 1.0;
    float intensityScale = (order > 1) ? 0.5 : 1.0;
    return diskColorCore(hitPos, dir, radius, order, intensityScale, tempScale, 1.0);
}

vec3 diskFarEmission(vec3 hitPos, vec3 dir, float radius) {
    vec3 liftedHit = hitPos;
    float lift = mix(0.35, 0.9, clamp((radius - diskInner) / (diskOuter - diskInner), 0.0, 1.0));
    liftedHit.y = lift * diskInner;
    return diskColorCore(liftedHit, dir, radius, 2, 0.5, 0.8, 1.6);
}

vec3 backgroundColor(vec3 dir) {
    float horizon = saturate(dir.y * 0.5 + 0.5);
    vec3 dusk = vec3(0.02, 0.025, 0.03);
    vec3 zenith = vec3(0.001, 0.002, 0.003);
    return mix(dusk, zenith, horizon);
}

vec3 renderRay(vec3 origin, vec3 dir) {
    float step = stepScale;
    vec3 pos = origin;
    vec3 prevPos = pos;
    vec3 color = vec3(0.0);
    float minRadius = length(pos);
    float horizon = 2.02 * mass;
    float photonImpact = sqrt(27.0) * mass;
    float impact = length(cross(origin, dir));

    float signY = pos.y;
    int hits = 0;

    for (int i = 0; i < maxSteps; ++i) {
        float radius = length(pos);
        minRadius = min(minRadius, radius);
        if (radius <= horizon) {
            break;
        }

        vec3 acc = -mass * pos / pow(radius, 3.0);
        float correction = 1.0 + 3.0 * mass / radius;
        acc *= correction;
        dir = normalize(dir + acc * step);

        prevPos = pos;
        pos += dir * step;

        if ((signY > 0.0 && pos.y <= 0.0) || (signY < 0.0 && pos.y >= 0.0)) {
            float lerpT = signY / (signY - pos.y);
            vec3 hit = mix(prevPos, pos, clamp(lerpT, 0.0, 1.0));
            float radiusHit = length(hit.xz);
            if (radiusHit >= diskInner && radiusHit <= diskOuter) {
                hits += 1;
                color += diskEmission(hit, dir, radiusHit, hits);
                if (hits == 1) {
                    color += diskFarEmission(hit, dir, radiusHit);
                }
                if (hits >= maxHits) {
                    break;
                }
            }
        }
        signY = pos.y;
        step = mix(0.02, stepScale, saturate((radius - horizon) / (diskOuter * 0.5)));
    }

    float photonBand = exp(-pow((impact - photonImpact) / (0.12 * photonImpact), 2.0));
    photonBand *= smoothstep(0.0, 1.0, 1.0 - minRadius / (3.5 * mass));
    color += vec3(2.2, 1.6, 1.0) * photonBand;
    color += backgroundColor(dir) * 0.2;

    return color;
}

void main() {
    vec2 ndc = vUv * 2.0 - 1.0;
    ndc.x *= resolution.x / max(resolution.y, 1.0);
    float tanHalfFov = tan(radians(fovY) * 0.5);
    vec3 dir = normalize(camBasis * vec3(ndc.x * tanHalfFov, ndc.y * tanHalfFov, 1.0));

    float impact = length(cross(camPos, dir));
    float shadowImpact = sqrt(27.0) * mass;
    vec3 color = renderRay(camPos, dir);
    FragColor = vec4(toneMap(color), 1.0);
}
