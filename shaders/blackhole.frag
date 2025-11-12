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
    // Volumetric plasma gradient: deep red → orange → dim amber
    // #ff2600 → #ff7a00 → #b22a00 with zone-specific colors
    const vec3 innerRim = vec3(1.0, 0.227, 0.0);      // #ff3a00 - orange-red (inner rim)
    const vec3 midDisk = vec3(1.0, 0.424, 0.078);     // #ff6c14 - deep orange
    const vec3 outerEdge = vec3(0.502, 0.169, 0.043); // #802b0b - dim red-brown
    const vec3 farArches = vec3(0.694, 0.173, 0.055); // #b12c0e - reddish (far side)
    const vec3 black = vec3(0.0);

    float t = saturate(radiusNorm);

    if (t < 0.25) {
        // Inner rim → mid disk
        return mix(innerRim, midDisk, t / 0.25);
    } else if (t < 0.7) {
        // Mid disk → outer edge
        return mix(midDisk, outerEdge, (t - 0.25) / 0.45);
    } else {
        // Outer edge → black fade
        return mix(outerEdge, black, (t - 0.7) / 0.3);
    }
}

vec3 toneMap(vec3 color) {
    // Warm white-point to preserve orange saturation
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

    // Reduce Planck LUT influence to 0.15 (was higher)
    float peakTemp = temp0 * tempScale;
    float temperature = clamp(peakTemp * pow(radiusRatio, -0.75), 2500.0, 15000.0);
    float tempNorm = saturate((temperature - 2500.0) / 12500.0);
    vec3 planckTint = vec3(1.0, 0.4, 0.1);  // Keep it red/orange, not white
    baseColor = mix(baseColor, planckTint, tempNorm * 0.15);  // Only 15% Planck influence

    // Volumetric thickness falloff: exp(-abs(y)/H) where H ≈ 0.25 × diskInner
    float H = 0.25 * diskInner;
    float volumetricFalloff = exp(-abs(hitPos.y) / max(H, 1e-3));

    vec3 tangent = normalize(vec3(-hitPos.z, 0.0, hitPos.x));
    vec3 view = normalize(-dir);
    float beta = clamp(sqrt(mass / max(radius, diskInner)) * 0.8, 0.0, 0.93);
    float gamma = inversesqrt(max(1e-4, 1.0 - beta * beta));
    float doppler = dot(tangent, view);
    float grav = sqrt(max(1e-4, 1.0 - 2.0 * mass / radius));
    float shift = grav / (gamma * max(1e-3, 1.0 - beta * doppler));
    float dopplerBoost = pow(max(shift, 0.2), 3.0);

    // Doppler asymmetry: +50% approaching, -30% receding
    float approaching = saturate(doppler);
    float receding = saturate(-doppler);
    vec3 approachTint = vec3(1.0, 0.424, 0.078);  // Stay in orange range
    vec3 recedeTint = vec3(0.694, 0.173, 0.055);  // Reddish #b12c0e
    baseColor = mix(baseColor, approachTint, approaching * 0.3);  // Hue preservation
    baseColor = mix(baseColor, recedeTint, receding * 0.25);

    float dopplerBrightness = 1.0 + approaching * 0.5 - receding * 0.3;

    // Brightness falloff r^-3.5 for stronger center contrast
    float radialFalloff = pow(radiusRatio, -3.5);
    radialFalloff *= smoothstep(diskInner * 0.98, diskInner * 1.03, radius);
    radialFalloff *= exp(-normalizedRadius * 1.1);

    float intensity = radialFalloff * intensityScale * volumetricFalloff;
    intensity *= mix(1.5, 0.25, normalizedRadius);  // Peak near photon ring
    intensity *= dopplerBrightness;
    intensity *= dopplerBoost * 0.7;  // Reduce overall boost slightly
    intensity *= 1.4;  // Overall brighten to counter stronger opacity

    // Subtle turbulence filaments
    float filament = 0.9 + 0.2 * sin(radius * 3.5 + time * 3.1 + float(order) * 1.9);
    vec3 color = baseColor * intensity * filament;

    // Soft vertical halo for thickness
    float haloScale = 0.4 * diskInner * haloScaleMul;
    float halo = exp(-pow(hitPos.y / max(haloScale, 1e-3), 2.0));
    vec3 haloTint = mix(baseColor, recedeTint, 0.3);
    color += haloTint * halo * 0.05 * haloScaleMul * volumetricFalloff;  // Reduce glow to sharpen silhouette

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

    // Slow rotation for cotton-like gaseous swirls
    float angle = time * spinSpeed * 0.6;  // Slower rotation
    mat2 rot = mat2(cos(angle), -sin(angle), sin(angle), cos(angle));
    uv = rot * uv;

    float accumIntensity = 0.0;
    float accumAlpha = 0.0;
    const int kLayers = 5;
    for (int i = 0; i < kLayers; ++i) {
        float layerSpread = mix(0.35, 0.7, radialNorm);
        float layer = (float(i) / float(kLayers - 1) - 0.5) * layerDepth * layerAttenuation * layerSpread;

        vec3 noisePos = vec3(uv * noiseScale * 0.65, layer * 1.05);
        noisePos += vec3(0.0, 0.0, time * 0.07 + float(i) * 0.1);
        float coarse = layeredNoise(noisePos);
        float detail = layeredNoise(noisePos * 1.8 + vec3(0.0, 0.0, time * 0.15));
        float n = mix(coarse, detail, 0.4);

        float density = pow(smoothstep(0.35, 0.9, n), cloudSharpness * 0.9);
        float layerFalloff = exp(-layer * layer * 3.4);
        float radialFalloff = exp(-pow(radialNorm, 1.05) * 3.0);
        float detailBoost = mix(0.8, 1.15, smoothstep(0.45, 0.85, detail));

        float opacity = density * layerFalloff * radialFalloff * detailBoost * 0.12;
        if (opacity <= 1e-4) {
            continue;
        }

        accumIntensity += (1.0 - accumAlpha) * opacity;
        accumAlpha += opacity * (0.7 / float(kLayers));
        if (accumAlpha > 0.68) {
            break;
        }
    }

    return accumIntensity;
}

vec3 diskEmission(vec3 hitPos, vec3 dir, float radius, int order) {
    float tempScale = (order > 1) ? 0.8 : 1.0;
    float intensityScale = (order > 1) ? 0.5 : 1.0;
    vec3 base = diskColorCore(hitPos, dir, radius, order, intensityScale, tempScale, 1.0);

    // Cotton-like gaseous texture
    float wisps = sampleCloudLayers(hitPos, dir, 1.0);
    float crispWisps = pow(wisps, 1.35);
    base *= (1.0 + crispWisps * 0.14);
    base += vec3(1.0, 0.424, 0.078) * crispWisps * 0.07;

    return base;
}

vec3 diskFarEmission(vec3 hitPos, vec3 dir, float radius) {
    vec3 liftedHit = hitPos;
    float lift = mix(0.35, 0.9, clamp((radius - diskInner) / (diskOuter - diskInner), 0.0, 1.0));
    liftedHit.y = lift * diskInner;

    // Far-side arcs: ×0.4 brightness, slightly redder
    vec3 base = diskColorCore(liftedHit, dir, radius, 2, 0.4, 0.85, 1.4);

    // Tint toward #b12c0e reddish for gravitational redshift
    base = mix(base, vec3(0.694, 0.173, 0.055), 0.35);

    float wisps = sampleCloudLayers(liftedHit, dir, 0.7);
    float crispWisps = pow(wisps, 1.35);
    base *= (1.0 + crispWisps * 0.11);
    base += vec3(0.694, 0.173, 0.055) * crispWisps * 0.055;

    return base;
}

vec3 backgroundColor(vec3 dir) {
    float horizon = saturate(dir.y * 0.5 + 0.5);
    vec3 dusk = vec3(0.02, 0.025, 0.03);
    vec3 zenith = vec3(0.001, 0.002, 0.003);
    return mix(dusk, zenith, horizon);
}

// ===== VOLUMETRIC DENSITY FIELD =====
bool insideDiskVolume(vec3 p) {
    float radius = length(p.xz);
    return radius >= diskInner && radius <= diskOuter && abs(p.y) <= layerDepth * 0.5;
}

float getVolumeDensity(vec3 p) {
    if (!insideDiskVolume(p)) return 0.0;

    float radius = length(p.xz);
    float normalizedR = saturate((radius - diskInner) / (diskOuter - diskInner));
    float angle = atan(p.z, p.x);

    // DIFFERENTIAL ROTATION: Inner parts orbit faster (Keplerian: ω ∝ r^-1.5)
    float angularVelocity = 1.0 / pow(max(radius / diskInner, 1.0), 1.5);
    float rotatedAngle = angle + time * spinSpeed * angularVelocity * 2.0;

    // MULTI-SCALE TURBULENCE: 4 layers from coarse to micro
    vec2 uvCoarse = vec2(radius * 6.0, rotatedAngle * 60.0);
    vec2 uvMedium = vec2(radius * 15.0, rotatedAngle * 120.0);
    vec2 uvFine = vec2(radius * 35.0, rotatedAngle * 250.0);
    vec2 uvMicro = vec2(radius * 80.0, rotatedAngle * 600.0);

    float coarseDensity = noise3d(vec3(uvCoarse, p.y * 1.2));
    float mediumStreaks = noise3d(vec3(uvMedium, p.y * 2.2));
    float fineGrain = noise3d(vec3(uvFine, p.y * 3.0));
    float microDetail = noise3d(vec3(uvMicro, p.y * 4.0));

    // Weight: slightly reduce high-frequency contribution
    float turbulence = coarseDensity * 0.4 + mediumStreaks * 0.35 + fineGrain * 0.17 + microDetail * 0.08;

    // RADIAL FALLOFF: Nonlinear, strong inner concentration
    float radialFalloff = pow(1.0 - normalizedR, 2.0);

    // VERTICAL FALLOFF: Exponential from midplane (narrower thickness)
    float H = layerDepth * 0.24;
    float verticalDensity = exp(-abs(p.y) / max(H, 0.01));

    // CIRCULAR BOUNDARY FIRST (to preserve perfect circle shape)
    float circularMask = smoothstep(diskInner * 0.90, diskInner * 1.08, radius);
    circularMask *= smoothstep(diskOuter * 1.4, diskOuter * 0.85, radius);

    // IRREGULAR FILAMENT GAPS: Noisy angular modulation (NOT clean sine!)
    // Only apply in interior, fade out near edges to preserve circular shape
    vec2 angularUV = vec2(angle * 2.5 + radius * 0.4, time * 0.12);
    float angularNoise = noise3d(vec3(angularUV, p.y * 0.8));
    float filamentPattern = smoothstep(0.25, 0.75, angularNoise);

    // Fade angular modulation near edges (keep it only in interior)
    float interiorMask = smoothstep(0.0, 0.15, normalizedR) * smoothstep(1.0, 0.85, normalizedR);
    float angularStrength = mix(1.0, mix(0.75, 1.15, filamentPattern), interiorMask);

    // Combine all components: radial falloff * turbulence * angular variation
    float density = radialFalloff * verticalDensity;
    float crispMask = smoothstep(0.4, 0.9, turbulence);
    density *= mix(0.4, 0.95, crispMask);
    density *= angularStrength;

    // Apply circular mask LAST to ensure perfect circle
    density *= circularMask;

    return saturate(density) * 0.9;
}

vec3 getVolumeEmission(vec3 p) {
    float radius = length(p.xz);
    float normalizedR = saturate((radius - diskInner) / (diskOuter - diskInner));
    float angle = atan(p.z, p.x);

    // Differential rotation for turbulence
    float angularVelocity = 1.0 / pow(max(radius / diskInner, 1.0), 1.5);
    float rotatedAngle = angle + time * spinSpeed * angularVelocity * 2.0;

    // RADIAL FALLOFF FIRST: Inner white-gold → outer red-black
    float brightness = pow(1.0 - normalizedR, 3.0);
    brightness = clamp(brightness, 0.0, 0.72);

    vec2 uvTurb = vec2(radius * 7.5, rotatedAngle * 16.0 + time * 0.3);
    vec2 uvMicro = vec2(radius * 26.0, rotatedAngle * 100.0 + time * 0.55);
    float brightTurb = noise3d(vec3(uvTurb, p.y * 2.1)) * 0.6 + noise3d(vec3(uvMicro, p.y * 3.3)) * 0.4;

    brightness *= mix(0.8, 1.18, brightTurb);

    // COLOR TEMPERATURE PALETTE: White-gold → orange → deep red → near-black
    vec3 whiteGold = vec3(1.0, 0.969, 0.8);        // #FFF7CC - white-gold (plasma hot)
    vec3 orange = vec3(1.0, 0.612, 0.239);         // #FF9C3D - orange
    vec3 deepRed = vec3(0.169, 0.0, 0.0);          // #2B0000 - deep red
    vec3 nearBlack = vec3(0.02, 0.0, 0.0);         // Near-black cool outer

    // Gradient mapping with brightness
    vec3 emissionColor;
    if (brightness > 0.65) {
        // Very inner: white-gold (plasma-hot)
        emissionColor = mix(orange, whiteGold, (brightness - 0.65) / 0.30);
    } else if (brightness > 0.25) {
        // Mid: orange → deep red
        emissionColor = mix(deepRed, orange, (brightness - 0.25) / 0.40);
    } else {
        // Outer: deep red → near-black
        emissionColor = mix(nearBlack, deepRed, brightness / 0.25);
    }

    // DOPPLER ASYMMETRY: Approaching side brighter+bluer, receding side dimmer+redder
    vec3 tangent = normalize(vec3(-p.z, 0.0, p.x));
    vec3 toCamera = normalize(camPos - p);
    float doppler = dot(tangent, toCamera);

    // View angle relative to rotation: one side should be consistently brighter
    float viewAngle = atan(toCamera.z, toCamera.x);
    float rotationDirection = rotatedAngle;
    float angularBias = 1.0 + 0.5 * cos(viewAngle + rotationDirection);

    // Approaching: brighter + slight blue shift toward white-gold
    float approaching = saturate(doppler);
    float receding = saturate(-doppler);

    emissionColor = mix(emissionColor, whiteGold, approaching * 0.25);  // Blue shift
    emissionColor = mix(emissionColor, deepRed * 0.6, receding * 0.2);  // Red shift

    float dopplerBrightness = 1.0 + approaching * 0.6 - receding * 0.35;
    dopplerBrightness *= angularBias;  // Apply angular asymmetry

    return emissionColor * brightness * dopplerBrightness * 0.95;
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

    // Volumetric parameters
    const float SIGMA_T = 2.0;  // Stronger extinction further thickens the disk volume
    const float kOpaqueDensity = 0.12;  // Treat dense disk regions as fully opaque
    float transmittance = 1.0;

    for (int i = 0; i < maxSteps; ++i) {
        float radius = length(pos);
        minRadius = min(minRadius, radius);
        if (radius <= horizon) {
            break;
        }

        // GRAVITATIONAL LENSING: Apply acceleration (UNCHANGED)
        vec3 acc = -mass * pos / pow(radius, 3.0);
        float correction = 1.0 + 3.0 * mass / radius;
        acc *= correction;
        dir = normalize(dir + acc * step);

        // VOLUMETRIC SAMPLING: Sample density at current position
        float density = getVolumeDensity(pos);

        if (density > EPS) {
            // Beer's law: transmittance decay
            float extinction = density * SIGMA_T * step;
            float stepTransmittance = exp(-extinction);

            // Emission from this volume element
            vec3 emission = getVolumeEmission(pos);
            color += transmittance * emission * density * step * 1.8;

            // Update transmittance
            bool solidHit = density >= kOpaqueDensity;
            if (solidHit) {
                transmittance = 0.0;
                break;
            }

            transmittance *= stepTransmittance;

            // Early exit if nearly opaque
            if (transmittance < 0.01) break;
        }

        prevPos = pos;
        pos += dir * step;

        step = mix(0.02, stepScale, saturate((radius - horizon) / (diskOuter * 0.5)));
    }

    if (minRadius <= horizon) {
        return vec3(0.0);
    }

    // Very thin photon ring at r ≈ 3M, ×2 intensity, tight bloom (2-3px)
    float photonBand = exp(-pow((impact - photonImpact) / (0.08 * photonImpact), 2.0));  // Tighter width
    photonBand *= smoothstep(0.0, 1.0, 1.0 - minRadius / (3.2 * mass));
    color += vec3(1.0, 0.424, 0.078) * photonBand * 2.0;  // #ff6c14 orange ×2

    // Background contribution with volumetric transmittance
    vec3 background = backgroundColor(dir) * 0.2 + sampleEnvironment(dir);
    float backgroundVisibility = pow(transmittance, 2.4);
    color += backgroundVisibility * background;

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
