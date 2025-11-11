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

vec3 kelvinToRGB(float kelvin) {
    float temp = kelvin * 0.01;
    float r, g, b;
    if (temp <= 66.0) {
        r = 1.0;
        g = clamp(0.3900815787690196 * log(temp) - 0.6318414437886275, 0.0, 1.0);
    } else {
        float t = temp - 60.0;
        r = clamp(1.292936186062745 * pow(t, -0.1332047592), 0.0, 1.0);
        g = clamp(1.129890860895294 * pow(t, -0.0755148492), 0.0, 1.0);
    }
    if (temp >= 66.0) {
        b = 1.0;
    } else if (temp <= 19.0) {
        b = 0.0;
    } else {
        b = clamp(0.5432067891101961 * log(temp - 10.0) - 1.19625408914, 0.0, 1.0);
    }
    return vec3(r, g, b);
}

vec3 toneMap(vec3 color) {
    vec3 mapped = vec3(1.0) - exp(-color * exposure);
    return pow(mapped, vec3(1.0 / 2.2));
}

vec3 diskEmission(vec3 hitPos, vec3 dir, float radius, int order) {
    float normalizedRadius = clamp((radius - diskInner) / (diskOuter - diskInner), 0.0, 1.0);
    float temperature = temp0 * pow(radius / diskInner, -0.75);
    temperature = clamp(temperature, 1500.0, 15000.0);

    vec3 tangent = normalize(vec3(-hitPos.z, 0.0, hitPos.x));
    vec3 view = normalize(-dir);
    float beta = clamp(sqrt(mass / max(radius, diskInner)) * 0.7, 0.0, 0.92);
    float gamma = inversesqrt(max(1e-4, 1.0 - beta * beta));
    float doppler = dot(tangent, view);
    float grav = sqrt(max(1e-4, 1.0 - 2.0 * mass / radius));
    float g = grav / (gamma * (1.0 - beta * doppler));
    float intensity = pow(max(g, 1e-3), 3.0);

    vec3 baseColor = kelvinToRGB(temperature * g);
    float blueShift = saturate(doppler);
    float redShift = saturate(-doppler);
    baseColor.rg *= 1.0 + 0.45 * blueShift;
    baseColor.b *= 1.0 + 0.25 * blueShift;
    baseColor.r *= 1.0 + 0.4 * redShift;
    baseColor.gb *= 1.0 - 0.3 * redShift;

    float radialFade = pow(radius / diskInner, -0.6);
    radialFade *= smoothstep(diskInner * 1.02, diskInner * 1.08, radius);
    radialFade *= exp(-normalizedRadius * 0.6);
    float orderFalloff = exp(-float(order - 1) * 0.4);

    float filament = 0.55 + 0.45 * sin(radius * 3.3 + time * 2.5 + float(order) * 1.7);
    return baseColor * intensity * radialFade * orderFalloff * filament;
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
            return vec3(0.0);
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
    if (impact < shadowImpact * 0.98) {
        FragColor = vec4(vec3(0.0), 1.0);
        return;
    }

    vec3 color = renderRay(camPos, dir);
    FragColor = vec4(toneMap(color), 1.0);
}
