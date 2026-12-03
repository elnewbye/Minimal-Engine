#include "Noise.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>

extern "C" {
#include <lua.h>
#include <lauxlib.h>
}

namespace {
    uint32_t g_seed = 1337;
    int g_perm[512];
    bool g_ready = false;

    inline float Fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
    inline float Lerp(float t, float a, float b) { return a + t * (b - a); }

    inline float Grad(int hash, float x, float y, float z) {
        int h = hash & 15;
        float u = h < 8 ? x : y;
        float v = h < 4 ? y : ((h == 12 || h == 14) ? x : z);
        return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
    }

    inline float Hash3D(int x, int y, int z, int ch) {
        uint32_t n = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u
                   + (uint32_t)z * 2147483647u + (uint32_t)ch * 1274126177u + g_seed;
        n = (n ^ (n >> 13)) * 1274126177u;
        return (float)((n ^ (n >> 16)) & 0xFFFF) / 65535.0f;
    }

    void EnsureSeeded() {
        if (!g_ready) Noise::SetSeed(g_seed);
    }
}

namespace Noise {

void SetSeed(uint32_t seed) {
    g_seed = seed;
    std::vector<int> v(256);
    std::iota(v.begin(), v.end(), 0);
    std::mt19937 rng(seed);
    std::shuffle(v.begin(), v.end(), rng);
    for (int i = 0; i < 512; i++) g_perm[i] = v[i & 255];
    g_ready = true;
}

uint32_t GetSeed() { return g_seed; }

float Perlin3D(float x, float y, float z) {
    EnsureSeeded();
    int X = (int)std::floor(x) & 255;
    int Y = (int)std::floor(y) & 255;
    int Z = (int)std::floor(z) & 255;
    x -= std::floor(x);
    y -= std::floor(y);
    z -= std::floor(z);

    float u = Fade(x), v = Fade(y), w = Fade(z);
    int A  = g_perm[X] + Y,     AA = g_perm[A] + Z,     AB = g_perm[A + 1] + Z;
    int B  = g_perm[X + 1] + Y, BA = g_perm[B] + Z,     BB = g_perm[B + 1] + Z;

    return Lerp(w,
        Lerp(v, Lerp(u, Grad(g_perm[AA],     x,     y,     z    ), Grad(g_perm[BA],     x - 1, y,     z    )),
                Lerp(u, Grad(g_perm[AB],     x,     y - 1, z    ), Grad(g_perm[BB],     x - 1, y - 1, z    ))),
        Lerp(v, Lerp(u, Grad(g_perm[AA + 1], x,     y,     z - 1), Grad(g_perm[BA + 1], x - 1, y,     z - 1)),
                Lerp(u, Grad(g_perm[AB + 1], x,     y - 1, z - 1), Grad(g_perm[BB + 1], x - 1, y - 1, z - 1))));
}

float Perlin2D(float x, float y) {
    return Perlin3D(x, y, 0.0f);
}

float FBM3D(float x, float y, float z, int octaves, float lacunarity, float gain) {
    float sum = 0.0f, amp = 1.0f, norm = 0.0f, freq = 1.0f;
    for (int i = 0; i < octaves; i++) {
        sum  += Perlin3D(x * freq, y * freq, z * freq) * amp;
        norm += amp;
        amp  *= gain;
        freq *= lacunarity;
    }
    return (norm > 0.0f) ? (sum / norm) : 0.0f;
}

float FBM2D(float x, float y, int octaves, float lacunarity, float gain) {
    return FBM3D(x, y, 0.0f, octaves, lacunarity, gain);
}

float Ridged3D(float x, float y, float z, int octaves, float lacunarity, float gain) {
    float v = FBM3D(x, y, z, octaves, lacunarity, gain);
    return 1.0f - std::fabs(v);
}

float Voronoi3D(float x, float y, float z) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y), zi = (int)std::floor(z);
    float minD2 = 999.0f;
    for (int dz = -1; dz <= 1; ++dz)
    for (int dy = -1; dy <= 1; ++dy)
    for (int dx = -1; dx <= 1; ++dx) {
        int cx = xi + dx, cy = yi + dy, cz = zi + dz;
        float px = cx + Hash3D(cx, cy, cz, 0);
        float py = cy + Hash3D(cx, cy, cz, 1);
        float pz = cz + Hash3D(cx, cy, cz, 2);
        float d2 = (px - x)*(px - x) + (py - y)*(py - y) + (pz - z)*(pz - z);
        if (d2 < minD2) minD2 = d2;
    }
    return std::min(std::sqrt(minD2), 1.0f);
}

std::vector<float> Map2D(int width, int height, float scale, int octaves) {
    std::vector<float> out((size_t)width * height);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            out[y * width + x] = FBM2D(x * scale, y * scale, octaves);
    return out;
}

// --- Lua API (`noise.*`) ---
static int l_seed(lua_State* L) { SetSeed((uint32_t)luaL_checkinteger(L, 1)); return 0; }
static int l_perlin2d(lua_State* L) { lua_pushnumber(L, Perlin2D((float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2))); return 1; }
static int l_perlin3d(lua_State* L) { lua_pushnumber(L, Perlin3D((float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3))); return 1; }
static int l_fbm2d(lua_State* L) {
    lua_pushnumber(L, FBM2D((float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2),
        (int)luaL_optinteger(L, 3, 4), (float)luaL_optnumber(L, 4, 2.0), (float)luaL_optnumber(L, 5, 0.5)));
    return 1;
}
static int l_fbm3d(lua_State* L) {
    lua_pushnumber(L, FBM3D((float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3),
        (int)luaL_optinteger(L, 4, 4), (float)luaL_optnumber(L, 5, 2.0), (float)luaL_optnumber(L, 6, 0.5)));
    return 1;
}
static int l_ridged3d(lua_State* L) {
    lua_pushnumber(L, Ridged3D((float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3),
        (int)luaL_optinteger(L, 4, 4), (float)luaL_optnumber(L, 5, 2.0), (float)luaL_optnumber(L, 6, 0.5)));
    return 1;
}
static int l_voronoi3d(lua_State* L) {
    lua_pushnumber(L, Voronoi3D((float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3)));
    return 1;
}

void RegisterLua(lua_State* L) {
    static const luaL_Reg funcs[] = {
        {"seed",      l_seed},
        {"perlin2d",  l_perlin2d},
        {"perlin3d",  l_perlin3d},
        {"fbm2d",     l_fbm2d},
        {"fbm3d",     l_fbm3d},
        {"ridged3d",  l_ridged3d},
        {"voronoi3d", l_voronoi3d},
        {nullptr,     nullptr}
    };
    luaL_newlib(L, funcs);
    lua_setglobal(L, "noise");
}

} // namespace Noise
