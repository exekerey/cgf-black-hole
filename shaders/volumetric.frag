#version 410 core

in vec2 vUv;
out vec4 FragColor;

uniform vec2 resolution;
uniform vec3 camPos;
uniform mat3 camBasis;
uniform float fovY;
uniform float mass;
uniform float diskInner;
uniform float diskOuter;
uniform float diskThickness;
uniform float temp0;
uniform float exposure;
uniform float time;
uniform sampler2D starfield;
uniform float envRotation;
uniform float backgroundBoost;

const float PI = 3.14159265359;
const float EPSILON = 1e-5;

// Volumetric parameters
const float SIGMA_T = 1.5;        // Extinction coefficient
const float SIGMA_S = 1.2;        // Scattering coefficient
const float PHASE_G = 0.75;       // Forward scattering (Henyey-Greenstein)
const int MAX_STEPS = 120;        // Ray march steps
const int LIGHT_STEPS = 8;        // Shadow ray steps
const float STEP_SIZE = 0.15;

float saturate(float v) { return clamp(v, 0.0, 1.0); }

// ===== 3D NOISE FOR DENSITY =====
float hash13(vec3 p) {
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float noise3d(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);

    float n000 = hash13(i);
    float n100 = hash13(i + vec3(1, 0, 0));
    float n010 = hash13(i + vec3(0, 1, 0));
    float n110 = hash13(i + vec3(1, 1, 0));
    float n001 = hash13(i + vec3(0, 0, 1));
    float n101 = hash13(i + vec3(1, 0, 1));
    float n011 = hash13(i + vec3(0, 1, 1));
    float n111 = hash13(i + vec3(1, 1, 1));

    float n00 = mix(n000, n100, f.x);
    float n10 = mix(n010, n110, f.x);
    float n01 = mix(n001, n101, f.x);
    float n11 = mix(n011, n111, f.x);
    float n0 = mix(n00, n10, f.y);
    float n1 = mix(n01, n11, f.y);
    return mix(n0, n1, f.z);
}

float fbm3d(vec3 p) {
    float value = 0.0;
    float amplitude = 0.5;
    float frequency = 1.0;
    for (int i = 0; i < 4; i++) {
        value += amplitude * noise3d(p * frequency);
        frequency *= 2.2;
        amplitude *= 0.48;
    }
    return value;
}

// ===== TORUS VOLUME =====
float sdTorus(vec3 p, float R, float r) {
    vec2 q = vec2(length(p.xz) - R, p.y);
    return length(q) - r;
}

bool insideVolume(vec3 p) {
    float radius = length(p.xz);
    return radius >= diskInner && radius <= diskOuter && abs(p.y) <= diskThickness;
}

// ===== DENSITY FIELD =====
float getDensity(vec3 p) {
    if (!insideVolume(p)) return 0.0;

    float radius = length(p.xz);
    float normalizedR = saturate((radius - diskInner) / (diskOuter - diskInner));

    // Radial falloff: denser near inner edge
    float radialDensity = exp(-normalizedR * 2.5) * (1.0 - normalizedR);

    // Vertical falloff: denser at midplane
    float verticalDensity = exp(-abs(p.y) / (diskThickness * 0.4));

    // 3D turbulent noise for cloudy appearance
    float angle = atan(p.z, p.x);
    vec3 rotatedP = vec3(p.x, p.y, p.z);
    float noiseVal = fbm3d(rotatedP * 0.8 + vec3(0.0, 0.0, time * 0.1));

    // Add swirling motion
    float swirl = fbm3d(vec3(angle * 3.0, radius * 0.5, time * 0.15));
    noiseVal = mix(noiseVal, swirl, 0.4);

    // Combine all components
    float density = radialDensity * verticalDensity * (0.4 + 0.6 * noiseVal);
    density *= smoothstep(diskInner * 0.95, diskInner * 1.05, radius);
    density *= smoothstep(diskOuter * 1.05, diskOuter * 0.95, radius);

    return saturate(density) * 2.5;
}

// ===== HENYEY-GREENSTEIN PHASE FUNCTION =====
float phaseHG(float cosTheta, float g) {
    float g2 = g * g;
    float denom = 1.0 + g2 - 2.0 * g * cosTheta;
    return (1.0 - g2) / (4.0 * PI * pow(denom, 1.5));
}

// ===== TEMPERATURE-BASED EMISSION =====
vec3 getEmission(vec3 p) {
    float radius = length(p.xz);
    float normalizedR = saturate((radius - diskInner) / (diskOuter - diskInner));

    // Temperature gradient: hotter near inner rim
    float temp = mix(1.0, 0.2, normalizedR);

    // Color palette: deep red → orange → dim amber
    vec3 innerColor = vec3(1.0, 0.227, 0.0);      // #ff3a00
    vec3 midColor = vec3(1.0, 0.424, 0.078);      // #ff6c14
    vec3 outerColor = vec3(0.502, 0.169, 0.043);  // #802b0b

    vec3 emissionColor;
    if (normalizedR < 0.3) {
        emissionColor = mix(innerColor, midColor, normalizedR / 0.3);
    } else {
        emissionColor = mix(midColor, outerColor, (normalizedR - 0.3) / 0.7);
    }

    // Doppler shift (simple approximation)
    vec3 tangent = normalize(vec3(-p.z, 0.0, p.x));
    vec3 toCamera = normalize(camPos - p);
    float doppler = dot(tangent, toCamera);
    float dopplerFactor = 1.0 + doppler * 0.3;

    return emissionColor * temp * dopplerFactor * 0.8;
}

// ===== SHADOW RAY (LIGHT TRANSMITTANCE) =====
float lightTransmittance(vec3 pos, vec3 lightDir) {
    float transmittance = 1.0;
    vec3 p = pos;
    float stepSize = 0.25;

    for (int i = 0; i < LIGHT_STEPS; i++) {
        p += lightDir * stepSize;
        float density = getDensity(p);
        transmittance *= exp(-density * SIGMA_T * stepSize);
        if (transmittance < 0.01) break;
    }

    return transmittance;
}

// ===== ENVIRONMENT SAMPLING =====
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
    return texture(starfield, texCoord).rgb * backgroundBoost;
}

// ===== VOLUMETRIC RAY MARCHING WITH GRAVITATIONAL LENSING =====
vec3 volumetricRayMarch(vec3 ro, vec3 rd) {
    vec3 lightDir = normalize(vec3(0.5, 0.8, 0.3));  // Light source direction

    float transmittance = 1.0;
    vec3 scatteredLight = vec3(0.0);
    vec3 emittedLight = vec3(0.0);

    // Check for black hole horizon
    float horizon = 2.0 * mass;

    // Ray bending state
    vec3 pos = ro;
    vec3 vel = rd;  // Ray direction (velocity)
    float tMax = 150.0;

    for (int i = 0; i < MAX_STEPS; i++) {
        float radius = length(pos);

        // Check if we hit the horizon
        if (radius < horizon * 1.05) {
            transmittance = 0.0;
            break;
        }

        // Escape condition: far from black hole
        if (radius > tMax) break;

        // Adaptive step size: smaller near black hole and inside volume
        float stepSize = STEP_SIZE;
        if (radius < diskOuter * 1.5) {
            stepSize = STEP_SIZE * 0.5;  // Finer steps near disk
        } else {
            stepSize = STEP_SIZE * 2.0;  // Coarser steps far away
        }

        // GRAVITATIONAL LENSING: Apply acceleration toward black hole
        // Simplified Schwarzschild deflection
        vec3 toCenter = -pos;
        float r = max(radius, horizon + 0.1);

        // Newtonian + relativistic correction: a = -GM/r² * (1 + 3GM/rc²)
        float gravStrength = mass / (r * r);
        float relativisticCorrection = 1.0 + 3.0 * mass / r;
        vec3 acceleration = normalize(toCenter) * gravStrength * relativisticCorrection;

        // Update velocity (bend the ray)
        vel = normalize(vel + acceleration * stepSize);

        // Get density at current position
        float density = getDensity(pos);

        if (density > EPSILON) {
            // Beer's law: transmittance decay
            float extinction = density * SIGMA_T * stepSize;
            float stepTransmittance = exp(-extinction);

            // Emission (self-illumination)
            vec3 emission = getEmission(pos);
            emittedLight += transmittance * emission * density * stepSize * 2.0;

            // Scattering: cast shadow ray toward light
            float lightT = lightTransmittance(pos, lightDir);

            // Phase function for forward scattering
            float cosTheta = dot(vel, lightDir);
            float phase = phaseHG(cosTheta, PHASE_G);

            // Scattered light contribution
            vec3 lightColor = vec3(1.0, 0.9, 0.8) * 3.0;
            vec3 scattering = lightColor * SIGMA_S * density * phase * lightT * stepSize;
            scatteredLight += transmittance * scattering;

            // Update transmittance
            transmittance *= stepTransmittance;

            // Early exit if nearly opaque
            if (transmittance < 0.01) break;
        }

        // March forward with bent ray
        pos += vel * stepSize;
    }

    // Background contribution (with bent ray direction)
    vec3 background = sampleEnvironment(vel);
    vec3 finalColor = emittedLight + scatteredLight + transmittance * background;

    return finalColor;
}

// ===== TONE MAPPING =====
vec3 toneMap(vec3 color) {
    vec3 whitePoint = vec3(1.0, 0.85, 0.7);
    color *= exposure;
    color /= whitePoint;

    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    vec3 mapped = clamp((color * (a * color + b)) / (color * (c * color + d) + e), 0.0, 1.0);
    return pow(mapped, vec3(1.0 / 2.2));
}

void main() {
    vec2 ndc = vUv * 2.0 - 1.0;
    ndc.x *= resolution.x / max(resolution.y, 1.0);
    float tanHalfFov = tan(radians(fovY) * 0.5);
    vec3 rayDir = normalize(camBasis * vec3(ndc.x * tanHalfFov, ndc.y * tanHalfFov, 1.0));

    vec3 radiance = volumetricRayMarch(camPos, rayDir);
    vec3 color = toneMap(radiance);

    FragColor = vec4(color, 1.0);
}
