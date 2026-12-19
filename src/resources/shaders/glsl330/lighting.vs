#version 330

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
in vec3 vertexNormal;

uniform mat4 matModel;
uniform mat4 matView;
uniform mat4 matProjection;

out vec3 fragPosition;
out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragNormal;

void main() {
    vec4 worldPos = matModel * vec4(vertexPosition, 1.0);
    fragPosition  = worldPos.xyz;
    fragTexCoord  = vertexTexCoord;
    fragColor     = vertexColor;
    fragNormal    = normalize(mat3(transpose(inverse(matModel))) * vertexNormal);

    gl_Position = matProjection * matView * worldPos;
}
