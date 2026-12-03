#ifndef NOISE_H
#define NOISE_H

#include <cstdint>
#include <vector>

struct lua_State;

namespace Noise {
    void SetSeed(uint32_t seed);
    uint32_t GetSeed();

    // Ruido Perlin continuo en [-1.0, 1.0]
    float Perlin2D(float x, float y);
    float Perlin3D(float x, float y, float z);

    // Fractal Brownian Motion en [-1.0, 1.0]
    float FBM2D(float x, float y, int octaves = 4, float lacunarity = 2.0f, float gain = 0.5f);
    float FBM3D(float x, float y, float z, int octaves = 4, float lacunarity = 2.0f, float gain = 0.5f);

    // Variantes útiles para terreno/vetas [0.0, 1.0]
    float Ridged3D(float x, float y, float z, int octaves = 4, float lacunarity = 2.0f, float gain = 0.5f);
    float Voronoi3D(float x, float y, float z);

    // Rejilla 2D en lote para mapas de altura o densidad
    std::vector<float> Map2D(int width, int height, float scale, int octaves = 4);

    // Expone la tabla global `noise` a Lua
    void RegisterLua(lua_State* L);
}

#endif
