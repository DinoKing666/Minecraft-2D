// probe.cpp - 临时工具：用自研 PNG 解码器检查素材内容
// 用法：probe.exe <列表文件>（UTF-8，每行一个 PNG 路径）
#include "../src/png.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>

static bool utf8ToWide(const std::string& s, std::wstring& out) {
    if (s.empty()) return false;
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
    if (n <= 0) return false;
    out.resize(n);
    return MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], n) == n;
}

int main(int argc, char** argv) {
    if (argc < 2) { printf("usage: probe <listfile-utf8>\n"); return 1; }
    std::ifstream lf(argv[1]);
    if (!lf.good()) { printf("cannot open list file\n"); return 1; }
    std::vector<std::wstring> paths;
    std::string line;
    while (std::getline(lf, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::wstring w;
        if (utf8ToWide(line, w)) paths.push_back(w);
    }
    for (size_t i = 0; i < paths.size(); i++) {
        std::vector<uint32_t> px;
        int w = 0, h = 0;
        if (!png_load_file(paths[i], px, w, h)) {
            printf("[%d/%d] DECODE FAIL\n", (int)i + 1, (int)paths.size());
            continue;
        }
        int minX = w, minY = h, maxX = -1, maxY = -1;
        long long sr = 0, sg = 0, sb = 0, sa = 0; long long cnt = 0, opaque = 0;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                uint32_t v = px[(size_t)y * w + x];
                int a = (v >> 24) & 255;
                if (a > 8) {
                    if (x < minX) minX = x; if (x > maxX) maxX = x;
                    if (y < minY) minY = y; if (y > maxY) maxY = y;
                    sr += (v >> 16) & 255; sg += (v >> 8) & 255; sb += v & 255; sa += a; cnt++;
                    if (a == 255) opaque++;
                }
            }
        // 取宽字符文件名的基名（ASCII 文件名可安全打印）
        std::wstring base = paths[i];
        size_t sl = base.find_last_of(L"\\/");
        if (sl != std::wstring::npos) base = base.substr(sl + 1);
        if (cnt == 0) { printf("[%d/%d] %ls : %dx%d EMPTY\n", (int)i + 1, (int)paths.size(), base.c_str(), w, h); continue; }
        printf("[%d/%d] %ls : %dx%d bbox=(%d,%d)-(%d,%d) avg=(%lld,%lld,%lld) a=%lld opaque%%=%lld%%\n",
               (int)i + 1, (int)paths.size(), base.c_str(), w, h, minX, minY, maxX, maxY,
               sr / cnt, sg / cnt, sb / cnt, sa / cnt, opaque * 100 / cnt);
    }
    return 0;
}