#version 330

in vec3 fragDir;

uniform vec3 sunDir;
uniform vec3 horizonColor;

out vec4 finalColor;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float valueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

void main() {
    vec3 dir = normalize(fragDir);
    vec3 sDir = normalize(sunDir);

    // Spooky Xenora-7 twilight gradient: deep indigo-black zenith -> violet mist horizon
    float up = clamp(dir.y, 0.0, 1.0);
    vec3 zenithColor = vec3(0.05, 0.07, 0.16);
    vec3 midSkyColor = vec3(0.21, 0.22, 0.37);
    vec3 sky = mix(horizonColor, midSkyColor, smoothstep(0.0, 0.26, up));
    sky = mix(sky, zenithColor, smoothstep(0.18, 0.80, up));

    // Dramatic low-angle amber sunset/eclipse scatter peeking from behind distant ridges
    float sunDot = max(dot(dir, sDir), 0.0);
    sky += vec3(0.42, 0.22, 0.11) * pow(sunDot, 4.5) * (1.0 - smoothstep(0.06, 0.55, up));
    sky += vec3(0.72, 0.48, 0.26) * pow(sunDot, 48.0);

    // Moodier twilight clouds catching warm horizon rim & cool moonlit edges
    if (dir.y > 0.015) {
        vec2 cloudUv = dir.xz / (dir.y + 0.32) * 1.45;
        float c1 = valueNoise(cloudUv * 2.1);
        float c2 = valueNoise(cloudUv * 4.8 + 13.1);
        float c3 = valueNoise(cloudUv * 9.5 - 4.7);
        float clouds = smoothstep(0.42, 0.84, c1 * 0.55 + c2 * 0.30 + c3 * 0.15);
        float cloudFade = smoothstep(0.015, 0.22, dir.y) * (1.0 - smoothstep(0.55, 0.94, dir.y));
        vec3 cloudLit = mix(vec3(0.28, 0.27, 0.42), vec3(0.84, 0.56, 0.42), pow(sunDot, 2.2));
        sky = mix(sky, cloudLit, clouds * cloudFade * 0.44);
    }

    // Colossal scarred/cratered alien planet looming above the valley horizon (-Z)
    vec3 moonDir = normalize(vec3(-0.08, 0.31, -0.95));
    vec3 moonRight = normalize(cross(vec3(0.0, 1.0, 0.0), moonDir));
    vec3 moonUp = cross(moonDir, moonRight);
    float cosTheta = dot(dir, moonDir);
    float moonSinR = 0.165;
    if (cosTheta > 0.0) {
        vec2 local = vec2(dot(dir, moonRight), dot(dir, moonUp));
        float r2 = dot(local, local);
        float rMax2 = moonSinR * moonSinR;
        if (r2 < rMax2) {
            float nz = sqrt(max(rMax2 - r2, 0.0));
            vec3 moonN = normalize(moonRight * local.x + moonUp * local.y + moonDir * nz);
            float lit = smoothstep(-0.12, 0.52, dot(moonN, sDir));

            // Domain-warped spherical multi-octave surface detail (no square noise grid)
            vec2 sp = moonN.xy * 4.5;
            vec2 warp = vec2(valueNoise(sp * 1.4 + 2.3), valueNoise(sp * 1.4 + 9.7)) * 1.1;
            float f1 = valueNoise(sp * 2.2 + warp);
            float f2 = valueNoise(sp * 5.1 - warp * 0.7);
            float f3 = valueNoise(sp * 11.3 + 4.1);
            float maria = smoothstep(0.32, 0.72, f1 * 0.58 + f2 * 0.28 + f3 * 0.14);
            float micro = f3 * 0.12 + valueNoise(sp * 24.0) * 0.06;

            vec3 moonDark = mix(sky * 0.88, vec3(0.14, 0.15, 0.28), 0.52);
            vec3 moonBright = mix(vec3(0.56, 0.54, 0.66), vec3(0.84, 0.80, 0.88), maria) - micro;
            vec3 moonSurf = mix(moonDark, moonBright, lit);
            float edge = smoothstep(rMax2, rMax2 * 0.94, r2);
            float hazeFade = smoothstep(0.02, 0.18, dir.y);
            sky = mix(sky, moonSurf, edge * 0.88 * hazeFade);
        }
    }

    // Subtle secondary distant crescent moon to upper-right
    vec3 moon2Dir = normalize(vec3(0.32, 0.42, -0.85));
    vec3 m2Right = normalize(cross(vec3(0.0, 1.0, 0.0), moon2Dir));
    vec3 m2Up = cross(moon2Dir, m2Right);
    if (dot(dir, moon2Dir) > 0.0) {
        vec2 l2 = vec2(dot(dir, m2Right), dot(dir, m2Up));
        float r2 = dot(l2, l2);
        float rMax2 = 0.032 * 0.032;
        if (r2 < rMax2) {
            float nz = sqrt(max(rMax2 - r2, 0.0));
            vec3 m2N = normalize(m2Right * l2.x + m2Up * l2.y + moon2Dir * nz);
            float lit2 = smoothstep(-0.08, 0.55, dot(m2N, sDir));
            float edge2 = smoothstep(rMax2, rMax2 * 0.88, r2);
            sky = mix(sky, vec3(0.68, 0.72, 0.84), lit2 * edge2 * 0.65);
        }
    }

    // Below horizon blends smoothly into moody valley mist
    if (dir.y < 0.0) {
        sky = mix(horizonColor, horizonColor * 0.65, clamp(-dir.y * 3.0, 0.0, 1.0));
    }

    finalColor = vec4(sky, 1.0);
}
