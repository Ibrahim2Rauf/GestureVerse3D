#version 330

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexTangent;
in mat4 instanceTransform;

uniform mat4 mvp;
uniform mat4 lightVP;
uniform int propMode;
uniform float uTime;

out vec3 fragPosition;
out vec3 fragLocalPos;
out vec2 fragTexCoord;
out vec3 fragNormal;
out vec3 fragTangent;
out vec3 fragBitangent;
out vec4 fragPosLightSpace;

void main() {
    vec3 pos = vertexPosition;
    fragLocalPos = vertexPosition;

    // Gentle breeze sway for alien flora foliage (propMode == 1) anchored at stem base
    // glTF V=0 corresponds to top of texture (leaf tip), V=1 corresponds to bottom (bark)
    if (propMode == 1 && (1.0 - vertexTexCoord.y) > 0.35) {
        vec3 instOrigin = vec3(instanceTransform[3][0], instanceTransform[3][1], instanceTransform[3][2]);
        float swayAmp = clamp(pos.y * 0.018, 0.0, 0.08);
        float phase = uTime * 1.55 + instOrigin.x * 0.63 + instOrigin.z * 0.51 + pos.x * 0.9;
        pos.x += sin(phase) * swayAmp;
        pos.z += cos(phase * 0.83) * swayAmp * 0.75;
    }

    vec4 worldPos = instanceTransform * vec4(pos, 1.0);
    fragPosition = worldPos.xyz;
    fragTexCoord = vertexTexCoord;

    mat3 normalMat = transpose(inverse(mat3(instanceTransform)));
    vec3 N = normalize(normalMat * vertexNormal);
    vec3 T = normalize(mat3(instanceTransform) * vertexTangent.xyz);
    T = normalize(T - dot(T, N) * N);
    vec3 B = cross(N, T) * vertexTangent.w;

    fragNormal = N;
    fragTangent = T;
    fragBitangent = B;
    fragPosLightSpace = lightVP * worldPos;
    gl_Position = mvp * worldPos;
}
