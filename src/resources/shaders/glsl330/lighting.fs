#version 330

in vec3 fragPosition;
in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragNormal;

uniform sampler2D texture0; // La textura del objeto
uniform vec4 ambient;       // Tu luz azulada {0.15, 0.18, 0.22, 1.0}
uniform vec3 viewPos;

struct Light {
    int enabled;
    vec3 position;
    vec4 color;
    // ... otros campos si los usas
};

uniform Light lights[4];
out vec4 finalColor;

void main() {
    vec3 normal = normalize(fragNormal);
    vec4 texelColor = texture(texture0, fragTexCoord);
    vec3 lightColor = ambient.rgb;

    for (int i = 0; i < 4; i++) {
        if (lights[i].enabled == 1) {
            vec3 lightDir = normalize(lights[i].position - fragPosition);
            float diff = max(dot(normal, lightDir), 0.0);
            lightColor += diff * lights[i].color.rgb;
        }
    }

    // Combinación final
    finalColor = texelColor * vec4(lightColor, 1.0) * fragColor;

    // CORRECCIÓN GAMMA (Lo que hace que se vea natural)
    finalColor.rgb = pow(finalColor.rgb, vec3(1.0/2.2));
}
