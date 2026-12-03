#version 330

in vec2 fragTexCoord;
in vec3 fragWorldPos;
in vec4 fragColor;

out vec4 finalColor;

uniform vec3 viewPos;

void main() {
    // Distancia al borde de la cara (UV de 0 a 1)
    vec2 edgeDist = min(fragTexCoord, 1.0 - fragTexCoord);
    float d = min(edgeDist.x, edgeDist.y);

    const float thickness = 0.032;
    float fw = fwidth(d);

    // Interior negro sólido ultra-rápido: ocluye lo que hay detrás y evita calcular niebla
    if (d > thickness + fw) {
        finalColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    // Solo calculamos niebla y color en las aristas visibles
    vec3 delta = fragWorldPos - viewPos;
    float dist = sqrt(dot(delta, delta));
    float fog = clamp(1.0 - dist * 0.0002083333, 0.06, 1.0);

    float line = 1.0 - smoothstep(thickness - fw, thickness + fw, d);
    vec3 wireTint = mix(vec3(0.18, 0.95, 0.55), fragColor.rgb, 0.45);
    vec3 edgeCol  = wireTint * (1.35 * fog);

    finalColor = vec4(edgeCol * line, 1.0);
}
