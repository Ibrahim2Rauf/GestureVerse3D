#version 330

in vec2 fragTexCoord;
in vec4 fragColor;

uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec2 resolution;
uniform int bloomEnabled;

out vec4 finalColor;

vec3 ACESFilm(vec3 x) {
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec3 ExtractBright(vec3 col) {
    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    // Trigger gentle bloom on sunlit highlights AND saturated cyan crystal energy without blowing out sky/sand
    float cyanEnergy = clamp(col.b * 0.75 + col.g * 0.45 - col.r * 0.95, 0.0, 1.0);
    float weight = max(smoothstep(0.76, 0.98, luma), smoothstep(0.45, 0.85, cyanEnergy) * 0.85);
    return col * weight;
}

void main() {
    vec3 color = texture(texture0, fragTexCoord).rgb;

    if (bloomEnabled != 0) {
        vec2 texel = 2.2 / max(resolution, vec2(1.0));
        vec3 bloom = vec3(0.0);
        bloom += ExtractBright(texture(texture0, fragTexCoord + vec2(-texel.x, -texel.y)).rgb);
        bloom += ExtractBright(texture(texture0, fragTexCoord + vec2( texel.x, -texel.y)).rgb);
        bloom += ExtractBright(texture(texture0, fragTexCoord + vec2(-texel.x,  texel.y)).rgb);
        bloom += ExtractBright(texture(texture0, fragTexCoord + vec2( texel.x,  texel.y)).rgb);
        bloom += ExtractBright(texture(texture0, fragTexCoord + vec2(0.0, -texel.y * 1.5)).rgb);
        bloom += ExtractBright(texture(texture0, fragTexCoord + vec2(0.0,  texel.y * 1.5)).rgb);
        bloom += ExtractBright(texture(texture0, fragTexCoord + vec2(-texel.x * 1.5, 0.0)).rgb);
        bloom += ExtractBright(texture(texture0, fragTexCoord + vec2( texel.x * 1.5, 0.0)).rgb);
        color += (bloom / 8.0) * 0.28;
    }

    // Gentle ACES filmic tone mapping (blended to preserve muted alien palette)
    vec3 mapped = ACESFilm(color * 1.08);
    color = mix(color, mapped, 0.55);

    // Subtle cinematic vignette
    vec2 centered = fragTexCoord - vec2(0.5);
    float vig = 1.0 - dot(centered, centered) * 0.28;
    color *= clamp(vig, 0.80, 1.0);

    finalColor = vec4(color, 1.0) * colDiffuse * fragColor;
}
