#version 330

in vec3 fragPosition;
in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragNormal;

uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec4 ambient;
uniform vec3 viewPos;

struct Light {
    int type;
    int enabled;
    vec3 position;
    vec3 target;
    vec4 color;
};

uniform Light lights[4];
out vec4 finalColor;

void main() {
    vec3 normal = normalize(fragNormal);
    vec4 texelColor = texture(texture0, fragTexCoord);
    vec3 baseColor = texelColor.rgb * colDiffuse.rgb * fragColor.rgb;
    vec3 lightColor = ambient.rgb;

    for (int i = 0; i < 4; i++) {
        if (lights[i].enabled == 1) {
            vec3 lightDir;
            if (lights[i].type == 0) {
                lightDir = normalize(lights[i].position - lights[i].target);
            } else {
                lightDir = normalize(lights[i].position - fragPosition);
            }
            float diff = max(dot(normal, lightDir), 0.0);
            lightColor += diff * lights[i].color.rgb;
        }
    }

    vec3 lit = baseColor * lightColor;
    float alpha = texelColor.a * colDiffuse.a * fragColor.a;
    finalColor = vec4(pow(max(lit, vec3(0.0)), vec3(1.0 / 2.2)), alpha);
}
