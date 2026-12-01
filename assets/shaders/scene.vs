#version 330

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexTangent;
in vec4 vertexColor;

uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
uniform mat4 lightVP;

out vec3 fragPosition;
out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragNormal;
out vec3 fragTangent;
out vec3 fragBitangent;
out vec4 fragPosLightSpace;

void main() {
    vec4 worldPos = matModel * vec4(vertexPosition, 1.0);
    fragPosition = worldPos.xyz;
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;

    vec3 N = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
    if (length(vertexTangent.xyz) > 0.01) {
        vec3 T = normalize(vec3(matModel * vec4(vertexTangent.xyz, 0.0)));
        T = normalize(T - dot(T, N) * N);
        vec3 B = cross(N, T) * vertexTangent.w;
        fragTangent = T;
        fragBitangent = B;
    } else {
        fragTangent = vec3(0.0);
        fragBitangent = vec3(0.0);
    }

    fragNormal = N;
    fragPosLightSpace = lightVP * worldPos;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
