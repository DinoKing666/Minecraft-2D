// common.h - 公共工具：数学、字符串转换、通用小结构
#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <windows.h>

// ---------- 数学工具 ----------
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float smoothstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
static inline float distf(float x0, float y0, float x1, float y1) {
    float dx = x1 - x0, dy = y1 - y0;
    return std::sqrt(dx * dx + dy * dy);
}

// ---------- UTF-8 -> UTF-16 转换（带缓存，供 GDI 文本使用） ----------
// 源文件为 UTF-8 编码，字符串字面量即 UTF-8；GDI 需要宽字符。
inline const std::wstring& wide(const std::string& s) {
    static std::unordered_map<std::string, std::wstring> cache;
    auto it = cache.find(s);
    if (it != cache.end()) return it->second;
    if (s.empty()) return cache[s];
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    auto res = cache.emplace(s, std::move(w));
    return res.first->second;
}

// 格式化数字到字符串（避免 <sstream> 开销的小工具）
inline std::string fmt(int v) { return std::to_string(v); }
inline std::string fmtf(float v, int decimals = 1) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%.*f", decimals, (double)v);
    return std::string(buf);
}

// ---------- 通用结构 ----------
struct Slot {
    int itemId = 0;   // 0 = 空
    int count = 0;
    int dur = -1;      // 工具耐久（-1 = 无耐久概念）
    bool empty() const { return itemId == 0 || count <= 0; }
    void clear() { itemId = 0; count = 0; dur = -1; }
};

// 简单的矩形
struct Rect {
    int x, y, w, h;
    bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// 颜色
struct Color { uint8_t r, g, b, a; };
static inline Color rgb(int r, int g, int b) { return Color{(uint8_t)r, (uint8_t)g, (uint8_t)b, 255}; }
static inline Color rgba(int r, int g, int b, int a) { return Color{(uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a}; }
static inline Color mixColor(Color a, Color b, float t) {
    t = clampf(t, 0, 1);
    return Color{
        (uint8_t)(a.r + (int)((b.r - a.r) * t)),
        (uint8_t)(a.g + (int)((b.g - a.g) * t)),
        (uint8_t)(a.b + (int)((b.b - a.b) * t)),
        (uint8_t)(a.a + (int)((b.a - a.a) * t))};
}
static inline Color scaleColor(Color c, float k) {
    return Color{
        (uint8_t)clampi((int)(c.r * k), 0, 255),
        (uint8_t)clampi((int)(c.g * k), 0, 255),
        (uint8_t)clampi((int)(c.b * k), 0, 255),
        c.a};
}

// 随机数（游戏内统一使用）
inline int randInt(int lo, int hi) { // [lo, hi]
    if (hi <= lo) return lo;
    return lo + (int)(rand() % (hi - lo + 1));
}
inline float randf() { return rand() / (float)RAND_MAX; }
inline float randf(float lo, float hi) { return lo + (hi - lo) * randf(); }
inline bool chance(float p) { return randf() < p; }