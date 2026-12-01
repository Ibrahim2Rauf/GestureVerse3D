#version 330

in vec3 fragPosition;
in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragNormal;
in vec3 fragTangent;
in vec3 fragBitangent;
in vec4 fragPosLightSpace;

uniform sampler2D texture0;
uniform sampler2D normalMap;
uniform int useNormalMap;

uniform vec4 colDiffuse;
uniform vec3 viewPos;
uniform vec3 lightDir;
uniform vec3 lightColor;
uniform vec3 ambientColor;
uniform vec3 fogColor;
uniform sampler2D shadowMap;
uniform int shadowMapResolution;
uniform int shadowsEnabled;
uniform vec4 crystalLights[16];
uniform int crystalLightCount;

out vec4 finalColor;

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
    vec3 normal = normalize(fragNormal);
    if (useNormalMap == 1 && length(fragTangent) > 0.1 && length(fragBitangent) > 0.1) {
        vec3 mapN = texture(normalMap, fragTexCoord).xyz * 2.0 - 1.0;
        mat3 tbn = mat3(normalize(fragTangent), normalize(fragBitangent), normal);
        normal = normalize(tbn * mapN);
    }

    vec3 lDir = normalize(lightDir);
    vec3 toView = viewPos - fragPosition;
    float viewDist = length(toView);
    vec3 vDir = toView / max(viewDist, 0.0001);

    float diff = max(dot(normal, lDir), 0.0);
    vec3 halfDir = normalize(lDir + vDir);
    float fresnel = pow(1.0 - max(dot(normal, vDir), 0.0), 3.0);

    vec4 texel = texture(texture0, fragTexCoord);
    vec3 baseColor = texel.rgb * fragColor.rgb * colDiffuse.rgb;

    // Detect cyan energy accents (helmet visor, chest reactor, rear spinal conduits)
    float isCyanGlow = smoothstep(0.62, 0.85, baseColor.b) * smoothstep(0.32, 0.14, baseColor.r);
    // Estimate metallic armor plates vs matte dark tactical fabric
    float maxCh = max(baseColor.r, max(baseColor.g, baseColor.b));
    float minCh = min(baseColor.r, min(baseColor.g, baseColor.b));
    float neutral = 1.0 - clamp((maxCh - minCh) * 2.8, 0.0, 1.0);
    float metallicArmor = smoothstep(0.11, 0.25, maxCh) * neutral * (1.0 - isCyanGlow);

    float specPower = mix(24.0, 64.0, metallicArmor);
    float specStrength = mix(0.14, 0.62, metallicArmor);
    float spec = pow(max(dot(normal, halfDir), 0.0), specPower) * specStrength;

    float shadow = ComputeShadowFactor(fragPosLightSpace, normal, lDir);

    float hemi = normal.y * 0.5 + 0.5;
    vec3 hemiAmbient = mix(ambientColor * 0.78, ambientColor * 1.32, hemi);
    vec3 rimLight = mix(vec3(0.20, 0.25, 0.42), vec3(0.22, 0.78, 1.0), isCyanGlow) * fresnel * (0.28 + 0.36 * metallicArmor);

    vec3 crystalBounce = vec3(0.0);
    int cLim = min(crystalLightCount, 16);
    for (int i = 0; i < cLim; ++i) {
        vec3 toLight = crystalLights[i].xyz - fragPosition;
        float dist = length(toLight);
        float radius = max(crystalLights[i].w, 0.01);
        if (dist < radius) {
            float att = pow(1.0 - dist / radius, 2.0);
            float ndotl = max(dot(normal, toLight / max(dist, 0.001)), 0.0) * 0.65 + 0.35;
            crystalBounce += vec3(0.12, 0.78, 1.0) * (att * ndotl * 0.75);
        }
    }

    vec3 specTint = mix(lightColor, max(baseColor * 1.6, vec3(0.50)), metallicArmor * 0.72);
    vec3 litColor = baseColor * (hemiAmbient + lightColor * diff * (1.0 - shadow * 0.78) + crystalBounce) +
                    specTint * spec * (1.0 - shadow * 0.85) + rimLight;

    // Self-illuminated visor, chest core, and rear spine conduits
    litColor += baseColor * (1.55 + 0.35 * (1.0 - fresnel)) * isCyanGlow;

    float distFog = 1.0 - exp(-max(viewDist - 18.0, 0.0) * 0.0095);
    float heightFactor = exp(-max(fragPosition.y - (-1.5), 0.0) * 0.055);
    float valleyMist = clamp(distFog * (0.42 + 0.58 * heightFactor), 0.0, 0.90);
    float farAerial = clamp((viewDist - 62.0) / 155.0, 0.0, 0.88);

    vec3 mistColor = mix(fogColor, vec3(0.24, 0.25, 0.44), 0.35);
    vec3 blendedFog = mix(mistColor, vec3(0.32, 0.31, 0.50), smoothstep(6.0, 38.0, fragPosition.y) * 0.65);
    float totalFog = clamp(max(valleyMist, farAerial), 0.0, 0.92);
    litColor = mix(litColor, blendedFog, totalFog);

    finalColor = vec4(litColor, texel.a * fragColor.a * colDiffuse.a);
}
