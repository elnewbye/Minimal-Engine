#version 330

in vec2 fragTexCoord;
in vec4 fragColor;

out vec4 finalColor;

uniform float uTime;
uniform float uHeat;       // 0.0 a 1.0 (calor de la nave)
uniform float uRwrLock;    // 0.0 a 1.0 (nivel de fijación enemiga)
uniform float uRcsHealth;  // 0.0 a 1.0 (integridad de la nave)
uniform float uHijack;     // 0.0 = libre, 1.0 = As (ópera), 2.0 = Crucero

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

// Curvatura de monitor CRT viejo
vec2 curveUV(vec2 uv) {
    uv = uv * 2.0 - 1.0;
    vec2 offset = abs(uv.yx) / vec2(5.5, 4.5);
    uv = uv + uv * offset * offset;
    return uv * 0.5 + 0.5;
}

void main() {
    // Temblor horizontal si el RCS está dañado o hay secuestro de radio
    vec2 uv = fragTexCoord;
    float glitch = (1.0 - uRcsHealth) * 0.015 + (uHijack > 0.5 ? 0.008 : 0.0);
    uv.x += (hash(vec2(floor(uv.y * 40.0), floor(uTime * 24.0))) - 0.5) * glitch;

    uv = curveUV(uv);

    // Bordes negros fuera del cristal curvo
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        finalColor = vec4(0.02, 0.02, 0.02, 1.0);
        return;
    }

    // Color base fósforo: verde chatarra -> ámbar -> rojo sobrecalentado
    vec3 colCool = vec3(0.15, 0.95, 0.45);
    vec3 colWarn = vec3(1.00, 0.65, 0.10);
    vec3 colHot  = vec3(1.00, 0.15, 0.10);
    vec3 phosphor = mix(colCool, colWarn, smoothstep(0.35, 0.75, uHeat));
    phosphor = mix(phosphor, colHot, smoothstep(0.75, 1.0, uHeat));

    float ink = 0.0;

    // 1. RADAR CIRCULAR (centro ligeramente abajo)
    vec2 rUv = (uv - vec2(0.45, 0.56)) * vec2(1.0, 1.0);
    float dist = length(rUv);
    float ang = atan(rUv.y, rUv.x);

    // Anillos del radar
    ink += smoothstep(0.006, 0.001, abs(dist - 0.30));
    ink += smoothstep(0.004, 0.001, abs(dist - 0.16)) * 0.6;
    // Cruz central
    if (dist < 0.30) {
        ink += smoothstep(0.003, 0.0005, abs(rUv.x)) * 0.35;
        ink += smoothstep(0.003, 0.0005, abs(rUv.y)) * 0.35;
        // Haz de barrido rotatorio
        float sweep = mod(ang + uTime * 2.5, 6.28318);
        ink += smoothstep(0.9, 0.0, sweep) * 0.45;
    }

    // 2. OSCILOSCOPIO DE RADIO / RWR (franja superior)
    if (uv.y > 0.08 && uv.y < 0.22 && uv.x > 0.10 && uv.x < 0.80) {
        float freq = 18.0 + uRwrLock * 55.0 + (uHijack > 0.5 ? 30.0 : 0.0);
        float amp  = 0.015 + uRwrLock * 0.045 + (uHijack > 0.5 ? 0.025 : 0.0);
        float wave = 0.15 + sin(uv.x * freq + uTime * (8.0 + uRwrLock * 25.0)) * amp;
        ink += smoothstep(0.008, 0.001, abs(uv.y - wave));
    }

    // 3. BARRA TÉRMICA VERTICAL (derecha)
    if (uv.x > 0.85 && uv.x < 0.91 && uv.y > 0.25 && uv.y < 0.85) {
        // Marco
        float bx = min(abs(uv.x - 0.85), abs(uv.x - 0.91));
        float by = min(abs(uv.y - 0.25), abs(uv.y - 0.85));
        ink += smoothstep(0.005, 0.001, min(bx, by));
        // Relleno según uHeat (de abajo hacia arriba)
        float fill = (0.85 - uv.y) / 0.60;
        if (fill <= uHeat) ink += 0.75;
    }

    // Scanlines + estática analógica + parpadeo por daño
    float scanline = 0.82 + 0.18 * sin(uv.y * 280.0);
    float staticNoise = hash(uv * 300.0 + uTime * 60.0) * (0.06 + (1.0 - uRcsHealth) * 0.25);
    float flicker = 1.0 - ((1.0 - uRcsHealth) * 0.35 * step(0.85, hash(vec2(uTime * 15.0, 1.0))));

    vec3 bg = phosphor * 0.06;
    vec3 color = (bg + phosphor * (ink + staticNoise)) * scanline * flicker;

    // Viñeta en las esquinas del tubo
    float vig = 16.0 * uv.x * uv.y * (1.0 - uv.x) * (1.0 - uv.y);
    color *= pow(vig, 0.22);

    finalColor = vec4(color, 1.0);
}
