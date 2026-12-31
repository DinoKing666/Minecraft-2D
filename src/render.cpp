// render.cpp - GDI 渲染实现：程序化纹理、精灵、世界、HUD、UI、菜单
#include "render.h"
#include "noise.h"
#include "png.h"
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
#include <cmath>

static void drawIconAt(HDC dc, int x, int y, int size, int itemId); // 前向声明

// ================= 全局资源 =================
static HWND g_hwnd = NULL;
static HDC g_memDC = NULL;
static HBITMAP g_memBmp = NULL;
static uint32_t* g_memBits = NULL;
static int g_bw = 0, g_bh = 0;

static HFONT g_fontTitle = NULL, g_fontBig = NULL, g_fontMed = NULL, g_fontSmall = NULL, g_fontTiny = NULL;

struct Tex {
    HBITMAP atlas = NULL;  // 16 个亮度等级横排：512x32
    HBITMAP atlas2 = NULL; // 第二动画帧 / 特殊状态（如熔炉点亮）
    HDC dc = NULL;
    HDC dc2 = NULL;
    bool hasAlpha = false; // 纹理含透明像素 -> 用 AlphaBlend 绘制
};
static Tex g_blockTex[B_COUNT];
static std::unordered_map<int, HBITMAP> g_itemIcon; // 物品图标 32x32
static std::unordered_map<int, HDC> g_itemIconDC;
// HUD 图标：0=心满 1=心半 2=食物满 3=食物半（NULL=回退程序化绘制）
static HBITMAP g_hudIcons[4] = { NULL, NULL, NULL, NULL };
static HDC g_hudIconDC[4] = { NULL, NULL, NULL, NULL };

static std::vector<UiButton> g_buttons;
struct SlotRect { Container c; int index; Rect r; };
static std::vector<SlotRect> g_slotRects;

static GameState* G = NULL; // 当前帧的游戏状态指针
static bool g_seedFocus = false;
static int g_lastSel = -1;
static float g_selNameT = 0;

static std::unordered_map<uint32_t, HBRUSH> g_brushes;

// ================= 小工具 =================
static inline uint32_t PK(int r, int g, int b) {
    return 0xFF000000u | ((uint32_t)(r & 255) << 16) | ((uint32_t)(g & 255) << 8) | (uint32_t)(b & 255);
}
static inline int PR(uint32_t v) { return (v >> 16) & 255; }
static inline int PG(uint32_t v) { return (v >> 8) & 255; }
static inline int PB(uint32_t v) { return v & 255; }

// ---------- 外部贴图加载（textures/ 相对 exe 目录；缺文件时调用方回退程序化纹理） ----------
static std::wstring g_texBase;
static std::wstring gameFile(const std::string& rel) {
    if (g_texBase.empty()) {
        wchar_t buf[MAX_PATH];
        GetModuleFileNameW(NULL, buf, MAX_PATH);
        std::wstring p(buf);
        size_t sl = p.find_last_of(L"\\/");
        if (sl != std::wstring::npos) p = p.substr(0, sl + 1);
        g_texBase = p + L"textures\\";
    }
    std::wstring w;
    for (char c : rel) w.push_back((wchar_t)(unsigned char)c);
    return g_texBase + w;
}

struct RawTex { std::vector<uint32_t> px; int w = 0, h = 0; }; // 0xAARRGGBB
// 纹理是否有可见内容（全透明 -> 回退程序化绘制，避免隐形方块/图标：
static bool texVisible(const RawTex& rt) {
    for (uint32_t v : rt.px)
        if (((v >> 24) & 255) > 8) return true;
    return false;
}
// 加载 PNG 并按需降采样到 dw x dh（dw=0 保持原尺寸）。失败返回 false。
static bool loadTex(const std::string& rel, int dw, int dh, RawTex& out) {
    std::wstring path = gameFile(rel);
    std::vector<uint32_t> src;
    int w = 0, h = 0;
    if (!png_load_file(path, src, w, h)) return false;
    if (w <= 0 || h <= 0) return false;
    if (dw > 0 && (w != dw || h != dh)) {
        png_downsample_box(src, w, h, dw, dh, out.px);
        out.w = dw; out.h = dh;
        return true;
    }
    out.px.swap(src); out.w = w; out.h = h;
    return true;
}

// AlphaBlend 拉伸混合（源必须带 alpha 的 32bpp DIB）
static void blendRect(HDC dc, int x, int y, int w, int h, HDC src, int sx, int sy, int sw, int sh) {
    BLENDFUNCTION bf = {};
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    AlphaBlend(dc, x, y, w, h, src, sx, sy, sw, sh, bf);
}

// 贴图加载诊断：设环境变量 MINIWORLD_TEXLOG=1 时，把每张贴图的加载结果写入 exe 目录 texlog.txt
static FILE* g_texLog = NULL;
static void texLogInit() {
    if (g_texLog || !getenv("MINIWORLD_TEXLOG")) return;
    char exe[MAX_PATH];
    GetModuleFileNameA(NULL, exe, MAX_PATH);
    std::string p(exe);
    size_t sl = p.find_last_of("\\/");
    if (sl != std::string::npos) p = p.substr(0, sl + 1);
    g_texLog = fopen((p + "texlog.txt").c_str(), "w");
}
static void texLog(const char* line) {
    if (g_texLog) { fputs(line, g_texLog); fputc('\n', g_texLog); fflush(g_texLog); }
}

static HBRUSH brush(Color c) {
    uint32_t key = (uint32_t)c.r | ((uint32_t)c.g << 8) | ((uint32_t)c.b << 16) | ((uint32_t)c.a << 24);
    auto it = g_brushes.find(key);
    if (it != g_brushes.end()) return it->second;
    HBRUSH b = CreateSolidBrush(RGB(c.r, c.g, c.b));
    g_brushes[key] = b;
    return b;
}

static inline RECT R(int x, int y, int w, int h) { return RECT{x, y, x + w, y + h}; }

static void fillR(HDC dc, int x, int y, int w, int h, Color c) {
    RECT r{x, y, x + w, y + h};
    FillRect(dc, &r, brush(c));
}

static void strokeR(HDC dc, int x, int y, int w, int h, Color c, int t = 1) {
    fillR(dc, x, y, w, t, c);
    fillR(dc, x, y + h - t, w, t, c);
    fillR(dc, x, y, t, h, c);
    fillR(dc, x + w - t, y, t, h, c);
}

// 实心椭圆：注意本工具链的 wingdi.h 把 Ellipse 改成了非标准 5 参数版本；
// 因此这里用 Polygon 多边形逼近，避免依赖该 API。
static void fillEllipse(HDC dc, int x1, int y1, int x2, int y2, Color c) {
    int cx = (x1 + x2) / 2, cy = (y1 + y2) / 2;
    int rx = (x2 - x1) / 2, ry = (y2 - y1) / 2;
    if (rx <= 0 || ry <= 0) return;
    const int N = 28;
    POINT pts[N];
    for (int i = 0; i < N; i++) {
        double a = 2.0 * 3.14159265358979 * i / N;
        pts[i].x = cx + (int)(std::cos(a) * rx);
        pts[i].y = cy + (int)(std::sin(a) * ry);
    }
    HBRUSH b = brush(c);
    HGDIOBJ op = SelectObject(dc, b);
    HGDIOBJ oPen = SelectObject(dc, (HPEN)GetStockObject(NULL_PEN));
    Polygon(dc, pts, N);
    SelectObject(dc, oPen);
    SelectObject(dc, op);
}

static void text(HDC dc, int x, int y, int w, const std::string& s, Color c, HFONT f,
                 UINT fmt = DT_CENTER) {
    const std::wstring& ws = wide(s);
    SetBkMode(dc, TRANSPARENT);
    HFONT of = (HFONT)SelectObject(dc, f);
    SetTextColor(dc, RGB(c.r, c.g, c.b));
    RECT r{x, y, x + w, y + 80};
    DrawTextW(dc, ws.c_str(), -1, &r, fmt | DT_NOPREFIX | DT_SINGLELINE);
    SelectObject(dc, of);
}

static void textShadow(HDC dc, int x, int y, int w, const std::string& s, Color c, HFONT f,
                       UINT fmt = DT_CENTER) {
    text(dc, x + 2, y + 2, w, s, rgb(0, 0, 0), f, fmt);
    text(dc, x, y, w, s, c, f, fmt);
}

static void textLeftShadow(HDC dc, int x, int y, const std::string& s, Color c, HFONT f) {
    textShadow(dc, x, y, 900, s, c, f, DT_LEFT);
}

// 亮度变换（含夜间偏蓝）
static Color applyLight(Color c, int lvl) {
    float t = clampf(lvl / 15.0f, 0, 1);
    float bright = 0.16f + 0.84f * t;
    float nt = clampf(1.0f - t * 2.5f, 0, 1);
    int r = (int)clampf(c.r * bright * (1.0f - 0.35f * nt), 0, 255);
    int g2 = (int)clampf(c.g * bright * (1.0f - 0.25f * nt), 0, 255);
    int b2 = (int)clampf(c.b * bright * (1.0f + 0.18f * nt), 0, 255);
    return rgb(r, g2, b2);
}

// ================= 纹理生成 =================
static HBITMAP makeDIB(int w, int h, const uint32_t* bits) {
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* pixels = NULL;
    HBITMAP bmp = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &pixels, NULL, 0);
    if (bmp && bits && pixels) memcpy(pixels, bits, (size_t)w * h * 4);
    return bmp;
}

static inline uint32_t H32(int x, int y, int s) {
    return noise::hash2(x, y, (uint32_t)s * 2654435761u + 12345u);
}

// 生成方块的 16x16 逻辑纹理；pix2 可选（动画/特殊状态）
static void genBlockTex(int b, uint32_t pix[16][16], bool& has2, uint32_t pix2[16][16]) {
    has2 = false;
    auto speck = [&](uint32_t base, int amount, int seed) {
        int r0 = PR(base), g0 = PG(base), b0 = PB(base);
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++) {
                int n = (int)(H32(x, y, seed) % (amount * 2 + 1)) - amount;
                pix[y][x] = PK(clampi(r0 + n, 0, 255), clampi(g0 + n, 0, 255), clampi(b0 + n, 0, 255));
            }
    };

    switch (b) {
        case B_DIRT: speck(PK(134, 96, 67), 14, 1); break;
        case B_GRASS: {
            speck(PK(134, 96, 67), 12, 1);
            for (int x = 0; x < 16; x++) {
                int top = 3 + (int)(H32(x, 99, 5) % 2);
                for (int y = 0; y < top; y++) {
                    int n = (int)(H32(x, y, 6) % 21) - 10;
                    pix[y][x] = PK(clampi(96 + n, 0, 255), clampi(164 + n, 0, 255), clampi(60 + n, 0, 255));
                }
            }
            break;
        }
        case B_STONE: speck(PK(127, 127, 127), 10, 2); break;
        case B_COBBLE: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    int cell = (int)(H32(x / 5, y / 4, 3) % 40);
                    int base = 105 + cell;
                    bool mortar = (x % 5 == 0) || (y % 4 == 0);
                    if (mortar) base = 78;
                    int n = (int)(H32(x, y, 4) % 13) - 6;
                    pix[y][x] = PK(base + n, base + n, base + n + 2);
                }
            break;
        }
        case B_SAND: speck(PK(222, 213, 163), 8, 5); break;
        case B_SANDSTONE: {
            speck(PK(216, 208, 156), 6, 6);
            for (int x = 0; x < 16; x++)
                for (int y : {1, 6, 11}) pix[y][x] = PK(196, 188, 138);
            break;
        }
        case B_LOG: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    bool stripe = (H32(x / 2, 0, 7) % 5) == 0;
                    int base = stripe ? 84 : 108;
                    int n = (int)(H32(x, y, 8) % 11) - 5;
                    pix[y][x] = PK(base + n, base - 14 + n, base - 30 + n);
                }
            break;
        }
        case B_LEAVES: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    uint32_t h = H32(x, y, 9);
                    if (h % 9 == 0) pix[y][x] = PK(28, 58, 24);       // 深色
                    else {
                        int n = (int)(h % 31) - 15;
                        pix[y][x] = PK(76 + n, 142 + n, 52 + n);
                    }
                }
            break;
        }
        case B_PLANKS: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    bool seam = (y % 4 == 3);
                    int shade = (int)(H32(0, y / 4, 10) % 15) - 7;
                    int base = seam ? 118 : 168 + shade;
                    int n = (int)(H32(x, y, 11) % 9) - 4;
                    pix[y][x] = PK(base + n, base - 26 + n, base - 52 + n);
                }
            break;
        }
        case B_WATER: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    uint32_t h = H32(x, y, 12);
                    if ((h + x * 3 + y * 5) % 11 < 2) pix[y][x] = PK(96, 156, 240);
                    else pix[y][x] = PK(52, 110, 214);
                }
            // 第二帧
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    uint32_t h = H32(x, y, 12);
                    if ((h + x * 5 + y * 2) % 11 < 2) pix2[y][x] = PK(96, 156, 240);
                    else pix2[y][x] = PK(52, 110, 214);
                }
            has2 = true;
            break;
        }
        case B_LAVA: {
            auto lavaFrame = [&](uint32_t dst[16][16], int ph) {
                for (int y = 0; y < 16; y++)
                    for (int x = 0; x < 16; x++) {
                        uint32_t h = H32(x, y, 13);
                        uint32_t v = (h + ph * 37) % 17;
                        if (v < 4) dst[y][x] = PK(255, 190, 70);
                        else if (v > 14) dst[y][x] = PK(178, 62, 12);
                        else dst[y][x] = PK(228, 106, 26);
                    }
            };
            lavaFrame(pix, 0);
            lavaFrame(pix2, 1);
            has2 = true;
            break;
        }
        case B_COAL_ORE: case B_IRON_ORE: case B_GOLD_ORE: case B_DIAMOND_ORE: {
            speck(PK(127, 127, 127), 10, 2);
            uint32_t oc = (b == B_COAL_ORE) ? PK(34, 34, 38)
                         : (b == B_IRON_ORE) ? PK(198, 166, 134)
                         : (b == B_GOLD_ORE) ? PK(250, 216, 82)
                                             : PK(112, 240, 230);
            int seedOre = (b * 17) % 100;
            for (int cy = 0; cy < 4; cy++)
                for (int cx = 0; cx < 4; cx++) {
                    if (H32(cx, cy, seedOre) % 5 != 0) continue;
                    int bx = cx * 4 + (int)(H32(cx, cy, seedOre + 1) % 3);
                    int by = cy * 4 + (int)(H32(cx, cy, seedOre + 2) % 3);
                    for (int dy = 0; dy < 2; dy++)
                        for (int dx = 0; dx < 2; dx++) {
                            int x = bx + dx, y = by + dy;
                            if (x < 16 && y < 16 && H32(x, y, seedOre + 3) % 7 != 0)
                                pix[y][x] = oc;
                        }
                }
            break;
        }
        case B_BEDROCK: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    uint32_t h = H32(x, y, 14);
                    int base = (h % 3 == 0) ? 38 : (h % 3 == 1) ? 62 : 84;
                    pix[y][x] = PK(base, base, base + 4);
                }
            break;
        }
        case B_TNT: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    if (y >= 6 && y <= 9) {
                        // 白色横带 + 深色文字点缀
                        bool tick = (x % 4 == 1) && y >= 7 && y <= 8;
                        pix[y][x] = tick ? PK(60, 40, 40) : PK(236, 236, 236);
                    } else {
                        int n = (int)(H32(x, y, 15) % 9) - 4;
                        pix[y][x] = PK(204 + n, 64 + n, 52 + n);
                    }
                }
            break;
        }
        case B_CRAFT: {
            speck(PK(146, 110, 64), 8, 16);
            // 顶部工具痕迹
            for (int x = 2; x < 14; x += 3) pix[2][x] = PK(96, 70, 40);
            for (int y = 5; y < 14; y += 4) pix[y][7] = PK(96, 70, 40);
            break;
        }
        case B_FURNACE: {
            speck(PK(120, 120, 122), 9, 17);
            memcpy(pix2, pix, sizeof(uint32_t) * 16 * 16); // 第二帧先复制基础纹理
            // 炉口
            for (int y = 8; y <= 13; y++)
                for (int x = 4; x <= 11; x++)
                    pix[y][x] = PK(42, 42, 46);
            // 点亮版本
            for (int y = 9; y <= 12; y++)
                for (int x = 5; x <= 10; x++)
                    pix2[y][x] = PK(255, 150 + (int)(H32(x, y, 18) % 60), 40);
            for (int y = 8; y <= 13; y++)
                for (int x = 4; x <= 11; x++)
                    if (pix[y][x] == PK(42, 42, 46)) pix2[y][x] = PK(60, 50, 46);
            has2 = true;
            break;
        }
        case B_GLASS: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    bool border = (x == 0 || y == 0 || x == 15 || y == 15);
                    if (border) pix[y][x] = PK(130, 170, 185);
                    else if ((x + y) % 9 == 0) pix[y][x] = PK(226, 244, 250);
                    else pix[y][x] = PK(186, 226, 238);
                }
            break;
        }
        case B_BRICK: case B_MOSSY: {
            bool mossy = (b == B_MOSSY);
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    int row = y / 4;
                    int offset = (row % 2) * 4;
                    bool mortar = (y % 4 == 3) || ((x + offset) % 8 == 7);
                    uint32_t c;
                    if (mortar) c = PK(188, 178, 168);
                    else {
                        int n = (int)(H32(x, y, 19) % 17) - 8;
                        c = PK(152 + n, 84 + n, 62 + n);
                    }
                    if (mossy && H32(x / 2, y / 2, 20) % 3 == 0) c = PK(96, 124, 84);
                    pix[y][x] = c;
                }
            break;
        }
        case B_CHEST: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    bool border = (x == 0 || y == 0 || x == 15 || y == 15);
                    bool seam = (y == 6 || y == 7);
                    uint32_t c;
                    if (border) c = PK(92, 64, 34);
                    else if (seam) c = PK(110, 78, 42);
                    else {
                        int n = (int)(H32(x, y, 21) % 11) - 5;
                        c = PK(154 + n, 114 + n, 62 + n);
                    }
                    pix[y][x] = c;
                }
            // 锁扣
            pix[6][7] = pix[6][8] = PK(232, 204, 96);
            pix[7][7] = pix[7][8] = PK(200, 170, 70);
            break;
        }
        case B_SNOW: speck(PK(240, 248, 255), 5, 22); break;
        case B_ICE: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    bool streak = ((x + y * 2) % 7) == 0;
                    int n = (int)(H32(x, y, 23) % 9) - 4;
                    pix[y][x] = streak ? PK(210, 232, 250) : PK(158 + n, 200 + n, 240 + n);
                }
            break;
        }
        case B_CACTUS: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    bool edge = (x <= 1 || x >= 14);
                    int n = (int)(H32(x, y, 24) % 9) - 4;
                    if (edge) pix[y][x] = PK(62 + n, 102 + n, 46 + n);
                    else if (H32(x, y, 25) % 13 == 0) pix[y][x] = PK(210, 232, 190);
                    else pix[y][x] = PK(88 + n, 142 + n, 62 + n);
                }
            break;
        }
        case B_SPAWNER: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    bool bar = (x % 4 == 1);
                    int n = (int)(H32(x, y, 26) % 9) - 4;
                    pix[y][x] = bar ? PK(34, 34, 42) : PK(70 + n, 70 + n, 80 + n);
                }
            break;
        }
        case B_GRAVEL: {
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    int cell = (int)(H32(x / 3, y / 3, 27) % 46);
                    int base = 108 + cell;
                    bool edge = (x % 3 == 0) || (y % 3 == 0);
                    if (edge) base -= 26;
                    int n = (int)(H32(x, y, 28) % 9) - 4;
                    pix[y][x] = PK(base + n, base - 6 + n, base - 12 + n);
                }
            break;
        }
        default: {
            // 火把/花等精灵类方块：给个简单底色（图标用）
            Color bc = g_blocks[b].color;
            speck(PK(bc.r, bc.g, bc.b), 10, 30);
            break;
        }
    }
}

// 构建 16 级亮度图集
static void buildTex(Tex& t, const uint32_t pix[16][16], const uint32_t (*pix2OrNull)[16], bool has2) {
    static uint32_t strip[16 * 32 * 32];
    bool alpha = false;
    for (int lvl = 0; lvl < 16; lvl++) {
        for (int py = 0; py < 32; py++)
            for (int px = 0; px < 32; px++) {
                uint32_t src = pix[py / 2][px / 2];
                int sa = (int)((src >> 24) & 255);
                if (sa > 0 && sa < 255) alpha = true;
                Color c = applyLight(rgb(PR(src), PG(src), PB(src)), lvl);
                // 图集为 512x32 横向排布（16 个亮度级各占一列 32px），必须按列写入以匹配
                // 渲染时BitBlt(src, lvl*32, 0) 的横向采样；此前按竖直堆叠写入导致采样错位。
                strip[py * 512 + lvl * 32 + px] = PK(c.r, c.g, c.b) | ((uint32_t)(sa ? sa : 255) << 24);
            }
    }
    t.atlas = makeDIB(512, 32, strip);
    t.dc = CreateCompatibleDC(NULL);
    if (t.atlas) SelectObject(t.dc, t.atlas);
    t.hasAlpha = alpha;
    if (has2 && pix2OrNull) {
        static uint32_t strip2[16 * 32 * 32];
        for (int lvl = 0; lvl < 16; lvl++)
            for (int py = 0; py < 32; py++)
                for (int px = 0; px < 32; px++) {
                    uint32_t src = pix2OrNull[py / 2][px / 2];
                    int sa = (int)((src >> 24) & 255);
                    Color c = applyLight(rgb(PR(src), PG(src), PB(src)), lvl);
                    strip2[py * 512 + lvl * 32 + px] = PK(c.r, c.g, c.b) | ((uint32_t)(sa ? sa : 255) << 24);
                }
        t.atlas2 = makeDIB(512, 32, strip2);
        t.dc2 = CreateCompatibleDC(NULL);
        if (t.atlas2) SelectObject(t.dc2, t.atlas2);
    }
}

// ---------- 物品图标： 6x16 逻辑 -> 32x32）----------
static void iconFromPixels(HBITMAP& bmp, HDC& dc, const uint32_t pix[16][16]) {
    static uint32_t big[32 * 32];
    for (int py = 0; py < 32; py++)
        for (int px = 0; px < 32; px++)
            big[py * 32 + px] = pix[py / 2][px / 2];
    bmp = makeDIB(32, 32, big);
    dc = CreateCompatibleDC(NULL);
    if (bmp) SelectObject(dc, bmp);
}

static void genToolIcon(int itemId, HBITMAP& bmp, HDC& dc) {
    const ItemDef& d = g_items[itemId];
    Color mat = d.color;
    Color handle = rgb(140, 104, 58);
    Color matDark = scaleColor(mat, 0.72f);
    uint32_t pix[16][16] = {};
    auto set = [&](int x, int y, Color c) {
        if (x >= 0 && x < 16 && y >= 0 && y < 16) pix[y][x] = PK(c.r, c.g, c.b);
    };
    auto rect = [&](int x, int y, int w, int h, Color c) {
        for (int dy = 0; dy < h; dy++)
            for (int dx = 0; dx < w; dx++) set(x + dx, y + dy, c);
    };
    // 手柄（对角）
    for (int i = 0; i < 8; i++) rect(3 + i, 12 - i, 2, 2, handle);

    switch (d.toolType) {
        case TT_PICKAXE:
            rect(5, 2, 7, 2, mat);
            rect(4, 3, 2, 3, mat);
            rect(11, 3, 2, 3, mat);
            rect(5, 2, 2, 1, matDark);
            break;
        case TT_AXE:
            rect(8, 2, 5, 5, mat);
            rect(7, 3, 2, 3, mat);
            rect(8, 6, 3, 1, matDark);
            break;
        case TT_SHOVEL:
            rect(8, 2, 4, 5, mat);
            rect(9, 6, 2, 1, matDark);
            break;
        case TT_SWORD:
            rect(7, 1, 2, 8, mat);
            rect(7, 0, 2, 1, matDark);
            rect(5, 9, 6, 2, matDark);
            rect(7, 11, 2, 3, handle);
            rect(6, 14, 4, 1, matDark);
            break;
        default:
            rect(5, 5, 6, 6, mat);
            break;
    }
    iconFromPixels(bmp, dc, pix);
}

static void genItemIcon(int itemId, HBITMAP& bmp, HDC& dc) {
    if (itemId >= I_W_PICK && itemId < I_COUNT) { genToolIcon(itemId, bmp, dc); return; }
    uint32_t pix[16][16] = {};
    auto set = [&](int x, int y, Color c) {
        if (x >= 0 && x < 16 && y >= 0 && y < 16) pix[y][x] = PK(c.r, c.g, c.b);
    };
    auto rect = [&](int x, int y, int w, int h, Color c) {
        for (int dy = 0; dy < h; dy++)
            for (int dx = 0; dx < w; dx++) set(x + dx, y + dy, c);
    };
    auto circle = [&](int cx, int cy, int r, Color c) {
        for (int y = -r; y <= r; y++)
            for (int x = -r; x <= r; x++)
                if (x * x + y * y <= r * r) set(cx + x, cy + y, c);
    };

    switch (itemId) {
        case I_STICK:
            for (int i = 0; i < 9; i++) rect(4 + i, 11 - i, 2, 2, rgb(150, 112, 62));
            break;
        case I_COAL:
            circle(8, 8, 5, rgb(38, 38, 42));
            circle(6, 6, 2, rgb(70, 70, 76));
            break;
        case I_IRON_INGOT: case I_GOLD_INGOT: {
            Color c = (itemId == I_IRON_INGOT) ? rgb(222, 222, 226) : rgb(250, 222, 84);
            rect(3, 7, 10, 4, c);
            rect(4, 6, 8, 1, scaleColor(c, 1.1f));
            rect(4, 11, 8, 1, scaleColor(c, 0.75f));
            break;
        }
        case I_DIAMOND:
            // 菱形
            for (int y = 0; y < 12; y++) {
                int w2 = 6 - std::abs(y - 5) + (y < 5 ? 0 : 0);
                w2 = (y < 5) ? (2 + y) : (11 - y);
                if (w2 > 0) rect(8 - w2 / 2, 2 + y, w2, 1, rgb(84, 232, 222));
            }
            rect(6, 4, 2, 2, rgb(180, 255, 250));
            break;
        case I_GUNPOWDER:
            rect(4, 8, 8, 4, rgb(120, 120, 124));
            rect(5, 6, 6, 2, rgb(140, 140, 144));
            rect(6, 5, 3, 1, rgb(100, 100, 104));
            break;
        case I_FLINT:
            rect(4, 6, 7, 5, rgb(88, 88, 96));
            rect(5, 5, 5, 1, rgb(120, 120, 128));
            rect(9, 11, 3, 1, rgb(60, 60, 66));
            break;
        case I_FLINT_STEEL:
            rect(3, 6, 6, 5, rgb(170, 170, 180));
            rect(9, 5, 4, 7, rgb(120, 120, 130));
            rect(4, 7, 4, 1, rgb(220, 220, 230));
            break;
        case I_APPLE:
            circle(8, 9, 5, rgb(222, 54, 52));
            rect(7, 3, 2, 3, rgb(110, 78, 40));
            rect(9, 3, 3, 2, rgb(90, 160, 60));
            rect(5, 6, 2, 2, rgb(255, 130, 120));
            break;
        case I_RAW_BEEF: case I_COOKED_BEEF: {
            Color c = (itemId == I_RAW_BEEF) ? rgb(228, 124, 124) : rgb(164, 92, 52);
            circle(8, 8, 5, c);
            rect(5, 6, 3, 2, scaleColor(c, 1.25f));
            rect(9, 9, 3, 2, scaleColor(c, 0.8f));
            break;
        }
        case I_ROTTEN_FLESH:
            circle(8, 8, 5, rgb(134, 124, 64));
            rect(5, 6, 2, 2, rgb(96, 110, 50));
            rect(9, 9, 3, 2, rgb(110, 96, 60));
            break;
        default:
            rect(5, 5, 6, 6, rgb(255, 0, 255));
            break;
    }
    iconFromPixels(bmp, dc, pix);
}

// ================= 初始化 / 清理 =================
static HFONT makeFont(int height, int weight, bool italic = false) {
    return CreateFontW(-height, 0, 0, 0, weight, italic, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                       DEFAULT_PITCH, L"Microsoft YaHei");
}

void render::init(HWND hwnd, int w, int h) {
    g_hwnd = hwnd;
    g_fontTitle = makeFont(52, 800);
    g_fontBig = makeFont(26, 700);
    g_fontMed = makeFont(17, 600);
    g_fontSmall = makeFont(13, 500);
    g_fontTiny = makeFont(11, 500);
    texLogInit();
    {
        std::wstring dp = gameFile("block/dirt.png");
        std::string dp8; for (wchar_t wc : dp) dp8.push_back((char)(wc < 128 ? wc : '?'));
        texLog(("probe path: " + dp8).c_str());
    }

    // 方块纹理
    for (int b = 0; b < B_COUNT; b++) {
        static uint32_t pix[16][16], pix2[16][16];
        bool has2 = false;
        genBlockTex(b, pix, has2, pix2);
        // 尝试加载原版贴图（textures/block/<name>.png，16x16 带 alpha）；失败保留程序化纹理
        static const char* kBlockTex[B_COUNT] = {
            NULL,          /* B_AIR */
            "dirt", "grass", "stone", "cobble", "sand", "sandstone",
            "log", "leaves", "planks",
            "water", "lava",
            "coal_ore", "iron_ore", "gold_ore", "diamond_ore", "bedrock",
            "torch", "tnt", "craft", "furnace", "glass",
            "brick", "mossy", "chest",
            "snow", "ice", "cactus", "spawner",
            "flower_r", "flower_y", "gravel",
            // ---- 下界 ----
            "netherrack", "nether_bricks", "glowstone", "soul_sand", "magma",
            "nether_quartz_ore", "nether_gold_ore", "obsidian", "quartz_block",
            "nether_portal", "nether_wart"
        };
        if (kBlockTex[b]) {
            RawTex rt;
            bool ok = loadTex(std::string("block/") + kBlockTex[b] + ".png", 16, 16, rt) && texVisible(rt);
            texLog((std::string("block ") + kBlockTex[b] + (ok ? "  LOAD-OK" : "  FALLBACK")).c_str());
            if (ok) {
                for (int y = 0; y < 16; y++)
                    for (int x = 0; x < 16; x++) pix[y][x] = rt.px[(size_t)y * 16 + x];
                if (b == B_FURNACE) {
                    RawTex rt2;
                    if (loadTex("block/furnace_on.png", 16, 16, rt2) && texVisible(rt2)) {
                        for (int y = 0; y < 16; y++)
                            for (int x = 0; x < 16; x++) pix2[y][x] = rt2.px[(size_t)y * 16 + x];
                        has2 = true;
                    }
                }
            }
        }
        buildTex(g_blockTex[b], pix, has2 ? pix2 : nullptr, has2);
    }
    // 物品图标
    for (int id = B_COUNT; id < I_COUNT; id++) {
        HBITMAP bmp = NULL; HDC dc = NULL;
        static const char* kItemTex[] = {
            "stick", "coal", "iron_ingot", "gold_ingot", "diamond",
            "gunpowder", "flint", "flint_steel",
            "apple", "raw_beef", "cooked_beef", "rotten_flesh",
            "w_pick", "w_axe", "w_shovel", "w_sword",
            "s_pick", "s_axe", "s_shovel", "s_sword",
            "i_pick", "i_axe", "i_shovel", "i_sword",
            "d_pick", "d_axe", "d_shovel", "d_sword",
            // ---- 下界物品 ----
            "quartz", "glowstone_dust", "blaze_rod", "ghast_tear"
        };
        int ti = id - B_COUNT;
        bool loaded = false;
        if (ti >= 0 && ti < (int)(sizeof(kItemTex) / sizeof(kItemTex[0]))) {
            RawTex rt;
            bool ok = loadTex(std::string("item/") + kItemTex[ti] + ".png", 16, 16, rt) && texVisible(rt);
            texLog((std::string("item  ") + kItemTex[ti] + (ok ? "  LOAD-OK" : "  FALLBACK")).c_str());
            if (ok) {
                static uint32_t pix16[16][16];
                for (int y = 0; y < 16; y++)
                    for (int x = 0; x < 16; x++) pix16[y][x] = rt.px[(size_t)y * 16 + x];
                iconFromPixels(bmp, dc, pix16); // iconFromPixels 直接拷贝像素值，alpha 保留
                loaded = (bmp != NULL);
            }
        }
        if (!loaded) genItemIcon(id, bmp, dc);
        g_itemIcon[id] = bmp;
        g_itemIconDC[id] = dc;
    }
    // HUD 图标（心/食物，16x16 带 alpha）
    {
        static const char* kHudTex[4] = { "icon/heart_full.png", "icon/heart_half.png", "icon/food_full.png", "icon/food_half.png" };
        for (int i = 0; i < 4; i++) {
            RawTex rt;
            bool ok = loadTex(kHudTex[i], 16, 16, rt) && texVisible(rt);
            texLog((std::string("icon  ") + kHudTex[i] + (ok ? "  LOAD-OK" : "  FALLBACK")).c_str());
            if (ok) {
                g_hudIcons[i] = makeDIB(16, 16, rt.px.data());
                if (g_hudIcons[i]) {
                    g_hudIconDC[i] = CreateCompatibleDC(NULL);
                    SelectObject(g_hudIconDC[i], g_hudIcons[i]);
                }
            }
        }
    }
    resize(w, h);
}

void render::shutdown() {
    for (int b = 0; b < B_COUNT; b++) {
        if (g_blockTex[b].atlas) DeleteObject(g_blockTex[b].atlas);
        if (g_blockTex[b].dc) DeleteDC(g_blockTex[b].dc);
        if (g_blockTex[b].atlas2) DeleteObject(g_blockTex[b].atlas2);
        if (g_blockTex[b].dc2) DeleteDC(g_blockTex[b].dc2);
    }
    for (auto& kv : g_itemIcon) if (kv.second) DeleteObject(kv.second);
    for (auto& kv : g_itemIconDC) if (kv.second) DeleteDC(kv.second);
    for (int i = 0; i < 4; i++) {
        if (g_hudIcons[i]) DeleteObject(g_hudIcons[i]);
        if (g_hudIconDC[i]) DeleteDC(g_hudIconDC[i]);
        g_hudIcons[i] = NULL; g_hudIconDC[i] = NULL;
    }
    for (auto& kv : g_brushes) if (kv.second) DeleteObject(kv.second);
    g_brushes.clear();
    if (g_fontTitle) DeleteObject(g_fontTitle);
    if (g_fontBig) DeleteObject(g_fontBig);
    if (g_fontMed) DeleteObject(g_fontMed);
    if (g_fontSmall) DeleteObject(g_fontSmall);
    if (g_fontTiny) DeleteObject(g_fontTiny);
    if (g_memBmp) DeleteObject(g_memBmp);
    if (g_memDC) DeleteDC(g_memDC);
    g_memBmp = NULL; g_memDC = NULL; g_memBits = NULL;
}

void render::resize(int w, int h) {
    if (w <= 0 || h <= 0) return;
    if (g_memBmp) { DeleteObject(g_memBmp); g_memBmp = NULL; }
    if (g_memDC) { DeleteDC(g_memDC); g_memDC = NULL; }
    g_bw = w; g_bh = h;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = NULL;
    g_memBmp = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    g_memDC = CreateCompatibleDC(NULL);
    if (g_memBmp) SelectObject(g_memDC, g_memBmp);
    g_memBits = (uint32_t*)bits;
}

// ================= 天空 =================
static void drawSky(GameState& g, HDC dc) {
    // ---- 下界：暗红渐变 + 飘升余烬，无日月星云 ----
    if (g.dimension == 1) {
        Color top = rgb(38, 8, 6), hor = rgb(104, 30, 16);
        if (g_memBits) {
            for (int y = 0; y < g_bh; y++) {
                float f = clampf((float)y / g_bh * 1.25f, 0, 1);
                Color c = mixColor(top, hor, f);
                uint32_t px = PK(c.r, c.g, c.b);
                uint32_t* row = g_memBits + (size_t)y * g_bw;
                for (int x = 0; x < g_bw; x++) row[x] = px;
            }
        }
        // 余烬粒子（缓慢上飘，随相机视差）
        for (int i = 0; i < 42; i++) {
            uint32_t h = noise::hash2(i, 13, 777);
            float rise = 14.0f + (h % 26);
            float ex = std::fmod((float)(h % 2000) + g.gameTimeSec * (2.0f + (h % 6)) - g.camX * BS * 0.3f, (float)g_bw + 60) - 30;
            float ey = std::fmod((float)((h >> 8) % 1400) - g.gameTimeSec * rise, (float)g_bh + 60);
            if (ey < 0) ey += g_bh + 60;
            ey = g_bh - std::fmod(g_bh - ey, (float)g_bh + 60);
            int br = 190 + (int)((h >> 4) % 65);
            fillR(dc, (int)ex, (int)ey, 2, 2, rgb(br, (int)(br * 0.5f), 18));
        }
        return;
    }

    float dayF = g.daylight();
    float t = g.dayTime;

    Color nightTop = rgb(8, 10, 30), nightHor = rgb(22, 26, 54);
    Color dayTop = rgb(108, 168, 240), dayHor = rgb(168, 208, 250);
    Color top = mixColor(nightTop, dayTop, dayF);
    Color hor = mixColor(nightHor, dayHor, dayF);

    // 晨昏暖色
    float warm = 0;
    if (t > 0.38f && t < 0.62f) warm = 1.0f - std::fabsf(t - 0.50f) / 0.12f;
    else if (t > 0.90f || t < 0.10f) {
        float td = (t > 0.5f) ? t - 1.0f : t;
        warm = 1.0f - std::fabsf(td) / 0.10f;
    }
    warm = clampf(warm, 0, 1) * (1.0f - dayF * 0.4f);
    hor = mixColor(hor, rgb(248, 158, 88), warm * 0.65f);
    top = mixColor(top, rgb(120, 90, 130), warm * 0.25f);

    // 渐变（直接写像素）
    if (g_memBits) {
        for (int y = 0; y < g_bh; y++) {
            float f = clampf((float)y / g_bh * 1.35f, 0, 1);
            Color c = mixColor(top, hor, f);
            uint32_t px = PK(c.r, c.g, c.b);
            uint32_t* row = g_memBits + (size_t)y * g_bw;
            for (int x = 0; x < g_bw; x++) row[x] = px;
        }
    }

    // 星星（夜晚）
    if (dayF < 0.5f) {
        float starA = clampf((0.5f - dayF) * 2.5f, 0, 1);
        int starN = (int)(starA * 70);
        for (int i = 0; i < starN; i++) {
            uint32_t h = noise::hash2(i, 7, 999);
            int sx = (int)(h % (uint32_t)g_bw);
            int sy = (int)((h >> 8) % (uint32_t)(g_bh / 2));
            int br = 120 + (int)(starA * 135);
            fillR(dc, sx, sy, 2, 2, rgb(br, br, clampi(br + 20, 0, 255)));
        }
    }

    // 太阳 / 月亮
    float w2 = (float)g_bw, h2 = (float)g_bh;
    if (t < 0.56f) {
        float u = clampf(t / 0.55f, 0, 1);
        int sx = (int)(-60 + u * (w2 + 120));
        int sy = (int)(h2 * 0.78 - std::sin(u * 3.14159f) * h2 * 0.58);
        Color haloC = mixColor(hor, rgb(255, 236, 150), 0.4f);
        fillEllipse(dc, sx - 38, sy - 38, sx + 38, sy + 38, haloC);
        fillEllipse(dc, sx - 25, sy - 25, sx + 25, sy + 25, rgb(255, 246, 190));
        fillEllipse(dc, sx - 18, sy - 18, sx + 18, sy + 18, rgb(255, 236, 120));
    } else {
        float u = clampf((t - 0.55f) / 0.45f, 0, 1);
        int mx = (int)(-60 + u * (w2 + 120));
        int my = (int)(h2 * 0.78 - std::sin(u * 3.14159f) * h2 * 0.55);
        fillEllipse(dc, mx - 24, my - 24, mx + 24, my + 24, mixColor(hor, rgb(226, 230, 240), 0.3f));
        fillEllipse(dc, mx - 17, my - 17, mx + 17, my + 17, rgb(226, 230, 240));
        fillR(dc, mx - 8, my - 6, 6, 6, rgb(196, 200, 214)); // 环形山
        fillR(dc, mx + 3, my + 4, 5, 5, rgb(200, 204, 218));
    }

    // 云
    Color cloudC = mixColor(rgb(70, 76, 96), rgb(250, 252, 255), clampf(dayF * 1.2f, 0, 1));
    for (int i = 0; i < 5; i++) {
        uint32_t h = noise::hash2(i, 31, 555);
        float speed = 4.0f + (h % 5);
        float cx = std::fmod((float)(h % 2000) + g.gameTimeSec * speed - g.camX * BS * 0.25f, (float)g_bw + 400) - 200;
        int cy = 40 + (int)(h % 130);
        int cw = 90 + (int)(h % 80);
        fillEllipse(dc, (int)cx, cy, (int)cx + cw, cy + 26, cloudC);
        fillEllipse(dc, (int)cx + cw * 0.25f, cy - 12, (int)cx + cw * 0.75f, cy + 16, cloudC);
    }
}

// ================= 世界渲染 =================
static void drawTorchSprite(HDC dc, int px, int py, float time) {
    // 木棍
    fillR(dc, px + 14, py + 12, 4, 16, rgb(120, 88, 48));
    // 火焰（闪烁）
    float fl = std::sin(time * 13.0f) * 1.5f;
    fillR(dc, px + 12, py + 5 + (int)fl, 8, 8, rgb(255, 140, 30));
    fillR(dc, px + 13, py + 2 + (int)fl, 6, 6, rgb(255, 210, 60));
    fillR(dc, px + 14, py + 1 + (int)fl, 4, 4, rgb(255, 250, 170));
}

static void drawFlowerSprite(HDC dc, int px, int py, bool red) {
    fillR(dc, px + 15, py + 14, 2, 12, rgb(70, 130, 50));
    Color petal = red ? rgb(222, 64, 60) : rgb(240, 220, 70);
    fillR(dc, px + 11, py + 8, 10, 8, petal);
    fillR(dc, px + 13, py + 6, 6, 12, petal);
    fillR(dc, px + 14, py + 10, 4, 4, red ? rgb(255, 220, 80) : rgb(200, 120, 40));
}

static void drawCracks(HDC dc, int px, int py, int bx, int by, float progress) {
    int stage = (int)(progress * 9.0f);
    if (stage <= 0) return;
    for (int i = 0; i < stage + 2; i++) {
        uint32_t h = H32(bx * 31 + i, by * 17, 77);
        int x1 = px + (int)(h % 28);
        int y1 = py + (int)((h >> 5) % 28);
        int x2 = px + (int)((h >> 10) % 28);
        int y2 = py + (int)((h >> 15) % 28);
        MoveToEx(dc, x1, y1, NULL);
        LineTo(dc, x2, y2);
    }
}

// 洞穴/室内空气底色：土壁式纹理——基础色 + 逐格亮度抖动 + 被覆盖阴影
// （正上方有不透明方块时压暗，如树下/屋檐下）+ 深浅斑点，
// 避免室内被读成一块平涂的实心方块（例如树下的洞像凭空多了个土块）
static void fillInteriorBg(HDC dc, int px, int py, int bx, int by,
                           int packed, float dayF, bool nv, bool covered) {
    int sky = packed >> 8, blk = packed & 255;
    int lvl = (int)(sky * dayF);
    if (blk > lvl) lvl = blk;
    lvl = clampi(lvl, 0, 15);
    float s;
    if (nv) { lvl = 15; s = 1.9f; }              // 夜视：提亮室内，便于视物
    else s = 0.25f + lvl / 15.0f * 1.15f;
    if (covered) s *= 0.72f;                     // 上方不透明方块的投影
    uint32_t h = H32(bx, by, 41);
    s *= 0.94f + (float)(h % 13) * 0.01f;        // 逐格 ±6% 抖动，打破平涂感
    Color cc = scaleColor(rgb(52, 40, 30), s);
    fillR(dc, px, py, BS, BS, cc);
    Color dk = scaleColor(rgb(52, 40, 30), s * 0.70f);
    Color lt = scaleColor(rgb(52, 40, 30), s * 1.22f);
    for (int i = 0; i < 2; i++) {                // 深色斑点（墙质感）
        uint32_t q = H32(bx, by, 57 + i);
        fillR(dc, px + (int)(q % (BS - 3)), py + (int)((q >> 7) % (BS - 3)), 3, 3, dk);
    }
    uint32_t q2 = H32(bx, by, 91);               // 浅色斑点
    fillR(dc, px + 2 + (int)(q2 % (BS - 5)), py + 2 + (int)((q2 >> 7) % (BS - 5)), 2, 2, lt);
}

// ================= 实体精灵 =================
static void drawMobSprite(HDC dc, const Mob& m, int px, int pyFeet, float dayF) {
    // px: 屏幕中心 x，pyFeet: 脚部 y
    Color hurtC = rgb(255, 90, 90);
    bool hurt = m.hurtFlash > 0;
    auto C = [&](Color c) -> Color { return hurt ? mixColor(c, hurtC, 0.55f) : c; };
    float walk = std::sin(m.x * 2.2f) * 3.0f; // 用位置做步态相位
    int fd = m.faceDir >= 0 ? 1 : -1;

    switch (m.type) {
        case MT_ZOMBIE: {
            Color skin = C(rgb(104, 158, 96)), shirt = C(rgb(64, 128, 128)), pants = C(rgb(72, 72, 136));
            // 腿
            fillR(dc, px - 7, pyFeet - 14 + (int)(walk * 0.5), 6, 14, pants);
            fillR(dc, px + 1, pyFeet - 14 - (int)(walk * 0.5), 6, 14, pants);
            // 身体
            fillR(dc, px - 8, pyFeet - 28, 16, 15, shirt);
            // 前伸的手臂
            fillR(dc, px + (fd > 0 ? 8 : -8 - 12), pyFeet - 26, 12, 5, skin);
            // 头
            fillR(dc, px - 7, pyFeet - 40, 14, 13, skin);
            fillR(dc, px - 5 + (fd > 0 ? 2 : 0), pyFeet - 36, 3, 3, rgb(30, 40, 30));
            fillR(dc, px + 1 + (fd > 0 ? 2 : 0), pyFeet - 36, 3, 3, rgb(30, 40, 30));
            break;
        }
        case MT_CREEPER: {
            Color green = C(rgb(84, 168, 72)), dark = C(rgb(58, 128, 52));
            bool flash = (m.fuse >= 0) && ((int)(m.fuse * 9) % 2 == 0);
            if (flash) { green = rgb(220, 240, 220); dark = rgb(180, 200, 180); }
            fillR(dc, px - 8, pyFeet - 6, 6, 6, dark);
            fillR(dc, px + 2, pyFeet - 6, 6, 6, dark);
            fillR(dc, px - 7, pyFeet - 22, 14, 17, green);
            fillR(dc, px - 6, pyFeet - 34, 12, 12, green);
            // 脸
            fillR(dc, px - 4, pyFeet - 31, 3, 3, rgb(20, 30, 20));
            fillR(dc, px + 1, pyFeet - 31, 3, 3, rgb(20, 30, 20));
            fillR(dc, px - 2, pyFeet - 27, 4, 5, rgb(20, 30, 20));
            break;
        }
        case MT_SPIDER: {
            Color body = C(rgb(48, 40, 40));
            float leg = std::sin(m.x * 3.0f) * 2.5f;
            for (int i = 0; i < 3; i++) {
                fillR(dc, px - 12 - i * 2, pyFeet - 8 + (int)(leg * (i % 2 ? 1 : -1)), 3, 8, body);
                fillR(dc, px + 9 + i * 2, pyFeet - 8 - (int)(leg * (i % 2 ? 1 : -1)), 3, 8, body);
            }
            fillR(dc, px - 9, pyFeet - 12, 18, 9, body);
            fillR(dc, px + (fd > 0 ? 6 : -12), pyFeet - 11, 6, 6, body);
            fillR(dc, px + (fd > 0 ? 8 : -11), pyFeet - 10, 2, 2, rgb(220, 50, 50));
            fillR(dc, px + (fd > 0 ? 10 : -9), pyFeet - 10, 2, 2, rgb(220, 50, 50));
            break;
        }
        case MT_SLIME_BIG: case MT_SLIME_SMALL: {
            bool big = (m.type == MT_SLIME_BIG);
            int w = big ? 22 : 12, h = big ? 16 : 8;
            float sq = clampf(1.0f + m.vy * 0.02f, 0.75f, 1.25f);
            int hh = (int)(h * sq);
            Color green = C(rgb(112, 200, 92));
            fillR(dc, px - w / 2, pyFeet - hh, w, hh, green);
            fillR(dc, px - w / 2 + 2, pyFeet - hh + 2, w - 4, 3, mixColor(green, rgb(255, 255, 255), 0.3f));
            fillR(dc, px - 4, pyFeet - hh + 4, 2, 2, rgb(30, 50, 30));
            fillR(dc, px + 2, pyFeet - hh + 4, 2, 2, rgb(30, 50, 30));
            break;
        }
        case MT_PIG: {
            Color pink = C(rgb(232, 152, 156)), dark = scaleColor(pink, 0.8f);
            fillR(dc, px - 8, pyFeet - 6 + (int)(walk * 0.4), 4, 6, dark);
            fillR(dc, px + 4, pyFeet - 6 - (int)(walk * 0.4), 4, 6, dark);
            fillR(dc, px - 9, pyFeet - 14, 18, 9, pink);
            fillR(dc, px + (fd > 0 ? 6 : -12), pyFeet - 15, 7, 7, pink);
            fillR(dc, px + (fd > 0 ? 11 : -12), pyFeet - 12, 3, 3, rgb(200, 110, 120));
            fillR(dc, px + (fd > 0 ? 8 : -9), pyFeet - 13, 2, 2, rgb(40, 30, 30));
            break;
        }
        case MT_COW: {
            Color white = C(rgb(236, 236, 236)), black = C(rgb(40, 38, 38));
            fillR(dc, px - 9, pyFeet - 7 + (int)(walk * 0.4), 4, 7, black);
            fillR(dc, px + 5, pyFeet - 7 - (int)(walk * 0.4), 4, 7, black);
            fillR(dc, px - 10, pyFeet - 17, 20, 11, white);
            fillR(dc, px - 6, pyFeet - 15, 6, 5, black);
            fillR(dc, px + 3, pyFeet - 13, 5, 4, black);
            fillR(dc, px + (fd > 0 ? 8 : -14), pyFeet - 19, 7, 8, white);
            fillR(dc, px + (fd > 0 ? 12 : -14), pyFeet - 21, 3, 2, rgb(210, 210, 200));
            fillR(dc, px + (fd > 0 ? 11 : -10), pyFeet - 16, 2, 2, rgb(40, 30, 30));
            break;
        }
        case MT_VILLAGER: {
            Color robe = C(rgb(112, 82, 60)), skin = C(rgb(192, 142, 110));
            fillR(dc, px - 6, pyFeet - 14, 5, 14, robe);
            fillR(dc, px + 1, pyFeet - 14 + (int)(walk * 0.4), 5, 14, robe);
            fillR(dc, px - 7, pyFeet - 30, 14, 17, robe);
            fillR(dc, px - 6, pyFeet - 42, 12, 12, skin);
            fillR(dc, px + (fd > 0 ? 2 : -5), pyFeet - 38, 4, 5, scaleColor(skin, 0.85f)); // 大鼻子
            fillR(dc, px - 4 + (fd > 0 ? 1 : 0), pyFeet - 39, 2, 2, rgb(250, 250, 250));
            fillR(dc, px + 2 + (fd > 0 ? 1 : 0), pyFeet - 39, 2, 2, rgb(250, 250, 250));
            fillR(dc, px - 3, pyFeet - 43, 6, 2, rgb(90, 60, 40));
            break;
        }
        case MT_BLAZE: {
            // 烈焰人：黄核 + 旋转棒条
            Color core = C(rgb(255, 208, 40)), rod = C(rgb(255, 150, 20));
            float ph = m.x * 2.6f + m.aiTimer * 3.0f;
            for (int i = 0; i < 6; i++) {
                float a = ph + i * 1.0472f;
                int rx = px + (int)(std::cos(a) * 11.0f);
                int ry = pyFeet - 17 + (int)(std::sin(a) * 8.0f);
                fillR(dc, rx - 2, ry - 2, 4, 4, rod);
            }
            fillEllipse(dc, px - 7, pyFeet - 24, px + 7, pyFeet - 10, core);
            fillR(dc, px - 3, pyFeet - 19, 2, 3, rgb(60, 40, 8));   // 眼
            fillR(dc, px + 1, pyFeet - 19, 2, 3, rgb(60, 40, 8));
            break;
        }
        case MT_MAGMA_CUBE: {
            // 岩浆怪：岩浆壳 + 内部 glow，仿史莱姆挤压
            float sq = clampf(1.0f + m.vy * 0.02f, 0.75f, 1.25f);
            int w = 16, h = std::max(5, (int)(12 * sq));
            Color shell = C(rgb(122, 42, 12)), glow = C(rgb(255, 140, 30));
            fillR(dc, px - w / 2, pyFeet - h, w, h, shell);
            fillR(dc, px - w / 2 + 3, pyFeet - h + 3, w - 6, std::max(2, h - 6), glow);
            fillR(dc, px - w / 2 + 5, pyFeet - h + 5, w - 10, std::max(1, h - 10), shell);
            fillR(dc, px - 3, pyFeet - h + 4, 2, 2, rgb(255, 224, 110)); // 眼
            fillR(dc, px + 1, pyFeet - h + 4, 2, 2, rgb(255, 224, 110));
            break;
        }
        case MT_GHAST: {
            // 恶魂：白身 + 触手 + 眼，上下浮动
            Color white = C(rgb(242, 242, 242));
            float bob = std::sin(m.y * 1.3f) * 4.0f;
            int gy = pyFeet - 34 + (int)bob;
            fillR(dc, px - 12, gy, 24, 20, white);
            for (int i = 0; i < 4; i++) {  // 触手
                int tx = px - 10 + i * 6;
                float tw = std::sin(m.x * 2.0f + i * 1.7f) * 2.5f;
                fillR(dc, tx, gy + 20, 3, 8 + (int)tw, white);
            }
            fillR(dc, px - 7, gy + 6, 4, 4, rgb(70, 46, 46));   // 眼
            fillR(dc, px + 3, gy + 6, 4, 4, rgb(70, 46, 46));
            fillR(dc, px - 3, gy + 13, 6, 3, rgb(70, 46, 46));  // 嘴
            break;
        }
        default: break;
    }
    (void)dayF;
}

static void drawPlayerSprite(HDC dc, const GameState& g, int px, int pyFeet) {
    const Player& p = g.player;
    Color hurtC = rgb(255, 90, 90);
    bool hurt = p.hurtFlash > 0;
    auto C = [&](Color c) -> Color { return hurt ? mixColor(c, hurtC, 0.5f) : c; };
    int fd = p.faceDir >= 0 ? 1 : -1;
    float walk = (std::fabs(p.vx) > 0.3f && p.onGround) ? std::sin(p.walkAnim) * 4.0f : 0;
    float swing = p.swingAnim > 0 ? std::sin(p.swingAnim * 3.14159f) : 0;

    Color skin = C(rgb(226, 174, 138)), shirt = C(rgb(64, 162, 172)),
          pants = C(rgb(66, 70, 128)), hair = C(rgb(76, 52, 34));

    // 腿
    fillR(dc, px - 7, pyFeet - 14 + (int)(walk * 0.6), 6, 14, pants);
    fillR(dc, px + 1, pyFeet - 14 - (int)(walk * 0.6), 6, 14, pants);
    // 身体
    fillR(dc, px - 8, pyFeet - 28, 16, 15, shirt);
    // 后臂
    fillR(dc, px - (fd > 0 ? 11 : -5), pyFeet - 27, 5, 11, shirt);
    // 头
    fillR(dc, px - 7, pyFeet - 41, 14, 13, skin);
    fillR(dc, px - 7, pyFeet - 41, 14, 4, hair);
    // 眼睛
    fillR(dc, px - 3 + (fd > 0 ? 2 : 0), pyFeet - 36, 2, 3, rgb(40, 40, 60));
    fillR(dc, px + 2 + (fd > 0 ? 2 : 0), pyFeet - 36, 2, 3, rgb(40, 40, 60));
    // 前臂（挥手挖掘动画）
    int armY = pyFeet - 27 + (int)(swing * -6);
    fillR(dc, px + (fd > 0 ? 6 : -11), armY, 5, 11, shirt);
    // 手持物品
    int held = g.heldItem();
    if (held > 0) {
        int hx = px + (fd > 0 ? 9 : -9 - 12);
        int hy = armY - 8 + (int)(swing * 4);
        drawIconAt(dc, hx, hy, 16, held);
    }
}

// 图标绘制（方块用图集，物品用图标）
static void drawIconAt(HDC dc, int x, int y, int size, int itemId) {
    if (itemId <= 0) return;
    if (itemId < B_COUNT) {
        Tex* t = &g_blockTex[itemId];
        if (t->atlas) {
            if (t->hasAlpha) blendRect(dc, x, y, size, size, t->dc, 15 * 32, 0, 32, 32);
            else BitBlt(dc, x, y, size, size, t->dc, 15 * 32, 0, SRCCOPY);
        }
    } else {
        auto it = g_itemIcon.find(itemId);
        if (it != g_itemIcon.end() && it->second)
            blendRect(dc, x, y, size, size, g_itemIconDC[itemId], 0, 0, 32, 32);
    }
}

// ================= HUD =================
static void drawHeart(HDC dc, int x, int y, bool full, bool half) {
    int icon = full ? 0 : (half ? 1 : -1);
    if (icon >= 0 && g_hudIcons[icon]) {
        blendRect(dc, x - 1, y, 16, 16, g_hudIconDC[icon], 0, 0, 16, 16);
        return;
    }
    // 简单心形：两个圆 + 三角
    Color c = (full || half) ? rgb(224, 44, 44) : rgb(56, 56, 62);
    fillEllipse(dc, x, y + 2, x + 8, y + 10, c);
    fillEllipse(dc, x + 6, y + 2, x + 14, y + 10, c);
    HBRUSH b = brush(c);
    HGDIOBJ op = SelectObject(dc, b);
    HGDIOBJ oPen = SelectObject(dc, (HPEN)GetStockObject(NULL_PEN));
    POINT tri[3] = {{x + 1, y + 7}, {x + 13, y + 7}, {x + 7, y + 14}};
    Polygon(dc, tri, 3);
    SelectObject(dc, oPen);
    SelectObject(dc, op);
}

static void drawDrumstick(HDC dc, int x, int y, bool full, bool half) {
    int icon = full ? 2 : (half ? 3 : -1);
    if (icon >= 0 && g_hudIcons[icon]) {
        blendRect(dc, x - 1, y, 16, 16, g_hudIconDC[icon], 0, 0, 16, 16);
        return;
    }
    Color meat = (full || half) ? rgb(178, 116, 62) : rgb(56, 56, 62);
    fillEllipse(dc, x + 2, y, x + 12, y + 9, meat);
    fillR(dc, x, y + 8, 6, 3, (full || half) ? rgb(236, 230, 210) : rgb(70, 70, 76));
}

static void drawHUD(GameState& g, HDC dc, int w, int h, float fps) {
    const Player& p = g.player;

    // 心
    for (int i = 0; i < 10; i++) {
        bool full = p.health >= (i + 1) * 2;
        bool half = !full && p.health == (i + 1) * 2 - 1;
        drawHeart(dc, 16 + i * 18, 14, full, half);
    }
    // 饥饿
    for (int i = 0; i < 10; i++) {
        bool full = p.hunger >= (i + 1) * 2;
        bool half = !full && p.hunger == (i + 1) * 2 - 1;
        drawDrumstick(dc, 16 + i * 18, 36, full, half);
    }
    // 氧气泡
    if (p.breath < p.maxBreath) {
        int bubbles = (int)(p.breath / p.maxBreath * 10.0f + 0.5f);
        for (int i = 0; i < bubbles; i++)
            fillEllipse(dc, 16 + i * 14, 58, 16 + i * 14 + 10, 58 + 10, rgb(96, 176, 240));
    }

    // 快捷栏
    int slotS = 42, gap = 3;
    int totalW = HOTBAR * slotS + (HOTBAR - 1) * gap;
    int x0 = (w - totalW) / 2, y0 = h - 58;
    for (int i = 0; i < HOTBAR; i++) {
        int x = x0 + i * (slotS + gap);
        bool sel = (i == g.selectedSlot);
        fillR(dc, x, y0, slotS, slotS, rgb(26, 26, 32));
        strokeR(dc, x, y0, slotS, slotS, sel ? rgb(240, 240, 245) : rgb(88, 88, 98), sel ? 3 : 1);
        const Slot& s = g.inv[i];
        if (!s.empty()) {
            drawIconAt(dc, x + 9, y0 + 9, 24, s.itemId);
            if (s.count > 1) {
                char buf[16];
                snprintf(buf, sizeof(buf), "%d", s.count);
                textShadow(dc, x, y0 + slotS - 18, slotS, buf, rgb(255, 255, 255), g_fontTiny, DT_RIGHT);
            }
            // 耐久条
            if (s.dur >= 0 && s.itemId >= B_COUNT && g_items[s.itemId].durability > 0) {
                int maxD = g_items[s.itemId].durability;
                float f = clampf((float)s.dur / maxD, 0, 1);
                Color bc = mixColor(rgb(220, 60, 50), rgb(80, 210, 70), f);
                fillR(dc, x + 4, y0 + slotS - 6, (int)((slotS - 8) * f), 3, bc);
            }
        }
    }

    // 选中物品名字
    if (g_lastSel != g.selectedSlot) {
        g_lastSel = g.selectedSlot;
        g_selNameT = 2.0f;
    }
    if (g_selNameT > 0) {
        g_selNameT -= 0.016f;
        int held = g.heldItem();
        if (held > 0) {
            std::string nm = getItemDef(held).name;
            textShadow(dc, 0, y0 - 30, w, nm, rgb(255, 240, 160), g_fontMed);
        }
    }

    // 准星
    int cx = w / 2, cy = h / 2;
    fillR(dc, cx - 8, cy - 1, 16, 2, rgb(20, 20, 20));
    fillR(dc, cx - 1, cy - 8, 2, 16, rgb(20, 20, 20));
    fillR(dc, cx - 7, cy - 1, 14, 1, rgb(240, 240, 240));
    fillR(dc, cx - 1, cy - 7, 1, 14, rgb(240, 240, 240));

    // 消息提示
    if (g.messageT > 0 && !g.message.empty()) {
        float a = clampf(g.messageT / 0.5f, 0, 1);
        (void)a;
        textShadow(dc, 0, 76, w, g.message, rgb(255, 250, 220), g_fontMed);
    }

    // 维度指示（下界）：顶部居中
    if (g.dimension == 1) {
        textShadow(dc, 0, 12, w, "下 界", rgb(255, 116, 72), g_fontMed);
    }

    // 夜视指示（作弊）：右上角常亮提示
    if (g.nightVision) {
        textShadow(dc, w - 130, 10, 120, "夜视 [N]", rgb(150, 215, 255), g_fontMed);
    }

    // 调试信息
    if (g.debug) {
        int dy = 14;
        auto line = [&](const std::string& s) {
            textLeftShadow(dc, w - 320, dy, s, rgb(220, 240, 200), g_fontSmall);
            dy += 18;
        };
        char buf[128];
        snprintf(buf, sizeof(buf), "FPS: %.0f", fps);
        line(buf);
        snprintf(buf, sizeof(buf), "XYZ: %.1f / %.1f", p.x, p.y);
        line(buf);
        snprintf(buf, sizeof(buf), "亮度: %d  日照: %.2f", g.lightAt(p.x, p.y - 1), g.daylight());
        line(buf);
        int hours = (int)((6.0f + g.dayTime * 24.0f));
        int mins = (int)((g.dayTime * 24.0f * 60.0f)) % 60;
        hours %= 24;
        snprintf(buf, sizeof(buf), "第%d天 %02d:%02d", g.dayCount, hours, mins);
        line(buf);
        snprintf(buf, sizeof(buf), "实体: 掉落%d 生物%d 粒子%d", (int)g.drops.size(), (int)g.mobs.size(), (int)g.particles.size());
        line(buf);
        snprintf(buf, sizeof(buf), "流体队列: %d/%d", (int)(g.curW().qWater.size() - g.curW().qWaterHead), (int)g.curW().qLava.size());
        line(buf);
        snprintf(buf, sizeof(buf), "维度: %s", g.dimension == 1 ? "下界" : "主世界");
        line(buf);
        snprintf(buf, sizeof(buf), "种子: %u  方块: (%d,%d)", g.seed, (int)p.x, (int)p.y);
        line(buf);
    }

    // 受伤红框
    if (p.hurtFlash > 0) {
        float a = clampf(p.hurtFlash / 0.45f, 0, 1);
        int t = (int)(6 + a * 10);
        Color vc = rgb(160, 20, 20);
        for (int i = 0; i < 3; i++) {
            int tt = t - i * 3;
            if (tt <= 0) break;
            strokeR(dc, i * 4, i * 4, w - i * 8, h - i * 8, vc, tt);
        }
    }
}

// ================= 面板 =================
static void drawSlot(HDC dc, const Rect& r, const Slot& s, bool highlight = false) {
    fillR(dc, r.x, r.y, r.w, r.h, highlight ? rgb(86, 92, 106) : rgb(52, 52, 60));
    // 立体边
    fillR(dc, r.x, r.y, r.w, 2, rgb(30, 30, 36));
    fillR(dc, r.x, r.y, 2, r.h, rgb(30, 30, 36));
    fillR(dc, r.x + r.w - 2, r.y, 2, r.h, rgb(84, 84, 94));
    fillR(dc, r.x, r.y + r.h - 2, r.w, 2, rgb(84, 84, 94));
    if (!s.empty()) {
        int isz = 26;
        drawIconAt(dc, r.x + (r.w - isz) / 2, r.y + (r.h - isz) / 2, isz, s.itemId);
        if (s.count > 1) {
            char buf[16];
            snprintf(buf, sizeof(buf), "%d", s.count);
            textShadow(dc, r.x, r.y + r.h - 17, r.w, buf, rgb(255, 255, 255), g_fontTiny, DT_RIGHT);
        }
    }
}

static void drawPanelBg(HDC dc, const Rect& p, const std::string& title) {
    fillR(dc, p.x - 4, p.y - 4, p.w + 8, p.h + 8, rgb(12, 12, 16));
    fillR(dc, p.x, p.y, p.w, p.h, rgb(34, 34, 42));
    strokeR(dc, p.x, p.y, p.w, p.h, rgb(96, 96, 110), 2);
    if (!title.empty())
        textShadow(dc, p.x, p.y + 8, p.w, title, rgb(240, 240, 245), g_fontBig);
}

static void drawInventoryPanel(GameState& g, HDC dc, int w, int h) {
    int pw = 540, ph = 236;
    int px = (w - pw) / 2, py = (h - ph) / 2;
    Rect panel{px, py, pw, ph};
    drawPanelBg(dc, panel, "背包");

    // 36 格（9x4）
    int slotS = 34, gap = 2;
    int gx = px + 16, gy = py + 44;
    for (int i = 0; i < 36; i++) {
        int col = i % 9, row = i / 9;
        Rect r{gx + col * (slotS + gap), gy + row * (slotS + gap), slotS, slotS};
        drawSlot(dc, r, g.inv[i]);
        g_slotRects.push_back({Container::INV, i, r});
    }

    // 2x2 合成
    int cgx = px + 372, cgy = py + 66;
    text(dc, cgx - 10, py + 44, 120, "合成", rgb(200, 200, 210), g_fontSmall, DT_LEFT);
    for (int i = 0; i < 4; i++) {
        Rect r{cgx + (i % 2) * (slotS + gap), cgy + (i / 2) * (slotS + gap), slotS, slotS};
        drawSlot(dc, r, g.craftGrid[i]);
        g_slotRects.push_back({Container::CRAFT_GRID, i, r});
    }
    // 箭头
    text(dc, cgx + 78, cgy + 24, 30, "→", rgb(200, 200, 210), g_fontBig);
    Rect outR{cgx + 112, cgy + 18, slotS + 6, slotS + 6};
    drawSlot(dc, outR, {g.craftOutItem, g.craftOutCount, -1}, g.craftOutItem > 0);
    g_slotRects.push_back({Container::CRAFT_OUT, 0, outR});
}

static void drawCraft3Panel(GameState& g, HDC dc, int w, int h) {
    int pw = 560, ph = 236;
    int px = (w - pw) / 2, py = (h - ph) / 2;
    Rect panel{px, py, pw, ph};
    drawPanelBg(dc, panel, "工作台合成");

    // 36 格背包（9x4，含快捷栏），把物品放进右侧 3x3 合成格
    int slotS = 34, gap = 2;
    int gx = px + 16, gy = py + 44;
    for (int i = 0; i < 36; i++) {
        int col = i % 9, row = i / 9;
        Rect r{gx + col * (slotS + gap), gy + row * (slotS + gap), slotS, slotS};
        drawSlot(dc, r, g.inv[i]);
        g_slotRects.push_back({Container::INV, i, r});
    }

    // 3x3 合成格
    int cgx = px + 356, cgy = py + 62;
    text(dc, cgx - 10, py + 44, 120, "合成", rgb(200, 200, 210), g_fontSmall, DT_LEFT);
    for (int i = 0; i < 9; i++) {
        Rect r{cgx + (i % 3) * (slotS + gap), cgy + (i / 3) * (slotS + gap), slotS, slotS};
        drawSlot(dc, r, g.craftGrid[i]);
        g_slotRects.push_back({Container::CRAFT_GRID, i, r});
    }
    // 箭头与输出格
    text(dc, cgx + 114, cgy + 40, 30, "→", rgb(200, 200, 210), g_fontBig);
    Rect outR{cgx + 148, cgy + 32, slotS + 8, slotS + 8};
    drawSlot(dc, outR, {g.craftOutItem, g.craftOutCount, -1}, g.craftOutItem > 0);
    g_slotRects.push_back({Container::CRAFT_OUT, 0, outR});

    text(dc, px, py + ph - 30, pw, "左键拿起/放下 · 右键分一半 · 点击输出格拿成品 · ESC 关闭", rgb(150, 150, 160), g_fontSmall);
}

static void drawFurnacePanel(GameState& g, HDC dc, int w, int h) {
    int pw = 380, ph = 352;
    int px = (w - pw) / 2, py = (h - ph) / 2;
    Rect panel{px, py, pw, ph};
    drawPanelBg(dc, panel, "熔炉");
    if (g.openFurnace < 0 || g.openFurnace >= (int)g.furnaces.size()) return;
    const FurnaceRec& fr = g.furnaces[g.openFurnace];

    // ---- 熔炉区：输入（上） 燃料（下） 输出（右）---
    int slotS = 34, gap = 2;
    Rect inR{px + 105, py + 52, 36, 36};
    Rect fuelR{px + 105, py + 120, 36, 36};
    Rect outR{px + 229, py + 84, 46, 46};
    drawSlot(dc, inR, fr.in);
    drawSlot(dc, fuelR, fr.fuel);
    drawSlot(dc, outR, fr.out, !fr.out.empty());
    g_slotRects.push_back({Container::F_IN, 0, inR});
    g_slotRects.push_back({Container::F_FUEL, 0, fuelR});
    g_slotRects.push_back({Container::F_OUT, 0, outR});

    // 火焰（剩余燃料，从燃料格上方升起）
    float burnF = (fr.burnTotal > 0) ? clampf(fr.burnLeft / fr.burnTotal, 0, 1) : 0;
    int flameH = (int)(burnF * 26);
    if (flameH > 0) {
        fillR(dc, px + 115, py + 118 - flameH, 16, flameH, rgb(255, 140, 30));
        if (flameH > 8) fillR(dc, px + 118, py + 118 - flameH, 10, flameH / 2, rgb(255, 220, 90));
    }

    // 烧炼进度箭头 + 状怶
    int cookW = (int)(fr.cook * 52);
    fillR(dc, px + 161, py + 99, 52, 8, rgb(70, 70, 80));
    fillR(dc, px + 161, py + 99, cookW, 8, rgb(240, 240, 245));
    text(dc, px + 161, py + 76, 52, fr.burnLeft > 0 ? "燃烧中" : "未点燃",
         rgb(160, 160, 170), g_fontTiny);

    // ---- 玩家背包（36 格，9x4，含快捷栏）----
    int gx = px + (pw - (9 * slotS + 8 * gap)) / 2, gy = py + 176;
    for (int i = 0; i < 36; i++) {
        int col = i % 9, row = i / 9;
        Rect r{gx + col * (slotS + gap), gy + row * (slotS + gap), slotS, slotS};
        drawSlot(dc, r, g.inv[i]);
        g_slotRects.push_back({Container::INV, i, r});
    }

    text(dc, px, py + ph - 24, pw, "左键拿起/放下 · 右键分一半 · ESC 关闭", rgb(150, 150, 160), g_fontSmall);
}

static void drawChestPanel(GameState& g, HDC dc, int w, int h) {
    int pw = 380, ph = 368;
    int px = (w - pw) / 2, py = (h - ph) / 2;
    Rect panel{px, py, pw, ph};
    drawPanelBg(dc, panel, "箱子");

    int slotS = 34, gap = 2;
    int gx = px + (pw - (9 * slotS + 8 * gap)) / 2;

    // ---- 箱子 27 格（9x3）---
    auto it = g.curW().chests.find((uint32_t)g.chestKey);
    int gy = py + 50;
    for (int i = 0; i < 27; i++) {
        Rect r{gx + (i % 9) * (slotS + gap), gy + (i / 9) * (slotS + gap), slotS, slotS};
        Slot s;
        if (it != g.curW().chests.end() && i < (int)it->second.size()) s = it->second[i];
        drawSlot(dc, r, s);
        g_slotRects.push_back({Container::CHEST_SLOT, i, r});
    }

    // ---- 玩家背包（36 格，9x4，含快捷栏）----
    int gy2 = py + 180;
    for (int i = 0; i < 36; i++) {
        int col = i % 9, row = i / 9;
        Rect r{gx + col * (slotS + gap), gy2 + row * (slotS + gap), slotS, slotS};
        drawSlot(dc, r, g.inv[i]);
        g_slotRects.push_back({Container::INV, i, r});
    }

    text(dc, px, py + ph - 24, pw, "左键拿起/放下 · 右键分一半 · ESC 关闭", rgb(150, 150, 160), g_fontSmall);
}

// ================= 菜单 =================
static bool drawButton(HDC dc, int x, int y, int w, int h, const std::string& label,
                       const std::string& id, Color base = rgb(72, 78, 92)) {
    bool hov = G && G->mouseX >= x && G->mouseX < x + w && G->mouseY >= y && G->mouseY < y + h;
    fillR(dc, x, y, w, h, hov ? rgb(100, 108, 128) : base);
    strokeR(dc, x, y, w, h, hov ? rgb(190, 200, 220) : rgb(40, 44, 54), 2);
    textShadow(dc, x, y + (h - 26) / 2, w, label, rgb(240, 242, 248), g_fontMed);
    g_buttons.push_back({{x, y, w, h}, id});
    return hov;
}

static void drawMenuScreen(GameState& g, HDC dc, int w, int h) {
    // 背景用天空渐变
    drawSky(g, dc);

    // 半透明遮罩效果：用点阵模拟（GDI 无 alpha）
    for (int y = 0; y < h; y += 3)
        fillR(dc, 0, y, w, 1, rgb(10, 12, 24));

    textShadow(dc, 0, h / 5 - 30, w, "方块世界", rgb(255, 250, 230), g_fontTitle);
    textShadow(dc, 0, h / 5 + 40, w, "MiniWorld · 离线像素沙盒 v1.0", rgb(190, 200, 220), g_fontMed);

    int bw = 280, bh = 46, bx = (w - bw) / 2;
    int by = h / 2 + 10;
    drawButton(dc, bx, by, bw, bh, "新的世界", "menu_new");
    drawButton(dc, bx, by + 60, bw, bh, "读取世界", "menu_load");
    drawButton(dc, bx, by + 120, bw, bh, "操作帮助", "menu_help");
    drawButton(dc, bx, by + 180, bw, bh, "退 出 游 戏", "menu_quit", rgb(92, 72, 72));

    // 种子输入
    int sx = bx + bw + 24, sy = by + 6;
    textLeftShadow(dc, sx, sy + 8, "种子:", rgb(220, 226, 240), g_fontMed);
    Rect seedBox{sx + 56, sy, 210, 34};
    fillR(dc, seedBox.x, seedBox.y, seedBox.w, seedBox.h, rgb(24, 26, 34));
    strokeR(dc, seedBox.x, seedBox.y, seedBox.w, seedBox.h,
            g_seedFocus ? rgb(240, 220, 120) : rgb(90, 96, 110), 2);
    std::string seedText = g.seedInput.empty() ? "（留空则随机）" : g.seedInput;
    Color seedC = g.seedInput.empty() ? rgb(120, 126, 140) : rgb(230, 234, 244);
    text(dc, seedBox.x + 8, seedBox.y + 6, seedBox.w - 16, seedText, seedC, g_fontSmall, DT_LEFT);
    if (g_seedFocus && ((int)(g.gameTimeSec * 2) % 2 == 0))
        fillR(dc, seedBox.x + 10 + (int)seedText.size() * 8, seedBox.y + 8, 2, 18, rgb(240, 240, 245));
    g_buttons.push_back({seedBox, "seed_box"});
    drawButton(dc, sx + 56, sy + 44, 210, 34, "随机种子", "seed_random", rgb(72, 92, 78));

    textShadow(dc, 0, h - 40, w, "参考：TNT.cpp / Dungeons2 · 纯 C++ Win32/GDI 离线制作", rgb(140, 146, 160), g_fontSmall);
}

static void drawHelpPanel(GameState& g, HDC dc, int w, int h) {
    int pw = 640, ph = 668;
    int px = (w - pw) / 2, py = (h - ph) / 2;
    fillR(dc, px - 4, py - 4, pw + 8, ph + 8, rgb(12, 12, 16));
    fillR(dc, px, py, pw, ph, rgb(30, 32, 40));
    strokeR(dc, px, py, pw, ph, rgb(96, 96, 110), 2);
    textShadow(dc, px, py + 12, pw, "操作帮助", rgb(250, 250, 250), g_fontBig);

    const char* lines[] = {
        "移动：A / D 左右移动       跳跃：空格        疾跑：Ctrl        潜行：Shift",
        "挖掘方块：按住鼠标左键        攻击生物：鼠标左键        放置 / 使用：鼠标右键",
        "切换快捷栏：数字键 1-9 或滚轮        丢弃物品：Q（Ctrl+Q 丢弃整组）",
        "背包：E        合成：靠近工作台按 C 或右键工作台        熔炉 / 箱子：右键打开",
        "火把 / 食物等：选中后右键使用        打火石：右键点燃 TNT",
        "创造模式：K 切换（无限方块、instant 破坏、飞行）",
        "作弊·夜视：N 切换（黑暗处强制照亮，便于洞穴视物）",
        "飞行（创造模式）：双击空格开启，空格上升 / Shift 下降",
        "调试信息：F3        快速保存：F2        暂停菜单：ESC        本帮助：F1",
        "",
        "生存要点：白天收集木头 → 工作台 → 工具；下矿小心僵尸和苦力怕；",
        "苦力怕靠近会嘶嘶作响然后爆炸，TNT 可以连锁引爆）",
        "钻石在深处（Y 高处），找到地牢有宝箱和刷怪笼；村民会送你小礼物。",
        "",
        "下界：用打火石点燃黑曜石框（内空至少 2x3）开启传送门；点燃后两侧自动开门，走入即可穿越。",
        "下界没有昼夜、光线恒定；留意岩浆与烈焰人/恶魂的火球，荧石可照明。",
    };
    int y = py + 64;
    for (const char* l : lines) {
        textLeftShadow(dc, px + 28, y, l, rgb(214, 220, 232), g_fontSmall);
        y += 34;
    }
    drawButton(dc, px + pw / 2 - 70, py + ph - 56, 140, 40, "关闭", "help_close");
}

static void drawPausePanel(GameState& g, HDC dc, int w, int h) {
    fillR(dc, 0, 0, w, h, rgb(8, 9, 14));
    textShadow(dc, 0, h / 4, w, "游戏暂停", rgb(245, 245, 250), g_fontTitle);
    int bw = 300, bh = 46, bx = (w - bw) / 2;
    int by = h / 2 - 40;
    drawButton(dc, bx, by, bw, bh, "继续游戏", "pause_resume");
    drawButton(dc, bx, by + 58, bw, bh, "保存世界", "pause_save");
    drawButton(dc, bx, by + 116, bw, bh, "读取世界", "pause_load");
    std::string cre = g.player.creative ? "切换为生存模式" : "切换为创造模式";
    drawButton(dc, bx, by + 174, bw, bh, cre.c_str(), "pause_creative");
    drawButton(dc, bx, by + 232, bw, bh, "操作帮助", "pause_help");
    drawButton(dc, bx, by + 290, bw, bh, "保存并回到主菜单", "pause_menu", rgb(92, 72, 72));
}

static void drawSlotListPanel(GameState& g, HDC dc, int w, int h, bool forLoad) {
    int pw = 560, ph = 420;
    int px = (w - pw) / 2, py = (h - ph) / 2;
    fillR(dc, px - 4, py - 4, pw + 8, ph + 8, rgb(12, 12, 16));
    fillR(dc, px, py, pw, ph, rgb(30, 32, 40));
    strokeR(dc, px, py, pw, ph, rgb(96, 96, 110), 2);
    textShadow(dc, px, py + 12, pw, forLoad ? "读取世界" : "保存世界", rgb(250, 250, 250), g_fontBig);

    int y = py + 60;
    for (int i = 0; i < 6; i++) {
        std::string label = "槽位 " + std::to_string(i + 1) + (i == 5 ? "（自动）" : "") + "：" + g.slotInfo(i);
        Color base = (i == g.saveSlot) ? rgb(78, 92, 78) : rgb(72, 78, 92);
        drawButton(dc, px + 24, y, pw - 48, 44, label,
                   (forLoad ? "load_slot:" : "save_slot:") + std::to_string(i), base);
        y += 54;
    }
    drawButton(dc, px + pw / 2 - 70, py + ph - 54, 140, 40, "返回", forLoad ? "load_back" : "save_back");
}

static void drawDeathScreen(GameState& g, HDC dc, int w, int h) {
    fillR(dc, 0, 0, w, h, rgb(30, 6, 8));
    textShadow(dc, 0, h / 3, w, "你死了！", rgb(240, 60, 50), g_fontTitle);
    if (!g.message.empty())
        textShadow(dc, 0, h / 3 + 80, w, g.message, rgb(230, 200, 190), g_fontMed);
    char buf[128];
    snprintf(buf, sizeof(buf), "存活了%d 天· 击杀了%d 只生物", g.dayCount, g.player.kills);
    textShadow(dc, 0, h / 3 + 120, w, buf, rgb(200, 180, 170), g_fontMed);
    drawButton(dc, w / 2 - 120, h / 2 + 90, 240, 50, "重生", "death_respawn");
}

// ================= 主绘制=================
void render::draw(GameState& g, float fps) {
    G = &g;
    g.screenW = g_bw;
    g.screenH = g_bh;
    if (!g_memDC || g_bw <= 0 || g_bh <= 0) return;
    HDC dc = g_memDC;
    int w = g_bw, h = g_bh;
    auto present = [&]() {
        HDC wndDC = GetDC(g_hwnd);
        BitBlt(wndDC, 0, 0, w, h, g_memDC, 0, 0, SRCCOPY);
        ReleaseDC(g_hwnd, wndDC);
    };

    g_buttons.clear();
    g_slotRects.clear();

    if (g.screen == Screen::MENU) {
        drawMenuScreen(g, dc, w, h);
        // 菜单上也可以打开帮助/读取面板
        switch (g.panel) {
            case Panel::HELP: drawHelpPanel(g, dc, w, h); break;
            case Panel::SAVE_LIST: drawSlotListPanel(g, dc, w, h, false); break;
            case Panel::LOAD_LIST: drawSlotListPanel(g, dc, w, h, true); break;
            default: break;
        }
        present();
        return;
    }

    // ---------- 相机 ----------
    float viewW = w / (float)BS, viewH = h / (float)BS;
    float camXf = clampf(g.player.x - viewW * 0.5f, 0, WORLD_W - viewW);
    float camYf = clampf(g.player.y - 0.9f - viewH * 0.5f, 0, WORLD_H - viewH);
    g.camX = camXf;
    g.camY = camYf;
    int camXpx = (int)(camXf * BS) - (int)g.shakeX;
    int camYpx = (int)(camYf * BS) - (int)g.shakeY;

    // ---------- 天空 ----------
    drawSky(g, dc);

    // ---------- 世界 ----------
    float dayF = g.daylight();
    int x0 = (int)std::floorf(camXf) - 1, x1 = x0 + (int)viewW + 3;
    int y0 = (int)std::floorf(camYf) - 1, y1 = y0 + (int)viewH + 3;
    x0 = clampi(x0, 0, WORLD_W - 1); x1 = clampi(x1, 0, WORLD_W - 1);
    y0 = clampi(y0, 0, WORLD_H - 1); y1 = clampi(y1, 0, WORLD_H - 1);

    bool waterFrame = ((int)(g.gameTimeSec * 4) % 2) == 0;

    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            int b = g.curW().get(x, y);
            int px = x * BS - camXpx, py = y * BS - camYpx;

            if (b == B_AIR) {
                if (g.dimension == 1) {
                    // 下界空气：暗红底色，亮度取 max(方块光, 下界环境光)
                    int blk = g.curW().blkAt(x, y);
                    Color cc = g.nightVision
                        ? scaleColor(rgb(58, 18, 14), 2.0f)
                        : scaleColor(rgb(58, 18, 14), 0.55f + std::max(blk, NETHER_AMBIENT) / 15.0f * 0.7f);
                    fillR(dc, px, py, BS, BS, cc);
                } else if (!g.curW().skyExposed(x, y)) {
                    // 洞穴/室内底色：土壁式纹理（光照感知 + 覆盖阴影 + 斑点），
                    // 旧实现只看方块光，白天地表洞口内部会呈纯黑，像挖坏的颜色
                    bool covered = y > 0 && g_blocks[g.curW().get(x, y - 1)].opaque;
                    fillInteriorBg(dc, px, py, x, y, g.curW().lightAtForRender(x, y),
                                   dayF, g.nightVision, covered);
                }
                continue;
            }

            if (g_blocks[b].opaque) {
                int packed = g.curW().lightAtForRender(x, y);
                int sky = packed >> 8, blk = packed & 255;
                int lvl = (int)(sky * dayF);
                if (blk > lvl) lvl = blk;
                lvl = clampi(lvl, 0, 15);
                if (g.nightVision) lvl = 15; // 夜视：强制满亮度
                Tex* t = &g_blockTex[b];
                HDC src = t->dc;
                if (b == B_FURNACE && (g.curW().getMeta(x, y) & 1) && t->dc2) src = t->dc2;
                if (t->hasAlpha)
                    blendRect(dc, px, py, BS, BS, src, lvl * BS, 0, BS, BS);
                else
                    BitBlt(dc, px, py, BS, BS, src, lvl * BS, 0, SRCCOPY);
            } else if (b == B_WATER || b == B_LAVA) {
                int packed = g.curW().lightAtForRender(x, y);
                int sky = packed >> 8, blk = packed & 255;
                int lvl = (int)(sky * dayF);
                if (blk > lvl) lvl = blk;
                lvl = clampi(lvl, 0, 15);
                if (g.nightVision) lvl = 15; // 夜视：强制满亮度
                Tex* t = &g_blockTex[b];
                HDC src = waterFrame ? t->dc : (t->dc2 ? t->dc2 : t->dc);
                if (t->hasAlpha)
                    blendRect(dc, px, py, BS, BS, src, lvl * BS, 0, BS, BS);
                else
                    BitBlt(dc, px, py, BS, BS, src, lvl * BS, 0, SRCCOPY);
            } else {
                // 非不透明：火把/玻璃/仙人掌（仙人掌不透明）
                if (g.dimension == 1) {
                    int blk = g.curW().blkAt(x, y);
                    Color cc = g.nightVision
                        ? scaleColor(rgb(58, 18, 14), 2.0f)
                        : scaleColor(rgb(58, 18, 14), 0.55f + std::max(blk, NETHER_AMBIENT) / 15.0f * 0.7f);
                    fillR(dc, px, py, BS, BS, cc);
                } else if (!g.curW().skyExposed(x, y)) {
                    bool covered = y > 0 && g_blocks[g.curW().get(x, y - 1)].opaque;
                    fillInteriorBg(dc, px, py, x, y, g.curW().lightAtForRender(x, y),
                                   dayF, g.nightVision, covered);
                }
                int packedN = g.curW().lightAtForRender(x, y);
                int lvlN = clampi((int)((packedN >> 8) * dayF), 0, 15);
                if ((packedN & 255) > lvlN) lvlN = packedN & 255;
                if (g.nightVision) lvlN = 15; // 夜视
                if (b == B_TORCH) drawTorchSprite(dc, px, py, g.gameTimeSec);
                else if (b == B_FLOWER_R || b == B_FLOWER_Y) {
                    Tex* t = &g_blockTex[b];
                    if (t->atlas && t->hasAlpha)
                        blendRect(dc, px, py, BS, BS, t->dc, lvlN * BS, 0, BS, BS);
                    else
                        drawFlowerSprite(dc, px, py, b == B_FLOWER_R);
                }
                else {
                    // 玻璃等：画纹理
                    Tex* t = &g_blockTex[b];
                    if (t->atlas) {
                        if (t->hasAlpha)
                            blendRect(dc, px, py, BS, BS, t->dc, lvlN * BS, 0, BS, BS);
                        else
                            BitBlt(dc, px, py, BS, BS, t->dc, lvlN * BS, 0, SRCCOPY);
                    }
                }
            }
        }
    }

    // ---------- 挖掘裂纹与选中框----------
    {
        int bx, by;
        if (g.targetBlockAt(bx, by)) {
            int px = bx * BS - camXpx, py = by * BS - camYpx;
            int b = g.curW().get(bx, by);
            if (g_blocks[b].hardness >= 0) {
                if (bx == g.p_mineX && by == g.p_mineY && g.p_mineProgress > 0)
                    drawCracks(dc, px, py, bx, by, g.p_mineProgress);
                strokeR(dc, px, py, BS, BS, rgb(250, 250, 250), 2);
            }
        }
    }

    // ---------- 掉落物----------
    for (const auto& d : g.drops) {
        if (!d.active) continue;
        int px = (int)(d.x * BS) - camXpx;
        int py = (int)(d.y * BS) - camYpx + (int)(std::sin(d.age * 4.0f) * 2.5f);
        drawIconAt(dc, px - 8, py - 8, 16, d.itemId);
    }

    // ---------- 下落方块 ----------
    for (const auto& f : g.fallings) {
        if (!f.active) continue;
        int px = (int)f.x * BS - camXpx;
        int py = (int)f.y * BS - camYpx;
        int packed = g.curW().lightAtForRender((int)f.x, (int)f.y);
        int lvl = clampi((int)((packed >> 8) * dayF), 0, 15);
        BitBlt(dc, px, py, BS, BS, g_blockTex[f.blockId].dc, lvl * BS, 0, SRCCOPY);
    }

    // ---------- TNT ----------
    for (const auto& t : g.tnts) {
        if (!t.active) continue;
        int px = (int)(t.x * BS) - camXpx - BS / 2;
        int py = (int)(t.y * BS) - camYpx - BS + (int)(0.1f * BS);
        bool flash = ((int)(t.fuse * 9) % 2) == 0;
        BitBlt(dc, px, py, BS, BS, g_blockTex[B_TNT].dc, (flash ? 15 : 10) * BS, 0, SRCCOPY);
        if (flash) {
            // 白色闪烁覆盖（小一点）
            fillR(dc, px + 4, py + 4, BS - 8, BS - 8, rgb(255, 255, 255));
        }
    }

    // ---------- 生物 ----------
    for (const auto& m : g.mobs) {
        if (!m.active) continue;
        int px = (int)(m.x * BS) - camXpx;
        int py = (int)(m.y * BS) - camYpx;
        if (px < -80 || px > w + 80 || py < -120 || py > h + 120) continue;
        drawMobSprite(dc, m, px, py, dayF);
    }

    // ---------- 火焰弹（烈焰人/恶魂） ----------
    for (const auto& fb : g.fireballs) {
        if (!fb.active) continue;
        int px = (int)(fb.x * BS) - camXpx;
        int py = (int)(fb.y * BS) - camYpx;
        if (px < -40 || px > w + 40 || py < -40 || py > h + 40) continue;
        int r = (fb.size == 1) ? 7 : 4;   // 恶魂大 / 烈焰人小
        int pulse = (int)(std::sin(fb.age * 18.0f) * 1.5f);
        fillEllipse(dc, px - r - pulse, py - r - pulse, px + r + pulse, py + r + pulse, rgb(255, 110, 18));
        fillEllipse(dc, px - r / 2, py - r / 2, px + r / 2, py + r / 2, rgb(255, 224, 90));
    }

    // ---------- 玩家 ----------
    {
        int px = (int)(g.player.x * BS) - camXpx;
        int py = (int)(g.player.y * BS) - camYpx;
        drawPlayerSprite(dc, g, px, py);
    }

    // ---------- 粒子 ----------
    for (const auto& p : g.particles) {
        if (!p.active) continue;
        int px = (int)(p.x * BS) - camXpx;
        int py = (int)(p.y * BS) - camYpx;
        float lf = clampf(p.life / p.maxLife, 0, 1);
        Color c = scaleColor(p.color, 0.4f + lf * 0.6f);
        int s = std::max(1, (int)(p.size * (0.5f + lf * 0.5f)));
        fillR(dc, px, py, s, s, c);
    }

    // ---------- 水下滤镜 ----------
    if (g.player.headInWater) {
        for (int y = 0; y < h; y += 4)
            fillR(dc, 0, y, w, 2, rgb(20, 50, 120));
    }

    // ---------- HUD ----------
    if (g.panel == Panel::NONE || g.panel == Panel::INVENTORY || g.panel == Panel::CRAFT3 ||
        g.panel == Panel::FURNACE || g.panel == Panel::CHEST)
        drawHUD(g, dc, w, h, fps);

    // ---------- 面板 ----------
    switch (g.panel) {
        case Panel::INVENTORY: drawInventoryPanel(g, dc, w, h); break;
        case Panel::CRAFT3: drawCraft3Panel(g, dc, w, h); break;
        case Panel::FURNACE: drawFurnacePanel(g, dc, w, h); break;
        case Panel::CHEST: drawChestPanel(g, dc, w, h); break;
        case Panel::HELP: drawHelpPanel(g, dc, w, h); break;
        case Panel::PAUSE: drawPausePanel(g, dc, w, h); break;
        case Panel::SAVE_LIST: drawSlotListPanel(g, dc, w, h, false); break;
        case Panel::LOAD_LIST: drawSlotListPanel(g, dc, w, h, true); break;
        default: break;
    }

    // ---------- 死亡界面 ----------
    if (g.screen == Screen::DEAD)
        drawDeathScreen(g, dc, w, h);

    // ---------- 鼠标上的物品 ----------
    if (!g.cursorSlot.empty()) {
        drawIconAt(dc, g.mouseX - 12, g.mouseY - 12, 24, g.cursorSlot.itemId);
        if (g.cursorSlot.count > 1) {
            char buf[16];
            snprintf(buf, sizeof(buf), "%d", g.cursorSlot.count);
            textShadow(dc, g.mouseX - 12, g.mouseY + 12, 40, buf, rgb(255, 255, 255), g_fontTiny, DT_RIGHT);
        }
    }

    // ---------- 呈现 ----------
    present();
}

// ================= 输入路由 =================
bool render::handleMouseClick(GameState& g, int x, int y, bool right) {
    // 按钮命中
    for (const auto& b : g_buttons) {
        if (b.r.contains(x, y)) {
            const std::string& id = b.id;
            if (id == "menu_new") g.pendingAction = "new_world";
            else if (id == "menu_load") g.panel = Panel::LOAD_LIST;
            else if (id == "menu_help") g.panel = Panel::HELP;
            else if (id == "menu_quit") g.pendingAction = "quit";
            else if (id == "seed_random") {
                char buf[16];
                snprintf(buf, sizeof(buf), "%u", (unsigned)(rand() % 1000000));
                g.seedInput = buf;
            } else if (id == "seed_box") {
                g_seedFocus = true;
                return true;
            } else if (id == "help_close") g.panel = Panel::NONE;
            else if (id == "pause_resume") g.panel = Panel::NONE;
            else if (id == "pause_save") g.panel = Panel::SAVE_LIST;
            else if (id == "pause_load") g.panel = Panel::LOAD_LIST;
            else if (id == "pause_creative") {
                g.pendingAction = "toggle_creative";
            } else if (id == "pause_help") g.panel = Panel::HELP;
            else if (id == "pause_menu") g.pendingAction = "quit_to_menu";
            else if (id == "death_respawn") g.pendingAction = "respawn";
            else if (id == "save_back" || id == "load_back") g.panel = Panel::NONE;
            else if (id.rfind("save_slot:", 0) == 0) g.pendingAction = id;
            else if (id.rfind("load_slot:", 0) == 0) g.pendingAction = id;
            return true;
        }
    }
    // 主菜单：点击其他位置取消种子框焦点
    if (g.screen == Screen::MENU) {
        g_seedFocus = false;
        return true;
    }
    // 面板槽位
    if (g.panel == Panel::INVENTORY || g.panel == Panel::CRAFT3 ||
        g.panel == Panel::FURNACE || g.panel == Panel::CHEST) {
        for (const auto& sr : g_slotRects) {
            if (sr.r.contains(x, y)) {
                g.trySlotClick(sr.c, sr.index, right);
                return true;
            }
        }
        return true; // 面板打开时点击其他位置不挖掘
    }
    return false;
}

void render::handleWheel(GameState& g, int delta) {
    if (g.screen != Screen::PLAY || g.panel != Panel::NONE) return;
    int dir = delta > 0 ? -1 : 1;
    g.selectedSlot = (g.selectedSlot + dir + HOTBAR) % HOTBAR;
}

void render::handleChar(GameState& g, unsigned int ch) {
    if (!g_seedFocus) return;
    if (ch >= 32 && ch < 127 && g.seedInput.size() < 16)
        g.seedInput += (char)ch;
}

void render::handleBackspace(GameState& g) {
    if (!g_seedFocus) return;
    if (!g.seedInput.empty()) g.seedInput.pop_back();
}

bool render::seedFocused() { return g_seedFocus; }
