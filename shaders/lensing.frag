#version 410 core

in vec2 vUv;
out vec4 FragColor;

const float PI = 3.1415926535897932384626433832795;

uniform mat3 camBasis;
uniform vec3 camPos;
uniform vec2 resolution;
uniform float tanHalfFov;
uniform float timeSeconds;
uniform float mass;
uniform vec2 diskBounds;
uniform float diskTempScale;
uniform float exposure;
uniform int qualityMode;
uniform sampler2D envMap;
uniform sampler2D planckLUT;
uniform sampler1D deflectLUT;
uniform float deflectMin;
uniform float deflectMax;
uniform vec2 jitter;
uniform float envRotation;
uniform int enableDisk;
uniform int enableBackground;
uniform float diskThickness;
uniform float horizonRadius;
uniform float photonRadius;
uniform float cameraRadius;
uniform float backgroundBoost;
uniform float turbulenceGain;

struct GeoState {
    vec4 x; // (t, r, theta, phi)
    vec4 k; // derivatives
};

struct GeoDerivative {
    vec4 dx;
    vec4 dk;
};

float saturate(float v) {
    return clamp(v, 0.0, 1.0);
}

float maxComponent(vec3 v) {
    return max(max(v.x, v.y), v.z);
}

vec3 toneMapACES(vec3 x) {
    // Simple Reinhard with color preservation
    // Avoid washing out the exact hex colors
    float luminance = dot(x, vec3(0.2126, 0.7152, 0.0722));
    float mappedLum = luminance / (1.0 + luminance);

    // Preserve color ratios while tone mapping
    vec3 mapped = x * (mappedLum / max(luminance, 1e-4));
    return clamp(mapped, 0.0, 1.0);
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
    vec3 hdr = texture(envMap, texCoord).rgb;
    return hdr * backgroundBoost;
}

vec3 axisAngleRotate(vec3 v, vec3 axis, float angle) {
    float s = sin(angle);
    float c = cos(angle);
    return v * c + cross(axis, v) * s + axis * dot(axis, v) * (1.0 - c);
}

vec3 planckColor(float tNorm) {
    float u = saturate(tNorm);
    return texture(planckLUT, vec2(u, 0.5)).rgb;
}

// Simple noise function for turbulence
float hash(vec2 p) {
    float h = dot(p, vec2(127.1, 311.7));
    return fract(sin(h) * 43758.5453123);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash(i);
    float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0));
    float d = hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p) {
    float value = 0.0;
    float amplitude = 0.5;
    for (int i = 0; i < 4; i++) {
        value += amplitude * noise(p);
        p *= 2.0;
        amplitude *= 0.5;
    }
    return value;
}

vec3 temperatureGradient(float temp) {
    // BRIGHT BLUE TEST - to verify shaders are applying
    const vec3 brightBlue = vec3(0.0, 0.5, 1.0);     // Bright cyan-blue
    const vec3 mediumBlue = vec3(0.0, 0.3, 0.8);    // Medium blue
    const vec3 darkBlue = vec3(0.0, 0.1, 0.5);      // Dark blue
    const vec3 veryDarkBlue = vec3(0.0, 0.05, 0.2); // Very dark blue

    float t = saturate(temp);

    if (t > 0.8) {
        return brightBlue;
    } else if (t > 0.5) {
        return mix(mediumBlue, brightBlue, (t - 0.5) / 0.3);
    } else if (t > 0.2) {
        return mix(darkBlue, mediumBlue, (t - 0.2) / 0.3);
    } else {
        return mix(veryDarkBlue, darkBlue, t / 0.2);
    }
}

float diskProfile(float radius) {
    float inner = diskBounds.x;
    float outer = diskBounds.y;
    float ramp = smoothstep(inner, inner + 0.5 * mass, radius);
    float fall = 1.0 - smoothstep(outer - 0.5 * mass, outer, radius);
    return clamp(ramp * fall, 0.0, 1.0);
}

float keplerianOmega(float radius) {
    return mass / (radius * radius * radius);
}

vec3 diskVelocity(vec3 pos) {
    vec3 tangent = normalize(vec3(-pos.z, 0.0, pos.x));
    float radius = length(pos.xz);
    float speed = keplerianOmega(radius) * radius;
    speed = min(speed, 0.6);
    return tangent * speed;
}

float dopplerGain(vec3 rayDir, vec3 emitterVel) {
    float beta = clamp(length(emitterVel), 0.0, 0.95);
    if (beta < 1e-5) {
        return 1.0;
    }
    float gamma = inversesqrt(max(1e-4, 1.0 - beta * beta));
    vec3 velDir = emitterVel / max(beta, 1e-5);
    float cosA = dot(-normalize(rayDir), velDir);
    float denom = gamma * (1.0 - beta * cosA);
    return pow(max(1e-3, denom), -1.0);
}

vec3 diskEmission(vec3 pos, vec3 rayDir, float tempBase, int orderIndex) {
    float radius = length(pos.xz);
    float profile = diskProfile(radius);
    if (profile <= 0.0) {
        return vec3(0.0);
    }

    float inner = max(diskBounds.x, 1e-3);
    float outer = diskBounds.y;
    float normalizedRadius = saturate((radius - inner) / max(outer - inner, 1e-3));

    // === 1. RADIAL TEMPERATURE FALLOFF (non-linear) ===
    // Hot zones occupy small radii but dominate brightness
    float temperature = pow(1.0 - normalizedRadius, 2.5);

    // === 2. MESSINESS / TURBULENCE ===
    float angle = atan(pos.z, pos.x);

    // Keplerian angular velocity for scrolling noise
    float angularVel = sqrt(mass / max(radius * radius * radius, 1e-3));

    // Layer 1: Large-scale swirls
    vec2 noiseCoord1 = vec2(angle + angularVel * timeSeconds * 0.5, radius * 0.3);
    float turbulence1 = fbm(noiseCoord1 * 2.0);

    // Layer 2: Fine detail with directional stretch
    vec2 noiseCoord2 = vec2(angle * 8.0 + angularVel * timeSeconds * 1.2, radius * 1.5);
    float turbulence2 = fbm(noiseCoord2);

    // Combine turbulence layers
    float turbulence = mix(turbulence1, turbulence2, 0.4);
    turbulence = 0.6 + 0.4 * turbulence; // [0.6, 1.0] range
    turbulence = mix(1.0, turbulence, turbulenceGain);

    // === 3. VELOCITY SHEAR / STREAKS ===
    // Tangential direction for anisotropic blur
    vec2 tangent = normalize(vec2(-pos.z, pos.x));
    float streakNoise = noise(vec2(angle * 10.0 - timeSeconds * 2.0, radius * 2.0));
    float shearMask = smoothstep(0.2, 0.5, normalizedRadius) * smoothstep(0.95, 0.7, normalizedRadius);
    float velocityShear = mix(1.0, 0.8 + 0.4 * streakNoise, shearMask);

    // Modulate temperature with turbulence
    temperature *= turbulence * velocityShear;

    // === COLOR FROM TEMPERATURE ===
    vec3 baseColor = temperatureGradient(temperature);

    // === DOPPLER BEAMING (relativistic) ===
    vec3 vel = diskVelocity(pos);
    float beta = clamp(length(vel), 0.0, 0.95);
    vec3 velDir = (beta > 1e-5) ? vel / max(beta, 1e-5) : vec3(0.0);
    vec3 viewDir = normalize(-rayDir);
    float cosTheta = dot(viewDir, velDir);
    float gamma = inversesqrt(max(1e-4, 1.0 - beta * beta));

    float dopplerDenom = gamma * max(1e-3, 1.0 - beta * cosTheta);
    float dopplerBoost = pow(1.0 / dopplerDenom, 3.0);

    // Approaching side: brighter
    float approaching = saturate(cosTheta);
    float approachBrightness = 1.0 + approaching * 0.7;

    // Receding side: dimmer and redder
    float receding = saturate(-cosTheta);
    baseColor = mix(baseColor, vec3(0.467, 0.0, 0.0), receding * 0.3); // Shift to #770000
    float recedeBrightness = 1.0 - receding * 0.5;

    // === GRAVITATIONAL EFFECTS ===
    float grav = sqrt(max(1e-4, 1.0 - 2.0 * mass / max(radius, inner)));

    // === FAR-SIDE DIMMING ===
    float orderDim = 1.0;
    if (orderIndex == 2) {
        orderDim = 0.4;
        baseColor = mix(baseColor, vec3(0.467, 0.0, 0.0), 0.3);
    } else if (orderIndex > 2) {
        orderDim = 0.2;
        baseColor = mix(baseColor, vec3(0.180, 0.129, 0.216), 0.4);
    }

    // === RADIAL INTENSITY PROFILE ===
    // Brightness dominated by inner regions
    float radialIntensity = pow(1.0 - normalizedRadius, 3.0);
    radialIntensity *= smoothstep(inner * 0.95, inner * 1.05, radius);

    // === FINAL ASSEMBLY ===
    float intensity = radialIntensity * dopplerBoost * grav * profile * orderDim;
    intensity *= approachBrightness * recedeBrightness;
    intensity *= mix(2.0, 0.1, normalizedRadius); // Hot core dominates
    intensity = clamp(intensity, 0.0, 15.0);

    vec3 color = baseColor * intensity;
    return clamp(color, 0.0, 15.0);
}

bool intersectDiskLinear(vec3 a, vec3 b, out vec3 hitPos, out float tHit) {
    float da = a.y;
    float db = b.y;
    if ((da > 0.0 && db > 0.0) || (da < 0.0 && db < 0.0)) {
        return false;
    }
    float t = da / (da - db + 1e-6);
    tHit = saturate(t);
    hitPos = mix(a, b, tHit);
    if (abs(hitPos.y) > diskThickness) {
        return false;
    }
    float radius = length(hitPos.xz);
    return radius >= diskBounds.x && radius <= diskBounds.y;
}

vec3 sphericalToCartesian(vec4 coords) {
    float r = coords.y;
    float theta = coords.z;
    float phi = coords.w;
    float st = sin(theta);
    return vec3(
        r * st * cos(phi),
        r * cos(theta),
        r * st * sin(phi)
    );
}

vec4 cartesianToCoords(vec3 pos) {
    float r = length(pos);
    float theta = (r > 0.0) ? acos(clamp(pos.y / r, -1.0, 1.0)) : PI * 0.5;
    float phi = atan(pos.z, pos.x);
    return vec4(0.0, r, theta, phi);
}

vec4 initialWave(vec3 pos, vec3 dir) {
    vec4 coord = cartesianToCoords(pos);
    float r = max(coord.y, horizonRadius + 1e-3);
    float theta = coord.z;
    float phi = coord.w;
    vec3 e_r = vec3(sin(theta) * cos(phi), cos(theta), sin(theta) * sin(phi));
    vec3 e_theta = vec3(cos(theta) * cos(phi), -sin(theta), cos(theta) * sin(phi));
    vec3 e_phi = vec3(-sin(phi), 0.0, cos(phi));
    float kr = dot(dir, e_r);
    float ktheta = dot(dir, e_theta) / max(r, 1e-3);
    float kphi = dot(dir, e_phi) / max(r * sin(theta), 1e-3);
    float f = max(1e-3, 1.0 - 2.0 * mass / r);
    float temporal = sqrt(
        (kr * kr) / (f * f) +
        (r * r) * (ktheta * ktheta + sin(theta) * sin(theta) * kphi * kphi) / f
    );
    return vec4(temporal, kr, ktheta, kphi);
}

GeoDerivative evaluateDerivative(GeoState state) {
    float r = max(state.x.y, horizonRadius + 1e-3);
    float theta = clamp(state.x.z, 1e-4, PI - 1e-4);
    float sinTheta = sin(theta);
    float cosTheta = cos(theta);
    float f = 1.0 - 2.0 * mass / r;
    float gamma_t_tr = mass / (r * max(1e-3, r - 2.0 * mass));
    float gamma_r_tt = mass * (r - 2.0 * mass) / (r * r * r);
    float gamma_r_rr = -mass / (r * max(1e-3, r - 2.0 * mass));
    float gamma_r_thth = -(r - 2.0 * mass);
    float gamma_r_phph = gamma_r_thth * sinTheta * sinTheta;
    float gamma_th_rth = 1.0 / r;
    float gamma_th_phph = -sinTheta * cosTheta;
    float gamma_ph_rph = 1.0 / r;
    float safeSin = max(sinTheta, 1e-4);
    float gamma_ph_thph = cosTheta / safeSin;

    GeoDerivative d;
    d.dx = state.k;
    d.dk.x = -2.0 * gamma_t_tr * state.k.x * state.k.y;
    d.dk.y = -gamma_r_tt * state.k.x * state.k.x
             - gamma_r_rr * state.k.y * state.k.y
             - gamma_r_thth * state.k.z * state.k.z
             - gamma_r_phph * state.k.w * state.k.w;
    d.dk.z = -2.0 * gamma_th_rth * state.k.y * state.k.z
             - gamma_th_phph * state.k.w * state.k.w;
    d.dk.w = -2.0 * gamma_ph_rph * state.k.y * state.k.w
             - 2.0 * gamma_ph_thph * state.k.z * state.k.w;
    return d;
}

void integrateRK4(inout GeoState state, float step) {
    GeoDerivative k1 = evaluateDerivative(state);
    GeoState tmp = state;
    tmp.x += 0.5 * step * k1.dx;
    tmp.k += 0.5 * step * k1.dk;
    GeoDerivative k2 = evaluateDerivative(tmp);

    tmp = state;
    tmp.x += 0.5 * step * k2.dx;
    tmp.k += 0.5 * step * k2.dk;
    GeoDerivative k3 = evaluateDerivative(tmp);

    tmp = state;
    tmp.x += step * k3.dx;
    tmp.k += step * k3.dk;
    GeoDerivative k4 = evaluateDerivative(tmp);

    state.x += (step / 6.0) * (k1.dx + 2.0 * k2.dx + 2.0 * k3.dx + k4.dx);
    state.k += (step / 6.0) * (k1.dk + 2.0 * k2.dk + 2.0 * k3.dk + k4.dk);
    state.x.z = clamp(state.x.z, 1e-4, PI - 1e-4);
}

vec3 integrateAccurate(vec3 origin, vec3 dir) {
    GeoState state;
    state.x = cartesianToCoords(origin);
    state.k = initialWave(origin, dir);
    vec3 prevPos = sphericalToCartesian(state.x);
    bool absorbed = false;
    bool escaped = false;
    vec3 env = vec3(0.0);
    float farLimit = 480.0 * mass;
    float minRadius = length(origin);
    float impact = length(cross(origin, dir));
    vec3 nearAccum = vec3(0.0);
    vec3 farAccum = vec3(0.0);
    vec3 higherAccum = vec3(0.0);
    int hitCount = 0;

    for (int i = 0; i < 380; ++i) {
        float r = state.x.y;
        minRadius = min(minRadius, r);
        if (r <= horizonRadius * 1.005) {
            absorbed = true;
            break;
        }
        if (r >= farLimit) {
            vec3 dirWorld = normalize(sphericalToCartesian(state.x));
            env = sampleEnvironment(dirWorld);
            escaped = true;
            break;
        }

        vec3 currentPos = sphericalToCartesian(state.x);
        if (enableDisk == 1) {
            vec3 hitPos;
            float tHit;
            if (intersectDiskLinear(prevPos, currentPos, hitPos, tHit)) {
                vec3 travelDir = normalize(currentPos - prevPos);
                hitCount += 1;
                vec3 emission = diskEmission(hitPos, travelDir, diskTempScale, hitCount);
                if (length(emission) > 0.0) {
                    if (hitCount == 1) {
                        nearAccum += emission;
                    } else if (hitCount == 2) {
                        farAccum += emission;
                    } else {
                        higherAccum += emission;
                    }
                }
            }
        }

        float bias = saturate((4.5 * mass - r) / (4.5 * mass));
        float step = mix(0.04, 0.008, bias);
        prevPos = currentPos;
        integrateRK4(state, step);
    }

    if (!escaped && !absorbed) {
        vec3 dirWorld = normalize(sphericalToCartesian(state.x));
        env = sampleEnvironment(dirWorld);
    }

    bool diskHit = (hitCount > 0);
    vec3 diskColor = nearAccum;
    diskColor += 0.4 * farAccum;
    diskColor += 0.15 * higherAccum;

    float photonImpact = sqrt(27.0) * mass;
    float photonBand = exp(-pow((impact - photonImpact) / (0.14 * photonImpact + 1e-4), 2.0));
    photonBand *= smoothstep(0.0, 1.0, 1.0 - minRadius / max(3.3 * mass, 1e-3));
    // Photon ring: bright #db904e with boost
    diskColor += vec3(0.858, 0.565, 0.306) * photonBand * float(diskHit ? 1 : 0) * 3.5;

    if (!diskHit) {
        return (enableBackground == 1) ? env : vec3(0.0);
    }

    if (absorbed) {
        diskColor *= 0.05;
    }
    return diskColor;
}

vec3 renderFast(vec3 origin, vec3 dir) {
    float impact = length(cross(origin, dir));
    float impactNorm = (impact / max(mass, 1e-3) - deflectMin) / (deflectMax - deflectMin);
    impactNorm = clamp(impactNorm, 0.0, 0.999);
    float delta = texture(deflectLUT, impactNorm).r;
    float captureB = 3.0 * sqrt(3.0) * mass;
    if (impact <= captureB * 1.005) {
        return vec3(0.0);
    }
    vec3 radial = normalize(origin);
    vec3 axis = normalize(cross(dir, radial));
    if (length(axis) < 1e-4) {
        axis = normalize(cross(dir, vec3(0.0, 1.0, 0.0)));
    }
    vec3 bentDir = normalize(axisAngleRotate(dir, axis, delta));

    const int FAST_MAX_STEPS = 520;
    const int FAST_MAX_HITS = 3;
    const float BASE_STEP = 0.35;
    float signY = origin.y;
    if (abs(signY) < 1e-4) {
        signY = (bentDir.y >= 0.0) ? 1e-4 : -1e-4;
    }
    vec3 pos = origin;
    vec3 vel = bentDir;
    vec3 prevPos = pos;
    vec3 nearAccum = vec3(0.0);
    vec3 farAccum = vec3(0.0);
    vec3 higherAccum = vec3(0.0);
    int hits = 0;
    bool diskHit = false;
    float minRadius = length(pos);
    bool absorbed = false;

    for (int i = 0; i < FAST_MAX_STEPS; ++i) {
        float radius = length(pos);
        minRadius = min(minRadius, radius);
        if (radius <= horizonRadius * 1.01) {
            absorbed = true;
            break;
        }

        vec3 acc = -mass * pos / max(radius * radius * radius, 1e-3);
        acc *= (1.0 + 3.0 * mass / max(radius, 1e-3));
        float step = mix(BASE_STEP * 0.2, BASE_STEP,
                         saturate((radius - horizonRadius) / max(diskBounds.y * 0.6, 1e-3)));
        vel = normalize(vel + acc * step);
        prevPos = pos;
        pos += vel * step;

        bool crossed = (signY > 0.0 && pos.y <= 0.0) || (signY < 0.0 && pos.y >= 0.0);
        if (enableDisk == 1 && crossed) {
            float lerpT = signY / (signY - pos.y + 1e-5);
            vec3 hitPos = mix(prevPos, pos, clamp(lerpT, 0.0, 1.0));
            float radiusHit = length(hitPos.xz);
            if (radiusHit >= diskBounds.x && radiusHit <= diskBounds.y) {
                hits = min(hits + 1, FAST_MAX_HITS);
                int order = hits;
                vec3 emission = diskEmission(hitPos, vel, diskTempScale, order);
                if (length(emission) > 0.0) {
                    diskHit = true;
                    if (order == 1) {
                        nearAccum += emission;
                    } else if (order == 2) {
                        farAccum += emission;
                    } else {
                        higherAccum += emission;
                    }
                }
            }
        }
        signY = pos.y;
    }

    vec3 env = (enableBackground == 1) ? sampleEnvironment(bentDir) : vec3(0.0);
    if (!diskHit) {
        return env;
    }

    vec3 diskColor = nearAccum + 0.4 * farAccum + 0.15 * higherAccum;
    float photonBand = exp(-pow((impact - captureB) / (0.16 * captureB + 1e-4), 2.0));
    photonBand *= smoothstep(0.0, 1.0, 1.0 - minRadius / max(3.2 * mass, 1e-3));
    // Photon ring: bright #db904e with boost
    diskColor += vec3(0.858, 0.565, 0.306) * photonBand * 3.5;

    if (absorbed) {
        diskColor = mix(diskColor, vec3(0.0), 0.2);
    }
    return diskColor;
}

void main() {
    vec2 pixel = gl_FragCoord.xy + jitter;
    vec2 safeRes = max(resolution, vec2(1.0));
    vec2 ndc = pixel / safeRes;
    ndc = ndc * 2.0 - 1.0;
    float aspect = resolution.x / max(resolution.y, 1.0);
    ndc.x *= aspect;
    vec3 viewDir = normalize(vec3(ndc * tanHalfFov, -1.0));
    vec3 worldDir = normalize(camBasis * viewDir);
    vec3 radiance = (qualityMode == 0)
        ? renderFast(camPos, worldDir)
        : integrateAccurate(camPos, worldDir);
    vec3 mapped = toneMapACES(radiance * exposure);
    mapped = pow(mapped, vec3(1.0 / 2.2));

    float innerRatio = clamp(diskBounds.x / max(cameraRadius, diskBounds.x + 1e-3), 0.0, 0.999);
    float innerAngle = asin(innerRatio);
    float innerScreen = tan(innerAngle) / tanHalfFov;
    float radiusScreen = length(ndc);
    float feather = max(0.002, innerScreen * 0.007);
    float holeMask = 1.0 - smoothstep(innerScreen, innerScreen + feather, radiusScreen);
    mapped *= clamp(holeMask, 0.0, 1.0);

    FragColor = vec4(mapped, 1.0);
}
