#version 330

in vec3 fragPosition;
in vec3 fragLocalPos;
in vec2 fragTexCoord;
in vec3 fragNormal;
in vec3 fragTangent;
in vec3 fragBitangent;
in vec4 fragPosLightSpace;

uniform vec3 viewPos;
uniform vec3 lightDir;
uniform vec3 lightColor;
uniform vec3 ambientColor;
uniform vec3 fogColor;

uniform sampler2D propAlbedoRoughMap;
uniform sampler2D propNormalMap;
uniform float propTexScale;
uniform int hasPropTextures;
uniform int propMode;  // 0 = sandstone rock, 1 = alien flora, 2 = energy crystal

uniform vec4 crystalLights[16];  // xyz = world position, w = effective radius
uniform int crystalLightCount;

uniform sampler2D shadowMap;
uniform int shadowMapResolution;
uniform int shadowsEnabled;

out vec4 finalColor;

const float PI = 3.14159265359;

float DistributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.0001);
}

float GeometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    return GeometrySchlickGGX(NdotV, roughness) * GeometrySchlickGGX(NdotL, roughness);
}

vec3 FresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

float ComputeShadowFactor(vec4 lightSpacePos, vec3 normal, vec3 lDir) {
    if (shadowsEnabled == 0 || shadowMapResolution <= 0) return 0.0;

    vec3 projCoords = lightSpacePos.xyz / max(lightSpacePos.w, 0.0001);
    projCoords = projCoords * 0.5 + 0.5;

    if (projCoords.x < 0.0 || projCoords.x > 1.0 ||
        projCoords.y < 0.0 || projCoords.y > 1.0 ||
        projCoords.z > 1.0 || projCoords.z < 0.0) {
        return 0.0;
    }

    float currentDepth = projCoords.z;
    float bias = max(0.0024 * (1.0 - max(dot(normal, lDir), 0.0)), 0.0006);

    const vec2 poissonDisk[16] = vec2[16](
        vec2(-0.94201624, -0.39906216), vec2(0.94558609, -0.76890725),
        vec2(-0.09418410, -0.92938870), vec2(0.34495938, 0.29387760),
        vec2(-0.91588581, 0.45771432),  vec2(-0.81544232, -0.87912464),
        vec2(-0.38277543, 0.27676845),  vec2(0.97484398, 0.75648379),
        vec2(0.44323325, -0.97511554),  vec2(0.53742981, -0.47373420),
        vec2(-0.26496911, -0.41893023), vec2(0.79197514, 0.19090188),
        vec2(-0.24188840, 0.99706507),  vec2(-0.81409955, 0.91437590),
        vec2(0.19984126, 0.78641367),   vec2(0.14383161, -0.14100790)
    );

    vec2 filterRadius = vec2(2.8 / float(shadowMapResolution));
    float shadow = 0.0;
    for (int i = 0; i < 16; ++i) {
        float pcfDepth = texture(shadowMap, projCoords.xy + poissonDisk[i] * filterRadius).r;
        shadow += (currentDepth - bias > pcfDepth) ? 1.0 : 0.0;
    }
    return shadow / 16.0;
}

void main() {
    vec3 geoN = normalize(fragNormal);
    vec3 T = normalize(fragTangent);
    vec3 B = normalize(fragBitangent);
    mat3 TBN = mat3(T, B, geoN);

    vec3 L = normalize(lightDir);
    vec3 toView = viewPos - fragPosition;
    float viewDist = length(toView);
    vec3 V = toView / max(viewDist, 0.0001);
    vec3 H = normalize(L + V);

    vec3 albedo = vec3(0.46, 0.30, 0.24);
    float roughness = 0.80;
    vec3 N = geoN;
    vec3 emissive = vec3(0.0);
    float specBoost = 0.72;
    vec3 F0 = vec3(0.04);

    // glTF V=0 samples top of PNG (tips/fronds/crystals); V=1 samples bottom (bark/rock collar)
    float heightUv = 1.0 - fragTexCoord.y;

    if (propMode == 1) {
        // --- ALIEN FLORA (bark + veined purple/violet/teal fronds + subsurface scatter) ---
        if (hasPropTextures != 0) {
            vec4 ar = texture(propAlbedoRoughMap, fragTexCoord);
            vec3 tN = texture(propNormalMap, fragTexCoord).xyz * 2.0 - 1.0;
            albedo = ar.rgb;
            roughness = clamp(ar.a, 0.28, 0.94);
            N = normalize(TBN * vec3(tN.xy * 0.9, tN.z));
        } else {
            albedo = vec3(0.42, 0.18, 0.56);
            roughness = 0.48;
        }

        float isLeaf = smoothstep(0.32, 0.38, heightUv);
        // Natural hue diversity per location: deep violet <-> plum-magenta <-> muted teal-indigo
        float hueShift = 0.5 + 0.5 * sin(fragPosition.x * 0.23 + fragPosition.z * 0.19);
        vec3 altTint = mix(vec3(0.88, 0.82, 1.06), vec3(1.12, 0.84, 0.96), hueShift);
        albedo *= mix(vec3(1.0), altTint, isLeaf);

        // Translucent sunlit leaf subsurface wrap + subtle tip bioluminescence
        float backLight = pow(clamp(dot(V, -L), 0.0, 1.0), 2.4) * (0.4 + 0.6 * abs(dot(geoN, L)));
        float tipGlow = smoothstep(0.76, 1.0, heightUv) * isLeaf;
        emissive += albedo * lightColor * backLight * isLeaf * 0.42;
        emissive += vec3(0.28, 0.38, 0.68) * tipGlow * 0.16;
        specBoost = mix(0.45, 0.85, isLeaf);
    } else if (propMode == 2) {
        // --- XENORA-7 ENERGY CRYSTALS (mineral collar + faceted refractive glowing prisms) ---
        float isCrystal = smoothstep(0.19, 0.25, heightUv);
        vec4 ar = (hasPropTextures != 0)
                      ? texture(propAlbedoRoughMap, fragTexCoord)
                      : vec4(0.15, 0.78, 0.96, 0.14);
        vec3 tN = (hasPropTextures != 0)
                      ? (texture(propNormalMap, fragTexCoord).xyz * 2.0 - 1.0)
                      : vec3(0.0, 0.0, 1.0);
        N = normalize(TBN * vec3(tN.xy * mix(0.85, 0.40, isCrystal), tN.z));
        albedo = ar.rgb;
        roughness = clamp(ar.a, 0.07, 0.95);

        if (isCrystal > 0.02) {
            // Internal-looking refraction depth + glowing crystalline core along prism axis
            vec3 refr = refract(-V, geoN, 0.66);
            vec2 innerUv = fragTexCoord + refr.xy * 0.075;
            vec3 innerSample = (hasPropTextures != 0)
                                   ? texture(propAlbedoRoughMap, vec2(innerUv.x, clamp(innerUv.y, 0.01, 0.74))).rgb
                                   : vec3(0.25, 0.92, 1.0);

            float fresnel = pow(clamp(1.0 - max(dot(geoN, V), 0.0), 0.0, 1.0), 2.2);
            float axisCore = pow(clamp(1.0 - abs(fract(fragTexCoord.x * 6.0) - 0.5) * 1.4, 0.0, 1.0), 1.4);
            float heightGrad = smoothstep(0.24, 0.96, heightUv);

            // Subtle secondary violet-sapphire rim shift mixed with primary electric cyan
            vec3 electricCyan = vec3(0.08, 0.78, 0.98);
            vec3 deepSapphire = vec3(0.10, 0.34, 0.92);
            vec3 innerCoreCol = vec3(0.68, 0.98, 1.00);
            vec3 facetCol = mix(electricCyan, deepSapphire, fresnel * 0.48);
            albedo = mix(albedo, mix(facetCol, innerSample, 0.42), isCrystal);

            // Controlled internal energy emission (strongest inside core & upper termination, dark matte rock collar at base)
            float innerLum = (0.38 + 0.42 * heightGrad + 0.26 * axisCore * (1.0 - fresnel * 0.5));
            vec3 crystalEmission = mix(electricCyan, innerCoreCol, axisCore * heightGrad * 0.68) * innerLum;
            crystalEmission += deepSapphire * fresnel * 0.26;
            emissive = crystalEmission * isCrystal * 1.05;
            F0 = mix(vec3(0.04), vec3(0.09), isCrystal);
            specBoost = mix(0.60, 1.45, isCrystal);
        }
    } else if (propMode == 3) {
        // --- DERELICT XENORA-7 SURVEY BEACON (weathered titanium alloy + faint cyan telemetry band) ---
        float isLens = smoothstep(0.78, 0.84, heightUv);
        albedo = mix(vec3(0.24, 0.25, 0.29), vec3(0.10, 0.74, 0.92), isLens);
        roughness = mix(0.52, 0.14, isLens);
        F0 = mix(vec3(0.18), vec3(0.08), isLens);
        emissive = vec3(0.12, 0.82, 0.96) * isLens * 0.95;
    } else if (hasPropTextures != 0) {
        // --- SANDSTONE ROCKS / CLIFFS / ARCHES / SPIRES ---
        vec3 blend = pow(abs(geoN), vec3(4.0));
        blend /= max(blend.x + blend.y + blend.z, 0.0001);

        float scale = (propTexScale > 0.001) ? propTexScale : 0.12;
        vec2 uvX = fragPosition.zy * scale;
        vec2 uvY = fragPosition.xz * scale;
        vec2 uvZ = fragPosition.xy * scale;

        vec4 cX = texture(propAlbedoRoughMap, uvX);
        vec4 cY = texture(propAlbedoRoughMap, uvY);
        vec4 cZ = texture(propAlbedoRoughMap, uvZ);
        vec4 cCombined = cX * blend.x + cY * blend.y + cZ * blend.z;
        albedo = cCombined.rgb;
        roughness = clamp(cCombined.a, 0.38, 0.98);

        vec3 tX = texture(propNormalMap, uvX).xyz * 2.0 - 1.0;
        vec3 tY = texture(propNormalMap, uvY).xyz * 2.0 - 1.0;
        vec3 tZ = texture(propNormalMap, uvZ).xyz * 2.0 - 1.0;
        vec3 worldPerturb = vec3(0.0, tX.y, tX.x) * blend.x +
                            vec3(tY.x, 0.0, tY.y) * blend.y +
                            vec3(tZ.x, tZ.y, 0.0) * blend.z;
        N = normalize(geoN + worldPerturb * 0.85);

        // Subtle macro strata & regional hue variation so large formations feel cohesive without tiling
        float strataWave = sin(fragPosition.y * 1.25 + sin(fragPosition.x * 0.16 + fragPosition.z * 0.13) * 1.5);
        float tint = 0.92 + 0.12 * strataWave + 0.08 * sin(fragPosition.x * 0.11 - fragPosition.z * 0.09);
        albedo *= tint;
    }

    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.001);

    float NDF = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(N, V, L, roughness);
    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 specular = (NDF * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 kD = vec3(1.0) - F;

    float shadow = ComputeShadowFactor(fragPosLightSpace, geoN, L);
    vec3 directRadiance = lightColor * NdotL * (1.0 - shadow * 0.80);
    vec3 directLighting = (kD * albedo + specular * specBoost) * directRadiance;

    float hemi = N.y * 0.5 + 0.5;
    vec3 skyBounce = mix(ambientColor, vec3(0.24, 0.25, 0.44), 0.45);
    vec3 groundBounce = vec3(0.22, 0.16, 0.20);
    float cavityAO = mix(0.72, 1.0, hemi);
    vec3 ambient = albedo * mix(groundBounce, skyBounce, hemi) * cavityAO;

    // Warm horizon rim-scatter separates silhouettes against twilight canyon haze
    float rim = pow(clamp(1.0 - NdotV, 0.0, 1.0), 3.0) * smoothstep(-0.2, 0.6, N.y);
    vec3 rimLight = albedo * lightColor * rim * 0.22;

    // Local cyan energy bounce onto rocks & flora near major crystal clusters
    vec3 crystalBounce = vec3(0.0);
    if (propMode != 2) {
        int lCount = min(crystalLightCount, 16);
        for (int i = 0; i < lCount; ++i) {
            vec3 toLight = crystalLights[i].xyz - fragPosition;
            float dist = length(toLight);
            float rad = crystalLights[i].w;
            if (dist < rad) {
                float atten = pow(1.0 - dist / rad, 1.85);
                float facing = clamp(dot(N, toLight / max(dist, 0.001)) * 0.5 + 0.5, 0.0, 1.0);
                crystalBounce += albedo * vec3(0.14, 0.80, 1.00) * atten * facing * 1.12;
            }
        }
    }

    vec3 litColor = ambient + directLighting + rimLight + crystalBounce + emissive;

    // Match terrain.fs twilight ground mist + atmospheric aerial perspective
    float distFog = 1.0 - exp(-max(viewDist - 18.0, 0.0) * 0.0095);
    float heightFactor = exp(-max(fragPosition.y - (-1.5), 0.0) * 0.055);
    float valleyMist = clamp(distFog * (0.42 + 0.58 * heightFactor), 0.0, 0.90);
    float farAerial = clamp((viewDist - 62.0) / 155.0, 0.0, 0.88);

    vec3 mistColor = mix(fogColor, vec3(0.24, 0.25, 0.44), 0.35);
    vec3 blendedFog = mix(mistColor, vec3(0.32, 0.31, 0.50), smoothstep(6.0, 38.0, fragPosition.y) * 0.65);
    float totalFog = clamp(max(valleyMist, farAerial), 0.0, 0.92);
    litColor = mix(litColor, blendedFog, totalFog);

    finalColor = vec4(litColor, 1.0);
}
