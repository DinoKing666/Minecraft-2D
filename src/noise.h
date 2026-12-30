// noise.h - 噪声函数（值噪声 + fbm），用于地形生成
#pragma once
#include <cstdint>
#include <cmath>

namespace noise {

static inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

static inline uint32_t hash2(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)x * 0x9e3779b1u ^ (uint32_t)y * 0x85ebca6bu ^ (seed * 0xc2b2ae35u + 0x12345u);
    return hash32(h);
}

static inline double hash01(int x, int y, uint32_t seed) {
    return (double)(hash2(x, y, seed) & 0xffffff) / 16777215.0;
}

// 平滑值噪声
static inline double valueNoise(double x, double y, uint32_t seed) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    double fx = x - xi, fy = y - yi;
    double ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
    double a = hash01(xi, yi, seed);
    double b = hash01(xi + 1, yi, seed);
    double c = hash01(xi, yi + 1, seed);
    double d = hash01(xi + 1, yi + 1, seed);
    return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
}

// 分形布朗运动
static inline double fbm(double x, double y, uint32_t seed, int octaves,
                         double lacunarity = 2.0, double gain = 0.5) {
    double amp = 1, freq = 1, sum = 0, norm = 0;
    for (int i = 0; i < octaves; i++) {
        sum += amp * valueNoise(x * freq, y * freq, seed + (uint32_t)(i * 1013));
        norm += amp;
        amp *= gain;
        freq *= lacunarity;
    }
    return norm > 0 ? sum / norm : 0;
}

// 1D 噪声（用于高度图）
static inline double valueNoise1(double x, uint32_t seed) {
    int xi = (int)std::floor(x);
    double fx = x - xi;
    double ux = fx * fx * (3 - 2 * fx);
    double a = hash01(xi, 0, seed);
    double b = hash01(xi + 1, 0, seed);
    return a + (b - a) * ux;
}

static inline double fbm1(double x, uint32_t seed, int octaves) {
    double amp = 1, freq = 1, sum = 0, norm = 0;
    for (int i = 0; i < octaves; i++) {
        sum += amp * valueNoise1(x * freq, seed + (uint32_t)(i * 7919));
        norm += amp;
        amp *= 0.5;
        freq *= 2;
    }
    return norm > 0 ? sum / norm : 0;
}

} // namespace noise