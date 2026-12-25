#version 330

in vec3 fragPosition;
in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragNormal;

uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec4 ambient;
uniform vec3 viewPos;

#define MAX_LIGHTS        20
#define MAX_SHADOW_TILES  16   // = kMaxShadowTiles en Display.cpp

struct Light {
    int type;        // 0 = direccional, 1 = puntual, 2 = foco (spot)
    int enabled;
    vec3 position;
    vec3 target;
    vec4 color;
};
uniform Light lights[MAX_LIGHTS];

// ---- Atlas de sombras (una sola textura de profundidad dividida en tiles) ----
//  Direccional / spot: 1 tile.  Puntual: 6 tiles (caras +X -X +Y -Y +Z -Z).
uniform sampler2D shadowMap;
uniform int  lightShadowBase[MAX_LIGHTS];     // primer tile de cada luz (-1 = sin sombra)
uniform mat4 shadowVP[MAX_SHADOW_TILES];      // vista*proyección de cada tile
uniform vec4 shadowRect[MAX_SHADOW_TILES];    // (u0, v0, tamaño u, tamaño v) del tile en el atlas
uniform vec4 shadowParams[MAX_SHADOW_TILES];  // (near, far, esOrtográfica, texelWorld)

out vec4 finalColor;

// Cara del cubemap (mismo orden con el que Display.cpp renderiza los 6 tiles).
int pointFace(vec3 d) {
    vec3 a = abs(d);
    if (a.x >= a.y && a.x >= a.z) return (d.x > 0.0) ? 0 : 1;
    if (a.y >= a.z)               return (d.y > 0.0) ? 2 : 3;
    return (d.z > 0.0) ? 4 : 5;
}

// Profundidad lineal (en unidades de mundo) a partir de la profundidad guardada [0,1].
float linearDepth(float z, float nearP, float farP, bool ortho) {
    if (ortho) return nearP + z * (farP - nearP);
    return (2.0 * nearP * farP) / (farP + nearP - (2.0 * z - 1.0) * (farP - nearP));
}

// 1.0 = iluminado, 0.0 = en sombra (PCF 3x3 dentro del tile).
float shadowFromTile(int tile, vec3 worldPos, float ndotl) {
    vec4 clip = shadowVP[tile] * vec4(worldPos, 1.0);
    if (clip.w <= 1e-4) return 1.0;

    vec3 uvz = (clip.xyz / clip.w) * 0.5 + 0.5;
    if (uvz.x < 0.0 || uvz.x > 1.0 || uvz.y < 0.0 || uvz.y > 1.0 || uvz.z > 1.0) return 1.0;

    vec4 rect = shadowRect[tile];
    vec4 prm  = shadowParams[tile];
    bool  ortho = prm.z > 0.5;
    float curLin = ortho ? linearDepth(uvz.z, prm.x, prm.y, true) : clip.w;

    // Sesgo en unidades de mundo: proporcional al tamaño de un texel a esa distancia y a la pendiente.
    float texelWorld = ortho ? prm.w : prm.w * curLin;
    float bias = texelWorld * (1.0 + 3.0 * (1.0 - ndotl));

    vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
    vec2 uvMin = rect.xy + texel * 0.5;
    vec2 uvMax = rect.xy + rect.zw - texel * 0.5;
    vec2 uv    = rect.xy + uvz.xy * rect.zw;

    float lit = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            vec2 suv = clamp(uv + vec2(float(x), float(y)) * texel, uvMin, uvMax);
            float stored = linearDepth(texture(shadowMap, suv).r, prm.x, prm.y, ortho);
            lit += (curLin - bias > stored) ? 0.0 : 1.0;
        }
    }
    return lit / 9.0;
}

void main() {
    vec3 normal  = normalize(fragNormal);
    vec3 viewDir = normalize(viewPos - fragPosition);

    vec4 texelColor = texture(texture0, fragTexCoord);
    vec3 baseColor  = texelColor.rgb * colDiffuse.rgb * fragColor.rgb;
    vec3 totalDiffuse  = ambient.rgb;
    vec3 totalSpecular = vec3(0.0);

    for (int i = 0; i < MAX_LIGHTS; i++) {
        if (lights[i].enabled != 1) continue;

        vec3 lightDir = vec3(0.0);
        float attenuation = 1.0;
        float spotFactor  = 1.0;
        float intensity   = 1.0;

        if (lights[i].type == 0) {
            vec3 dirVec = lights[i].target - lights[i].position;
            lightDir = (length(dirVec) > 1e-5) ? normalize(-dirVec) : normalize(lights[i].position);
        } else if (lights[i].type == 2) {
            vec3 toFrag = lights[i].position - fragPosition;
            float dist = length(toFrag);
            lightDir = (dist > 1e-5) ? (toFrag / dist) : vec3(0.0, 1.0, 0.0);
            // Misma distancia/alcance
            attenuation = 1.0 / (1.0 + 0.025 * dist + 0.006 * dist * dist);
            // Un poco más intensa, sin quemar
            intensity   = 1.55;

            vec3 spotAxis = lights[i].target - lights[i].position;
            if (length(spotAxis) > 1e-5) {
                vec3 spotDir = normalize(spotAxis);
                float cosTheta = dot(normalize(-toFrag), spotDir);
                // Cono más cerrado y enfocado
                spotFactor = smoothstep(0.80, 0.93, cosTheta);
            }
        } else {
            vec3 toLight = lights[i].position - fragPosition;
            float dist = length(toLight);
            lightDir = (dist > 1e-5) ? (toLight / dist) : vec3(0.0, 1.0, 0.0);
            attenuation = 1.0 / (1.0 + 0.035 * dist + 0.008 * dist * dist);
        }

        float diff   = max(dot(normal, lightDir), 0.0);
        float factor = attenuation * spotFactor * intensity;
        if (diff <= 0.0 || factor < 0.002) continue;   // de espaldas o sin aporte: sin coste de sombra

        int base = lightShadowBase[i];
        if (base >= 0) {
            int tile = base;
            if (lights[i].type == 1) tile = base + pointFace(fragPosition - lights[i].position);
            factor *= shadowFromTile(tile, fragPosition, diff);
        }

        totalDiffuse += diff * lights[i].color.rgb * factor;

        vec3 halfDir = normalize(lightDir + viewDir);
        float spec = pow(max(dot(normal, halfDir), 0.0), 24.0);
        totalSpecular += spec * lights[i].color.rgb * (0.25 * factor);
    }

    vec3 lit = baseColor * totalDiffuse + totalSpecular;
    float alpha = texelColor.a * colDiffuse.a * fragColor.a;
    finalColor = vec4(pow(max(lit, vec3(0.0)), vec3(1.0 / 2.2)), alpha);
}