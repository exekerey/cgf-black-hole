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
uniform float noiseScale;
uniform float layerDepth;
uniform float lensStrength;
uniform float spinSpeed;
uniform float cloudSharpness;
uniform sampler2D starfield;
uniform float envRotation;
uniform float backgroundBoost;

const float PI = 3.14159265359;
const float EPS = 1e-5;

float saturate(float value) {
    return clamp(value, 0.0, 1.0);
}

float hash13(vec3 p) {
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z + 0.1));
}

float noise3d(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    float n000 = hash13(i + vec3(0.0, 0.0, 0.0));
    float n100 = hash13(i + vec3(1.0, 0.0, 0.0));
    float n010 = hash13(i + vec3(0.0, 1.0, 0.0));
    float n110 = hash13(i + vec3(1.0, 1.0, 0.0));
    float n001 = hash13(i + vec3(0.0, 0.0, 1.0));
    float n101 = hash13(i + vec3(1.0, 0.0, 1.0));
    float n011 = hash13(i + vec3(0.0, 1.0, 1.0));
    float n111 = hash13(i + vec3(1.0, 1.0, 1.0));
    vec3 u = f * f * (3.0 - 2.0 * f);
    float n00 = mix(n000, n100, u.x);
    float n10 = mix(n010, n110, u.x);
    float n01 = mix(n001, n101, u.x);
    float n11 = mix(n011, n111, u.x);
    float n0 = mix(n00, n10, u.y);
    float n1 = mix(n01, n11, u.y);
    return mix(n0, n1, u.z);
}

float layeredNoise(vec3 p) {
    float value = 0.0;
    float amp = 0.55;
    float freq = 1.0;
    for (int i = 0; i < 3; ++i) {
        value += amp * noise3d(p * freq);
        freq *= 2.4;
        amp *= 0.45;
    }
    return value;
}

vec3 diskPalette(float radiusNorm) {
    const vec3 inner0 = vec3(1.0, 0.969, 0.8);   // #FFF7CC
    const vec3 inner1 = vec3(1.0, 0.922, 0.541); // #FFEB8A
    const vec3 mid0 = vec3(1.0, 0.702, 0.278);   // #FFB347
    const vec3 mid1 = vec3(1.0, 0.6, 0.2);       // #FF9933
    const vec3 outer0 = vec3(0.8, 0.357, 0.121); // #CC5B1F
    const vec3 outer1 = vec3(0.502, 0.169, 0.043); // #802B0B

    float t = saturate(radiusNorm);
    if (t < 0.33) {
        float local = smoothstep(0.0, 0.33, t);
        return mix(inner0, inner1, local);
    } else if (t < 0.7) {
        float local = smoothstep(0.33, 0.7, t);
        return mix(mid0, mid1, local);
    } else {
        float local = smoothstep(0.7, 1.0, t);
        return mix(outer0, outer1, local);
    }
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

vec3 rotateAroundYAxis(vec3 dir, float angle) {
    float s = sin(angle);
    float c = cos(angle);
    return vec3(dir.x * c + dir.z * s, dir.y, -dir.x * s + dir.z * c);
}

vec2 directionToLatLong(vec3 dir) {
    float u = atan(dir.z, dir.x) / (2.0 * PI) + 0.5;
    float v = acos(clamp(dir.y, -1.0, 1.0)) / PI;
    return vec2(u, v);
}

vec3 sampleEnvironment(vec3 dir) {
    vec3 rotated = rotateAroundYAxis(normalize(dir), envRotation);
    vec2 texCoord = directionToLatLong(rotated);
    vec3 hdr = texture(starfield, texCoord).rgb;
    return hdr * backgroundBoost;
}

vec3 diskColorCore(vec3 hitPos, vec3 dir, float radius, int order, float intensityScale, float tempScale, float haloScaleMul) {
    float normalizedRadius = clamp((radius - diskInner) / (diskOuter - diskInner), 0.0, 1.0);
    vec3 baseColor = diskPalette(normalizedRadius);
    float radiusRatio = max(radius / max(diskInner, 1e-3), 1.0);
    float peakTemp = temp0 * tempScale;
    float temperature = clamp(peakTemp * pow(radiusRatio, -0.75), 2500.0, 15000.0);
    float tempNorm = saturate((temperature - 2500.0) / 12500.0);
    baseColor = mix(vec3(0.78, 0.32, 0.12), baseColor, tempNorm);
    float hotMix = smoothstep(0.0, 0.35, 1.0 - normalizedRadius);
    baseColor = mix(baseColor, vec3(1.0, 0.95, 0.82), hotMix * 0.4);

    vec3 tangent = normalize(vec3(-hitPos.z, 0.0, hitPos.x));
    vec3 view = normalize(-dir);
    float beta = clamp(sqrt(mass / max(radius, diskInner)) * 0.8, 0.0, 0.93);
    float gamma = inversesqrt(max(1e-4, 1.0 - beta * beta));
    float doppler = dot(tangent, view);
    float grav = sqrt(max(1e-4, 1.0 - 2.0 * mass / radius));
    float shift = grav / (gamma * max(1e-3, 1.0 - beta * doppler));
    float dopplerBoost = pow(max(shift, 0.2), 3.0);

    float blueShift = saturate(doppler);
    float redShift = saturate(-doppler);
    vec3 hotHighlight = vec3(1.0, 0.98, 0.9);
    vec3 redHighlight = vec3(0.65, 0.26, 0.08);
    baseColor = mix(baseColor, hotHighlight, blueShift * 0.4);
    baseColor = mix(baseColor, redHighlight, redShift * 0.55);

    float radialFalloff = pow(radiusRatio, -3.0);
    radialFalloff *= smoothstep(diskInner * 0.99, diskInner * 1.04, radius);
    radialFalloff *= exp(-normalizedRadius * 0.95);

    float intensity = radialFalloff * intensityScale;
    intensity *= mix(1.35, 0.45, normalizedRadius);
    intensity *= (0.85 + 0.45 * blueShift);
    intensity *= (0.8 - 0.35 * redShift);
    intensity *= dopplerBoost;

    float filament = 0.85 + 0.3 * sin(radius * 3.5 + time * 3.1 + float(order) * 1.9);
    vec3 color = baseColor * intensity * filament;

    float haloScale = 0.35 * diskInner * haloScaleMul;
    float halo = exp(-pow(hitPos.y / max(haloScale, 1e-3), 2.0));
    vec3 haloTint = mix(baseColor, redHighlight, 0.35);
    color += haloTint * halo * 0.2 * haloScaleMul;

    return color;
}

float sampleCloudLayers(vec3 hitPos, vec3 viewDir, float layerAttenuation) {
    float radius = length(hitPos.xz);
    if (radius < diskInner * 0.95 || radius > diskOuter * 1.05) {
        return 0.0;
    }
    float radialNorm = clamp((radius - diskInner) / (diskOuter - diskInner), 0.0, 1.0);
    vec2 uv = hitPos.xz;
    vec2 radialDir = (radius > EPS) ? uv / radius : vec2(1.0, 0.0);

    float bend = pow(radius / diskOuter, 1.5) * lensStrength;
    uv += radialDir * bend;

    float angle = time * spinSpeed;
    mat2 rot = mat2(cos(angle), -sin(angle), sin(angle), cos(angle));
    uv = rot * uv;

    float accumIntensity = 0.0;
    float accumAlpha = 0.0;
    const int kLayers = 8;
    for (int i = 0; i < kLayers; ++i) {
        float layer = (float(i) / float(kLayers - 1) - 0.5) * layerDepth * layerAttenuation;
        vec3 noisePos = vec3(uv * noiseScale, layer * 1.4) + vec3(0.0, 0.0, time * 0.12 + float(i) * 0.17);
        float n = layeredNoise(noisePos);
        float density = pow(smoothstep(0.25, 0.85, n), cloudSharpness);
        float layerFalloff = exp(-layer * layer * 3.5);
        float radialFalloff = exp(-pow(radialNorm, 1.35) * 3.0);
        float opacity = density * layerFalloff * radialFalloff * 0.35;
        if (opacity <= 1e-4) {
            continue;
        }

        accumIntensity += (1.0 - accumAlpha) * opacity;
        accumAlpha += opacity * (1.0 / float(kLayers));
        if (accumAlpha > 0.98) {
            break;
        }
    }

    float photon = exp(-pow((radius - diskInner * 1.02) / (diskInner * 0.15), 2.0));
    accumIntensity += photon * 0.4 * layerAttenuation;
    return accumIntensity;
}

vec3 diskEmission(vec3 hitPos, vec3 dir, float radius, int order) {
    float tempScale = (order > 1) ? 0.8 : 1.0;
    float intensityScale = (order > 1) ? 0.5 : 1.0;
    vec3 base = diskColorCore(hitPos, dir, radius, order, intensityScale, tempScale, 1.0);
    float wisps = sampleCloudLayers(hitPos, dir, 1.0);
    base *= (1.0 + wisps * 0.4);
    base += vec3(0.35, 0.18, 0.08) * wisps * 0.12;
    return base;
}

vec3 diskFarEmission(vec3 hitPos, vec3 dir, float radius) {
    vec3 liftedHit = hitPos;
    float lift = mix(0.35, 0.9, clamp((radius - diskInner) / (diskOuter - diskInner), 0.0, 1.0));
    liftedHit.y = lift * diskInner;
    vec3 base = diskColorCore(liftedHit, dir, radius, 2, 0.4, 0.85, 1.6);
    base = mix(base, vec3(0.72, 0.32, 0.12), 0.35);
    float wisps = sampleCloudLayers(liftedHit, dir, 0.7);
    base *= (1.0 + wisps * 0.35);
    base += vec3(0.32, 0.15, 0.07) * wisps * 0.1;
    return base;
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
    if (hits == 0) {
        color += backgroundColor(dir) * 0.2;
        color += sampleEnvironment(dir);
    }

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
