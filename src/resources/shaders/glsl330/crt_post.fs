#version 330

in vec2 fragTexCoord;
in vec4 fragColor;

out vec4 finalColor;

uniform sampler2D texture0;
uniform vec4 colDiffuse;

uniform float uTime = 0.0;
uniform float uFisheyeStrength    = 0.0;   // [0.0 .. 1.0] 0.0 = sin doblar bordes
uniform float uVhsStrength        = 0.035; // [0.0 .. 1.5] línea de tracking y textura VHS
uniform float uAberrationStrength = .75;   // [0.0 .. 5.0] separación RGB muy leve
uniform float uBlurStrength       = 0.20;  // [0.0 .. 3.0] suavizado ligero de cinta
uniform float uNoiseStrength      = 0.025; // [0.0 .. 0.3] grano de cámara casera
uniform float uVignetteStrength   = 0.8;   // [0.0 .. 1.0] oscurecimiento de bordes/esquinas
uniform float uScanlineStrength   = 0.092; // [0.0 .. 1.0] líneas horizontales
uniform float uDistortionStrength = 0.06;  // [0.0 .. 1.0] micro-onda VHS
uniform float uGhostStrength      = 0.02;  // [0.0 .. 0.3] eco/ghosting
uniform float uFlickerStrength    = 0.009; // [0.0 .. 0.1] parpadeo leve

// Saturación y bloom más marcados en luces
uniform float uLightSaturation    = 0.35;  // [0.0 .. 2.5] saturación en zonas iluminadas
uniform float uLightBloom         = 0.15;  // [0.0 .. 2.0] sangrado/halo en luces brillantes

// Oscuridad fuerte: se ve mucho menos fuera de la luz directa
uniform float uDarkThreshold      = 0.62;  // [0.05 .. 0.95] sube este valor para ocultar más escena
uniform float uMinDarkFloor       = 0.0;   // [0.0 .. 0.1] 0.0 = negro puro en zonas sin luz

float rand(vec2 co) {
    return fract(sin(dot(co, vec2(12.9898, 78.233))) * 43758.5453);
}

float hash1(float n) {
    return fract(sin(n) * 43758.5453123);
}

vec2 applyFisheye(vec2 uv, float strength) {
    if (abs(strength) < 0.0001) return uv;

    vec2 centered = uv * 2.0 - 1.0;
    vec2 texSize = vec2(textureSize(texture0, 0));
    float aspect = (texSize.y > 0.0) ? (texSize.x / texSize.y) : (16.0 / 9.0);

    vec2 p = vec2(centered.x * aspect, centered.y);
    float r2 = dot(p, p);

    float k = strength * 0.55;
    float factor = 1.0 + k * r2 + (k * 0.40) * r2 * r2;

    vec2 warpedCentered = vec2((p.x * factor) / aspect, p.y * factor);
    return warpedCentered * 0.5 + 0.5;
}

vec3 blurSample(vec2 uv, float amount) {
    vec2 texSize = vec2(textureSize(texture0, 0));
    vec2 texel = (texSize.x > 0.0 && texSize.y > 0.0) ? (1.0 / texSize) : vec2(1.0 / 1920.0, 1.0 / 1080.0);
    texel *= (0.6 + amount * 0.9);

    vec3 col = texture(texture0, uv).rgb * 3.0;
    col += texture(texture0, uv + vec2(texel.x, 0.0)).rgb;
    col += texture(texture0, uv - vec2(texel.x, 0.0)).rgb;
    col += texture(texture0, uv + vec2(0.0, texel.y)).rgb;
    col += texture(texture0, uv - vec2(0.0, texel.y)).rgb;
    return col / 7.0;
}

// Halo / bloom y saturación intensificada en zonas iluminadas
vec3 applyLightGlowAndSaturation(vec2 uv, vec3 col, float satAmount, float bloomAmount) {
    vec2 texSize = vec2(textureSize(texture0, 0));
    vec2 texel = (texSize.x > 0.0 && texSize.y > 0.0) ? (1.0 / texSize) : vec2(1.0 / 1920.0, 1.0 / 1080.0);

    vec2 nearStep = texel * 4.5;
    vec2 farStep  = texel * 11.0;

    vec3 haloNear = vec3(0.0);
    haloNear += max(texture(texture0, clamp(uv + vec2(nearStep.x, 0.0), 0.0, 1.0)).rgb - 0.42, 0.0);
    haloNear += max(texture(texture0, clamp(uv - vec2(nearStep.x, 0.0), 0.0, 1.0)).rgb - 0.42, 0.0);
    haloNear += max(texture(texture0, clamp(uv + vec2(0.0, nearStep.y), 0.0, 1.0)).rgb - 0.42, 0.0);
    haloNear += max(texture(texture0, clamp(uv - vec2(0.0, nearStep.y), 0.0, 1.0)).rgb - 0.42, 0.0);
    haloNear += max(texture(texture0, clamp(uv + nearStep, 0.0, 1.0)).rgb - 0.42, 0.0);
    haloNear += max(texture(texture0, clamp(uv - nearStep, 0.0, 1.0)).rgb - 0.42, 0.0);
    haloNear /= 6.0;

    vec3 haloFar = vec3(0.0);
    haloFar += max(texture(texture0, clamp(uv + vec2(farStep.x, 0.0), 0.0, 1.0)).rgb - 0.48, 0.0);
    haloFar += max(texture(texture0, clamp(uv - vec2(farStep.x, 0.0), 0.0, 1.0)).rgb - 0.48, 0.0);
    haloFar += max(texture(texture0, clamp(uv + vec2(0.0, farStep.y), 0.0, 1.0)).rgb - 0.48, 0.0);
    haloFar += max(texture(texture0, clamp(uv - vec2(0.0, farStep.y), 0.0, 1.0)).rgb - 0.48, 0.0);
    haloFar += max(texture(texture0, clamp(uv + vec2(farStep.x, -farStep.y), 0.0, 1.0)).rgb - 0.48, 0.0);
    haloFar += max(texture(texture0, clamp(uv + vec2(-farStep.x, farStep.y), 0.0, 1.0)).rgb - 0.48, 0.0);
    haloFar /= 6.0;

    float luma = dot(col, vec3(0.299, 0.587, 0.114));
    float lightMask = smoothstep(0.32, 0.85, luma);

    vec3 satCol = mix(vec3(luma), col, 1.0 + satAmount * (0.45 + 0.75 * lightMask));
    float haloLuma = dot(haloNear + haloFar, vec3(0.299, 0.587, 0.114));
    vec3 satHalo = mix(vec3(haloLuma), haloNear * 1.15 + haloFar * 0.85, 1.0 + satAmount * 0.75);

    return satCol + satHalo * bloomAmount * 3.2;
}

void main() {
    vec2 uv = applyFisheye(fragTexCoord, uFisheyeStrength);
    uv = clamp(uv, 0.0, 1.0);

    // Línea / banda de tracking VHS que recorre la pantalla
    float trackBandPos = fract(uTime * 0.13);
    float distToBand = abs(uv.y - trackBandPos);
    float vhsTrack = exp(-distToBand * distToBand * 480.0) * uVhsStrength;

    float fineWave = sin(uv.y * 220.0 + uTime * 9.0) * 0.0010 * uDistortionStrength;
    float trackShift = (hash1(floor(uv.y * 160.0) + floor(uTime * 18.0)) - 0.5) * 0.0045 * vhsTrack;
    uv.x = clamp(uv.x + fineWave + trackShift, 0.0, 1.0);

    // Aberración cromática contenida para no duplicar geometría ni bordes
    vec2 fromCenter = uv - 0.5;
    float edgeFactor = length(fromCenter) * 1.41421356;
    float chromaOffset = (0.0008 + 0.0014 * edgeFactor) * uAberrationStrength + 0.0010 * uVhsStrength;

    float r = texture(texture0, clamp(uv + vec2(chromaOffset, 0.0), 0.0, 1.0)).r;
    float g = texture(texture0, uv).g;
    float b = texture(texture0, clamp(uv - vec2(chromaOffset, 0.0), 0.0, 1.0)).b;
    vec3 col = vec3(r, g, b);

    // Suavizado ligero para ayudar a disimular bordes duros o texturas pixeladas
    col = mix(col, blurSample(uv, clamp(uBlurStrength, 0.0, 3.0)), clamp(uBlurStrength * 0.35, 0.0, 0.55));

    // Ghosting muy suave
    vec2 ghostUv = clamp(vec2(uv.x - 0.005 * (0.5 + uVhsStrength * 0.5), uv.y), 0.0, 1.0);
    vec3 ghostCol = texture(texture0, ghostUv).rgb;
    col = mix(col, ghostCol, clamp(uGhostStrength * 0.7, 0.0, 0.2));

    // Bloom y saturación intensificados en las luces
    col = applyLightGlowAndSaturation(uv, col, max(0.0, uLightSaturation), max(0.0, uLightBloom));

    // Scanlines
    float scanline = sin(uv.y * 760.0 + sin(uTime * 5.0) * 6.0) * 0.5 + 0.5;
    col *= 1.0 - scanline * uScanlineStrength;

    // Corte fuerte a oscuridad para dejar visible sobre todo lo iluminado
    float luma = dot(max(col, vec3(0.0)), vec3(0.299, 0.587, 0.114));
    float t0 = clamp(uMinDarkFloor, 0.0, 0.15);
    float t1 = max(t0 + 0.08, uDarkThreshold);
    float darkGate = smoothstep(t0, t1, luma);
    darkGate = pow(darkGate, 2.2);

    vec3 contrasted = pow(max(col, vec3(0.0)), vec3(1.28));
    col = mix(vec3(t0), contrasted, darkGate);

    // Grano y tracking aplicados después para mantener oscuridad limpia
    float grain = (rand(uv * vec2(1920.0, 1080.0) + fract(uTime * 60.0) * 137.0) - 0.5) * 2.0 * uNoiseStrength;
    col += grain * mix(0.08, 1.0, darkGate);
    col += vec3(0.08, 0.08, 0.09) * vhsTrack * (0.5 + 0.5 * scanline) * mix(0.1, 1.0, darkGate);

    // Flicker muy leve
    float flicker = 1.0 + uFlickerStrength * (sin(uTime * 42.0) + (rand(vec2(uTime * 10.0, 0.0)) - 0.5));
    col *= flicker;

    // Viñeta en las esquinas/bordes
    float dist = length(fragTexCoord - 0.5) * 1.41421356;
    float vignette = smoothstep(0.35, 1.05, dist);
    col *= 1.0 - vignette * clamp(uVignetteStrength, 0.0, 1.0);

    vec4 tint = fragColor * colDiffuse;
    finalColor = vec4(clamp(col, 0.0, 1.0) * tint.rgb, tint.a);
}