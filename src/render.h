// render.h - GDI 渲染与 UI
#pragma once
#include "game.h"
#include <vector>

struct UiButton {
    Rect r;
    std::string id;
};

namespace render {

void init(HWND hwnd, int w, int h);
void shutdown();
void resize(int w, int h);

// 每帧绘制（内部完成到窗口的 BitBlt 呈现）
void draw(GameState& g, float fps);

// 输入路由：返回 true 表示该点击/滚轮/按键被 UI 消费
bool handleMouseClick(GameState& g, int x, int y, bool right);
void handleWheel(GameState& g, int delta);
void handleChar(GameState& g, unsigned int ch);
void handleBackspace(GameState& g);
bool seedFocused();

} // namespace render