// png.h - 纯 C++ PNG 解码器（零依赖）
// 支持：颜色类型 0(灰)/2(RGB)/3(调色板)/4(灰+A)/6(RGBA)，位深 1/2/4/8/16，非隔行扫描。
// 输出 8 位 RGBA（直乘 alpha，0xAARRGGBB）。任何不支持/损坏的输入返回 false，调用方自行回退。
#pragma once
#include <vector>
#include <cstdint>
#include <string>

bool png_load_file(const std::wstring& path, std::vector<uint32_t>& outRGBA, int& outW, int& outH);

// 盒式降采样（alpha 加权平均）。输入/输出均为 0xAARRGGBB 直乘 alpha。
void png_downsample_box(const std::vector<uint32_t>& src, int sw, int sh, int dw, int dh, std::vector<uint32_t>& out);