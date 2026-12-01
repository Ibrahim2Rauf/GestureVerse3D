#version 330

in vec3 fragPosition;
in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragNormal;
in vec3 fragTangent;
in vec3 fragBitangent;
in vec4 fragPosLightSpace;

uniform vec3 viewPos;
uniform vec3 lightDir;
uniform vec3 lightColor;
uniform vec3 ambientColor;
uniform vec3 fogColor;

uniform sampler2D sandAlbedoRoughMap;
uniform sampler2D sandNormalMap;
uniform sampler2D soilAlbedoRoughMap;
uniform sampler2D soilNormalMap;
uniform sampler2D cliffAlbedoRoughMap;
uniform sampler2D cliffNormalMap;
uniform int hasPbrTextures;

uniform sampler2D shadowMap;
uniform int shadowMapResolution;
uniform int shadowsEnabled;

uniform vec4 crystalLights[16];  // xyz = world position, w = radius
uniform int crystalLightCount;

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

vec4 SampleDualScale(sampler2D tex, vec2 uv) {
    vec4 a = texture(tex, uv);
    vec2 rotUv = vec2(uv.x * 0.80 - uv.y * 0.60, uv.x * 0.60 + uv.y * 0.80);
    vec4 b = texture(tex, rotUv * 0.29 + vec2(0.41, 0.73));
    return mix(a, b, 0.42);
}

vec3 SampleDualScaleNormal(sampler2D tex, vec2 uv) {
    vec3 nA = texture(tex, uv).xyz * 2.0 - 1.0;
    vec2 rotUv = vec2(uv.x * 0.80 - uv.y * 0.60, uv.x * 0.60 + uv.y * 0.80);
    vec3 nB = texture(tex, rotUv * 0.29 + vec2(0.41, 0.73)).xyz * 2.0 - 1.0;
    return normalize(vec3(nA.xy + nB.xy * 0.55, nA.z));
}

void SampleTriplanarCliff(vec3 worldPos, vec3 worldN, out vec3 outAlbedo,
                          out float outRoughness, out vec3 outWorldNormal) {
    vec3 blend = pow(abs(worldN), vec3(4.0));
    blend /= max(blend.x + blend.y + blend.z, 0.0001);

    const float scale = 0.085;
    vec2 uvX = worldPos.zy * scale;
    vec2 uvY = worldPos.xz * scale;
    vec2 uvZ = worldPos.xy * scale;

    vec4 cX = texture(cliffAlbedoRoughMap, uvX);
    vec4 cY = texture(cliffAlbedoRoughMap, uvY);
    vec4 cZ = texture(cliffAlbedoRoughMap, uvZ);
    vec4 cCombined = cX * blend.x + cY * blend.y + cZ * blend.z;
    outAlbedo = cCombined.rgb;
    outRoughness = cCombined.a;

    // Whiteout triplanar normal mapping in world space
    vec3 tX = texture(cliffNormalMap, uvX).xyz * 2.0 - 1.0;
    vec3 tY = texture(cliffNormalMap, uvY).xyz * 2.0 - 1.0;
    vec3 tZ = texture(cliffNormalMap, uvZ).xyz * 2.0 - 1.0;

    vec3 nX = vec3(0.0, tX.y, tX.x);
    vec3 nY = vec3(tY.x, 0.0, tY.y);
    vec3 nZ = vec3(tZ.x, tZ.y, 0.0);

    outWorldNormal = normalize(worldN + (nX * blend.x + nY * blend.y + nZ * blend.z) * 0.85);
}

void main() {
    vec3 geoN = normalize(fragNormal);
    vec3 T = normalize(fragTangent);
    vec3 B = normalize(fragBitangent);
    mat3 TBN = mat3(T, B, geoN);

    float wSand = fragColor.r;
    float wSoil = fragColor.g;
    float wCliff = fragColor.b;
    float macroAO = fragColor.a;

    vec3 albedo = vec3(0.45, 0.34, 0.28);
    float roughness = 0.82;
    vec3 N = geoN;

    if (hasPbrTextures != 0) {
        vec4 sandAR = SampleDualScale(sandAlbedoRoughMap, fragTexCoord * 1.15);
        vec4 soilAR = SampleDualScale(soilAlbedoRoughMap, fragTexCoord * 1.35);
        vec3 sandTN = SampleDualScaleNormal(sandNormalMap, fragTexCoord * 1.15);
        vec3 soilTN = SampleDualScaleNormal(soilNormalMap, fragTexCoord * 1.35);

        vec3 cliffAlbedo;
        float cliffRough;
        vec3 cliffWorldN;
        SampleTriplanarCliff(fragPosition, geoN, cliffAlbedo, cliffRough, cliffWorldN);

        // Cohesive macro horizontal sandstone strata matching instanced rock formations
        float cliffStrata = 0.90 + 0.14 * sin(fragPosition.y * 1.25 + sin(fragPosition.x * 0.16 + fragPosition.z * 0.13) * 1.5);
        cliffAlbedo *= cliffStrata;

        // World-space macro geological mottling breaks up floor uniformity without artificial contrast
        float macroGeo = 0.5 + 0.5 * sin(fragPosition.x * 0.085 + cos(fragPosition.z * 0.075) * 1.8)
                                   * cos(fragPosition.z * 0.062 - sin(fragPosition.x * 0.09) * 1.4);
        float trailGrit = smoothstep(0.32, 0.78, macroGeo);

        // Height-modulated blend so sand settles naturally into crevices & gravelly soil/bedrock shows on ridges
        float hSand = sandAR.a * 0.35 + wSand * (1.08 - 0.25 * trailGrit);
        float hSoil = (1.0 - soilAR.a) * 0.32 + wSoil + 0.24 * trailGrit * (1.0 - wCliff);
        float hCliff = (1.0 - cliffRough) * 0.30 + wCliff;

        float maxH = max(max(hSand, hSoil), hCliff) - 0.20;
        float bSand = max(hSand - maxH, 0.0) * (wSand + 0.02);
        float bSoil = max(hSoil - maxH, 0.0) * (wSoil + 0.08 * trailGrit + 0.005);
        float bCliff = max(hCliff - maxH, 0.0) * (wCliff + 0.001);
        float bSum = max(bSand + bSoil + bCliff, 0.0001);
        bSand /= bSum;
        bSoil /= bSum;
        bCliff /= bSum;

        albedo = sandAR.rgb * bSand + soilAR.rgb * bSoil + cliffAlbedo * bCliff;
        roughness = clamp(sandAR.a * bSand + soilAR.a * bSoil + cliffRough * bCliff, 0.38, 0.98);

        vec3 floorWorldN = normalize(TBN * normalize(sandTN * bSand + soilTN * bSoil + vec3(0.0, 0.0, 1.0) * bCliff));
        N = normalize(mix(floorWorldN, cliffWorldN, bCliff));

        // Subtle macro terrain tint variation to prevent broad monotony
        float macroTint = 0.88 + 0.20 * macroGeo;
        albedo *= macroTint;
    }

    vec3 L = normalize(lightDir);
    vec3 toView = viewPos - fragPosition;
    float viewDist = length(toView);
    vec3 V = toView / max(viewDist, 0.0001);
    vec3 H = normalize(L + V);

    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.001);

    // Cook-Torrance specular BRDF + energy-conserving diffuse
    vec3 F0 = vec3(0.04);
    float NDF = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(N, V, L, roughness);
    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 specular = (NDF * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 kD = vec3(1.0) - F;

    float shadow = ComputeShadowFactor(fragPosLightSpace, geoN, L);
    vec3 directRadiance = lightColor * NdotL * (1.0 - shadow * 0.85);
    vec3 directLighting = (kD * albedo + specular * 0.65) * directRadiance;

    // Hemisphere ambient (cool twilight sky above, muted alien ground bounce below)
    float hemi = N.y * 0.5 + 0.5;
    vec3 skyBounce = mix(ambientColor, vec3(0.24, 0.25, 0.44), 0.45);
    vec3 groundBounce = vec3(0.22, 0.16, 0.20);
    vec3 ambient = albedo * mix(groundBounce, skyBounce, hemi) * macroAO;

    // Subtle local cyan energy pool cast onto terrain around major crystal formations
    vec3 crystalBounce = vec3(0.0);
    int lCount = min(crystalLightCount, 16);
    for (int i = 0; i < lCount; ++i) {
        vec3 toLight = crystalLights[i].xyz - fragPosition;
        float dist = length(toLight);
        float rad = crystalLights[i].w;
        if (dist < rad) {
            float atten = pow(1.0 - dist / rad, 1.85);
            float facing = clamp(dot(N, toLight / max(dist, 0.001)) * 0.5 + 0.5, 0.0, 1.0);
            crystalBounce += albedo * vec3(0.14, 0.80, 1.00) * atten * facing * 1.15;
        }
    }

    vec3 litColor = ambient + directLighting + crystalBounce;

    // Spooky twilight ground mist + cool blue-violet aerial perspective across distance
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
