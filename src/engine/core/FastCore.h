#pragma once
// Optimizations
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cmath>
#include <cassert>

// ============================================================================
// 1. HARDWARE DETECTION AND COMPILER MACROS
// ============================================================================
#if defined(__SSE4_2__) || (defined(_MSC_VER) && (defined(_M_X64) || _M_IX86_FP >= 2))
    #define FC_HAS_SSE 1
    #include <nmmintrin.h> // Includes SSE, SSE2, SSE3, SSSE3, and SSE4.2
#else
    #define FC_HAS_SSE 0
#endif

#if defined(_MSC_VER)
    #define FC_RESTRICT __restrict
    #define FC_FORCEINLINE __forceinline
#else
    #define FC_RESTRICT __restrict__
    #define FC_FORCEINLINE inline __attribute__((always_inline))
#endif

#if __cplusplus >= 202002L
    #define FC_LIKELY   [[likely]]
    #define FC_UNLIKELY [[unlikely]]
#else
    #define FC_LIKELY
    #define FC_UNLIKELY
#endif

// Strict 64-byte cache-line alignment (Celeron N4000 / x86 / ARM)
#define FC_CACHE_LINE 64
#define FC_ALIGNED alignas(FC_CACHE_LINE)

namespace fc {

// ============================================================================
// 2. STATIC MEMORY ARENA (ZERO-MALLOC AT RUNTIME)
// ============================================================================
// Requests memory once on startup and hands out cache-aligned blocks.
// Reset() clears the scratch arena in O(1) (single instruction) every frame.
struct MemoryArena {
    uint8_t* buffer   = nullptr;
    size_t   capacity = 0;
    size_t   offset   = 0;

    void Init(void* backingBuffer, size_t sizeBytes) {
        buffer   = static_cast<uint8_t*>(backingBuffer);
        capacity = sizeBytes;
        offset   = 0;
    }

    template <typename T>
    T* PushArray(size_t count, size_t alignment = FC_CACHE_LINE) {
        assert(buffer != nullptr && "MemoryArena is not initialized");
        uintptr_t currentAddr = reinterpret_cast<uintptr_t>(buffer + offset);
        uintptr_t alignedAddr = (currentAddr + (alignment - 1)) & ~(alignment - 1);
        size_t    padding     = alignedAddr - currentAddr;
        size_t    totalBytes  = padding + sizeof(T) * count;

        assert(offset + totalBytes <= capacity && "MemoryArena is out of space");
        offset += totalBytes;

        T* ptr = reinterpret_cast<T*>(alignedAddr);
        std::memset(ptr, 0, sizeof(T) * count);
        return ptr;
    }

    FC_FORCEINLINE void Reset() { offset = 0; }
    FC_FORCEINLINE size_t BytesUsed() const { return offset; }
};

// ============================================================================
// 3. 16-BIT ANGLES (uint16_t) AND L1-CACHED LUT TABLES (2 KB TOTAL)
// ============================================================================
// 0 = 0 deg, 16384 = 90 deg, 32768 = 180 deg, 49152 = 270 deg, 65536 -> wraps cleanly to 0.
using Angle16 = uint16_t;

constexpr float PI_F       = 3.14159265358979323846f;
constexpr float TWO_PI_F   = 6.28318530717958647692f;
constexpr float RAD_TO_A16 = 65536.0f / TWO_PI_F;
constexpr float A16_TO_RAD = TWO_PI_F / 65536.0f;

FC_FORCEINLINE Angle16 RadToAngle16(float rad) {
    return static_cast<Angle16>(static_cast<int32_t>(rad * RAD_TO_A16));
}

FC_FORCEINLINE float Angle16ToRad(Angle16 a) {
    return static_cast<float>(a) * A16_TO_RAD;
}

// 256-entry table = 1 KB exact (fits in L1 alongside cosine)
struct FC_ALIGNED TrigLUT {
    float sinTable[256];

    constexpr TrigLUT() : sinTable{} {
        // Compile-time initialization (zero startup cost)
        for (int i = 0; i < 256; ++i) {
            // Polynomial approximation in constexpr
            float x = (static_cast<float>(i) / 256.0f) * TWO_PI_F;
            // Wrap to [-PI, PI]
            if (x > PI_F) x -= TWO_PI_F;
            float x2 = x * x;
            sinTable[i] = x * (1.0f - x2 * (0.16666667f - x2 * (0.00833333f - x2 * 0.00019841f)));
        }
    }

    // 1 bit shift + 1 L1 cache read (~1 clock cycle)
    FC_FORCEINLINE float Sin(Angle16 a) const {
        return sinTable[a >> 8];
    }

    // Adding 16384 (90 degrees) wraps naturally in uint16_t without branches or fmod
    FC_FORCEINLINE float Cos(Angle16 a) const {
        return sinTable[static_cast<Angle16>(a + 16384u) >> 8];
    }
};

inline constexpr TrigLUT LUT{};

// ============================================================================
// 4. BRANCHLESS PRIMITIVES AND Q8.8 FIXED POINT
// ============================================================================
FC_FORCEINLINE float Clamp(float v, float lo, float hi) {
    v = v < lo ? lo : v;
    return v > hi ? hi : v;
}

FC_FORCEINLINE float Select(bool cond, float ifTrue, float ifFalse) {
    // Compiles to CMOV / vector select instructions without branching
    return cond ? ifTrue : ifFalse;
}

// Fast circular wrap for power-of-two sizes (e.g., 1024 -> mask = 1023)
FC_FORCEINLINE uint32_t WrapPow2(uint32_t index, uint32_t mask) {
    return (index + 1u) & mask;
}

// Q8.8 fixed point (int16_t) to pack relative positions/particles into compact values
using Fixed8 = int16_t;
FC_FORCEINLINE Fixed8 FloatToFixed8(float v) { return static_cast<Fixed8>(v * 256.0f); }
FC_FORCEINLINE float  Fixed8ToFloat(Fixed8 f) { return static_cast<float>(f) * (1.0f / 256.0f); }

// ============================================================================
// 5. SSE4.2 MATH WITH PORTABLE FALLBACK
// ============================================================================

// Fast inverse square root with one Newton-Raphson refinement step
FC_FORCEINLINE float FastInvSqrt(float x) {
#if FC_HAS_SSE
    __m128 vx   = _mm_set_ss(x);
    __m128 half = _mm_mul_ss(_mm_set_ss(0.5f), vx);
    __m128 est  = _mm_rsqrt_ss(vx);
    // One Newton-Raphson iteration to improve precision from ~12 bits to ~23 bits
    __m128 nr   = _mm_mul_ss(est, _mm_sub_ss(_mm_set_ss(1.5f), _mm_mul_ss(half, _mm_mul_ss(est, est))));
    return _mm_cvtss_f32(nr);
#else
    return 1.0f / std::sqrt(x);
#endif
}

// Normalizes a 3D vector without heavy divisions
FC_FORCEINLINE void FastNormalize3(float& x, float& y, float& z) {
    float lenSq = x * x + y * y + z * z;
    if (lenSq > 1e-8f) FC_LIKELY {
        float invLen = FastInvSqrt(lenSq);
        x *= invLen;
        y *= invLen;
        z *= invLen;
    }
}

// SoA Euler integration for 4 entities at a time: pos[i..i+3] += vel[i..i+3] * dt
// NOTE: 'count' must be a multiple of 4 (pad arrays to a multiple of 4)
inline void IntegratePositionsSoA(
    float* FC_RESTRICT posX, float* FC_RESTRICT posY, float* FC_RESTRICT posZ,
    const float* FC_RESTRICT velX, const float* FC_RESTRICT velY, const float* FC_RESTRICT velZ,
    size_t count, float dt)
{
#if FC_HAS_SSE
    __m128 vDt = _mm_set1_ps(dt);
    for (size_t i = 0; i < count; i += 4) {
        __m128 px = _mm_load_ps(posX + i);
        __m128 py = _mm_load_ps(posY + i);
        __m128 pz = _mm_load_ps(posZ + i);

        __m128 vx = _mm_load_ps(velX + i);
        __m128 vy = _mm_load_ps(velY + i);
        __m128 vz = _mm_load_ps(velZ + i);

        _mm_store_ps(posX + i, _mm_add_ps(px, _mm_mul_ps(vx, vDt)));
        _mm_store_ps(posY + i, _mm_add_ps(py, _mm_mul_ps(vy, vDt)));
        _mm_store_ps(posZ + i, _mm_add_ps(pz, _mm_mul_ps(vz, vDt)));
    }
#else
    for (size_t i = 0; i < count; ++i) {
        posX[i] += velX[i] * dt;
        posY[i] += velY[i] * dt;
        posZ[i] += velZ[i] * dt;
    }
#endif
}

// ============================================================================
// 6. FAST FRUSTUM / CONE CULLING (SKIPS OBJECTS BEHIND OR FAR FROM CAMERA)
// ============================================================================
// Avoids transform/draw work for debris or particles outside the view cone.
FC_FORCEINLINE bool IsSphereInCone(
    float objX, float objY, float objZ, float radius,
    float camX, float camY, float camZ,
    float fwdX, float fwdY, float fwdZ,
    float maxDistSq, float cosHalfFov)
{
    float dx = objX - camX;
    float dy = objY - camY;
    float dz = objZ - camZ;

    float distSq = dx * dx + dy * dy + dz * dz;
    if (distSq > maxDistSq) return false;

    // Project onto the camera forward axis
    float forwardProj = dx * fwdX + dy * fwdY + dz * fwdZ;
    if (forwardProj < -radius) return false;

    // Quick cone check without trigonometry
    float rhs = forwardProj + radius;
    return (rhs * rhs) >= (distSq * cosHalfFov * cosHalfFov);
}

} // namespace fc
