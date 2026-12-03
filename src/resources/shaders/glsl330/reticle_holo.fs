#version 330

in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;

uniform float uTime;
uniform float uHeat;      // 0.0 a 1.0
uniform float uRwrLock;   // 0.0 a 1.0
uniform float uManeuver;  // 0.0 = vuelo normal, 1.0 = modo maniobra (mira cerrada)
uniform float uRcsLocked; // 1.0 si el empuje está bloqueado por giro RCS

float sdBox(vec2 p, vec2 b) {
    vec2 d = abs(p) - b;
    return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0);
}

void main() {
    // Coordenadas centradas en (-1 a 1)
    vec2 p = fragTexCoord * 2.0 - 1.0;
    float d = length(p);
    float ang = atan(p.y, p.x);

    // El radio de la mira se cierra en Modo Maniobra para disparos quirúrgicos
    float ringR = mix(0.42, 0.24, uManeuver);
    float ink = 0.0;

    // 1. Punto central nítido
    ink += smoothstep(0.025, 0.008, d);

    // 2. Anillo segmentado (4 arcos con huecos en los ejes)
    float ring = smoothstep(0.015, 0.003, abs(d - ringR));
    float gaps = smoothstep(0.18, 0.26, abs(sin(ang * 2.0)));
    ink += ring * gaps * 0.85;

    // 3. Marcas laterales de horizonte (estadímetro)
    float tickL = sdBox(p - vec2(-ringR - 0.14, 0.0), vec2(0.08, 0.008));
    float tickR = sdBox(p - vec2( ringR + 0.14, 0.0), vec2(0.08, 0.008));
    float tickB = sdBox(p - vec2(0.0,  ringR + 0.12), vec2(0.008, 0.06));
    ink += smoothstep(0.01, 0.0, min(min(tickL, tickR), tickB)) * 0.75;

    // 4. Anillo exterior de alerta RWR cuando te fijan
    if (uRwrLock > 0.1) {
        float pulse = 0.5 + 0.5 * sin(uTime * (10.0 + uRwrLock * 25.0));
        float warnRing = smoothstep(0.012, 0.002, abs(d - (ringR + 0.10)));
        ink += warnRing * uRwrLock * pulse;
    }

    // Color holográfico: cian frío -> ámbar calor -> rojo alerta RWR
    vec3 colBase = vec3(0.20, 0.95, 0.85);
    vec3 colHot  = vec3(1.00, 0.55, 0.10);
    vec3 colLock = vec3(1.00, 0.12, 0.12);

    vec3 col = mix(colBase, colHot, smoothstep(0.5, 1.0, uHeat));
    col = mix(col, colLock, smoothstep(0.4, 0.9, uRwrLock));

    // Parpadeo sutil de proyección óptica
    float flicker = 0.92 + 0.08 * sin(uTime * 60.0);
    float alpha = clamp(ink * flicker, 0.0, 1.0);

    finalColor = vec4(col * 1.4, alpha);
}
