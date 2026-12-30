// verify_tex.cpp - 验证 textures/ 下所有贴图能被游戏加载路径正确解码
// 用法: verify_tex.exe（复刻 render.cpp 的 loadTex 路径：png_load_file + png_downsample_box）
#include "../src/png.h"
#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>

static std::wstring gameFile(const std::string& rel) {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(NULL, buf, MAX_PATH);
    std::wstring p(buf);
    size_t sl = p.find_last_of(L"\\/");
    if (sl != std::wstring::npos) p = p.substr(0, sl); // exe 目录（无尾部分隔符）
    // verify_tex.exe 在 tools 子目录，贴图在上级 Game 的 textures 目录
    size_t sl2 = p.find_last_of(L"\\/");
    std::wstring leaf = (sl2 != std::wstring::npos) ? p.substr(sl2 + 1) : p;
    if (leaf == L"tools" && sl2 != std::wstring::npos) p = p.substr(0, sl2);
    return p + L"\\textures\\" + std::wstring(rel.begin(), rel.end());
}

static int check(const std::string& rel, int expectW, int expectH) {
    std::vector<uint32_t> src;
    int w = 0, h = 0;
    if (!png_load_file(gameFile(rel), src, w, h)) { printf("FAIL load  %s\n", rel.c_str()); return 1; }
    std::vector<uint32_t> out;
    png_downsample_box(src, w, h, expectW, expectH, out);
    if ((int)out.size() != expectW * expectH) { printf("FAIL size  %s\n", rel.c_str()); return 1; }
    long long vis = 0, opaque = 0, semi = 0;
    for (uint32_t v : out) {
        int a = (v >> 24) & 255;
        if (a > 8) vis++;
        if (a == 255) opaque++;
        else if (a > 8) semi++;
    }
    if (vis == 0) { printf("WARN empty %s (%dx%d src) 0 visible px\n", rel.c_str(), w, h); return 1; }
    printf("ok %-28s src=%dx%d vis=%lld opaque=%lld semi=%lld\n", rel.c_str(), w, h, vis, opaque, semi);
    return 0;
}

int main() {
    static const char* blocks[] = {
        "dirt", "grass", "stone", "cobble", "sand", "sandstone",
        "log", "leaves", "planks", "water", "lava",
        "coal_ore", "iron_ore", "gold_ore", "diamond_ore", "bedrock",
        "tnt", "craft", "furnace", "furnace_on", "glass",
        "brick", "mossy", "chest", "snow", "ice", "cactus", "spawner",
        "flower_r", "flower_y", "gravel"
    };
    static const char* items[] = {
        "stick", "coal", "iron_ingot", "gold_ingot", "diamond",
        "gunpowder", "flint", "flint_steel",
        "apple", "raw_beef", "cooked_beef", "rotten_flesh",
        "w_pick", "w_axe", "w_shovel", "w_sword",
        "s_pick", "s_axe", "s_shovel", "s_sword",
        "i_pick", "i_axe", "i_shovel", "i_sword",
        "d_pick", "d_axe", "d_shovel", "d_sword"
    };
    static const char* icons[] = { "heart_full", "heart_half", "food_full", "food_half" };
    int fail = 0, n = 0;
    for (const char* b : blocks) { fail += check(std::string("block/") + b + ".png", 16, 16); n++; }
    for (const char* it : items) { fail += check(std::string("item/") + it + ".png", 16, 16); n++; }
    for (const char* ic : icons) { fail += check(std::string("icon/") + ic + ".png", 16, 16); n++; }
    printf("== %d checked, %d fail ==\n", n, fail);
    return fail ? 1 : 0;
}