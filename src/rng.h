#pragma once
#include <cstdint>
#include <cmath>

namespace bc {

using u32 = uint32_t;

inline u32 imul32(u32 a, u32 b) { return (u32)((uint64_t)a * b); }

struct RNG {
    u32 s;
    explicit RNG(u32 seed) : s(seed) {}
    float next() {
        s += 0x6D2B79F5u;
        u32 t = s;
        t = imul32(t ^ (t >> 15), t | 1u);
        t ^= t + imul32(t ^ (t >> 7), t | 61u);
        return (float)(t ^ (t >> 14)) / 4294967296.0f;
    }
    // (rand() * n) | 0
    int floorMul(int n) { return (int)(next() * (float)n); }
    int range(int lo, int hi) { return lo + floorMul(hi - lo + 1); }
};

inline float hash2(int x, int z, int s) {
    u32 h = imul32((u32)x, 374761393u) ^ imul32((u32)z, 668265263u) ^ imul32((u32)(s + 1), 1442695041u);
    h = imul32(h ^ (h >> 13), 1274126177u);
    h ^= h >> 16;
    return (float)h / 4294967296.0f;
}

inline float valueNoise(float x, float z, int s) {
    int xi = (int)std::floor(x), zi = (int)std::floor(z);
    float fx = x - (float)xi, fz = z - (float)zi;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fz = fz * fz * (3.0f - 2.0f * fz);
    float a = hash2(xi, zi, s), b = hash2(xi + 1, zi, s);
    float c = hash2(xi, zi + 1, s), d = hash2(xi + 1, zi + 1, s);
    return (a + (b - a) * fx) * (1.0f - fz) + (c + (d - c) * fx) * fz;
}

} // namespace bc
