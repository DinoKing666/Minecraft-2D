// cross_check.cpp - 全分辨率解码并输出 FNV-1a 哈希，与 Python 参考实现比对
// 用法: cross_check.exe <列表文件UTF-8>（每行一个 PNG 路径）
#include "../src/png.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <fstream>

static bool utf8ToWide(const std::string& s, std::wstring& out) {
    if (s.empty()) return false;
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
    if (n <= 0) return false;
    out.resize(n);
    return MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], n) == n;
}

static uint64_t fnv(const std::vector<uint32_t>& px) {
    uint64_t h = 0xCBF29CE484222325ULL;
    for (uint32_t v : px) {
        uint8_t bytes[4] = { (uint8_t)(v & 255), (uint8_t)((v >> 8) & 255), (uint8_t)((v >> 16) & 255), (uint8_t)((v >> 24) & 255) }; // B,G,R,A
        for (uint8_t b : bytes) { h ^= b; h *= 0x100000001B3ULL; }
    }
    return h;
}

int main(int argc, char** argv) {
    if (argc < 2) { printf("usage: cross_check <listfile-utf8>\n"); return 1; }
    std::ifstream lf(argv[1]);
    if (!lf.good()) { printf("cannot open list\n"); return 1; }
    std::string line;
    while (std::getline(lf, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::wstring w;
        if (!utf8ToWide(line, w)) continue;
        std::vector<uint32_t> px;
        int W = 0, H = 0;
        if (!png_load_file(w, px, W, H)) { printf("FAIL %s\n", line.c_str()); continue; }
        long long sr = 0, sg = 0, sb = 0, sa = 0;
        for (uint32_t v : px) { sr += (v >> 16) & 255; sg += (v >> 8) & 255; sb += v & 255; sa += (v >> 24) & 255; }
        size_t n = px.size();
        printf("%s | %dx%d | fnv=%016llx | avg=(%lld,%lld,%lld) a=%lld\n",
               line.c_str(), W, H, (unsigned long long)fnv(px),
               n ? sr / (long long)n : 0, n ? sg / (long long)n : 0, n ? sb / (long long)n : 0,
               n ? sa / (long long)n : 0);
    }
    return 0;
}