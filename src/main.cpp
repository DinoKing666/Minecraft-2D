// main.cpp - 入口：窗口、消息循环、输入映射、固定步长主循环
#include "game.h"
#include "render.h"
#include "sound.h"
#include <ctime>
#include <cstdlib>
#include <string>

static GameState* g_game = nullptr;
static HWND g_hwnd = nullptr;

// ================= 动作消费（渲染层通过 pendingAction 触发） =================
static void consumeAction(GameState& g) {
    if (g.pendingAction.empty()) return;
    std::string a = g.pendingAction;
    g.pendingAction.clear();

    if (a == "new_world") {
        uint32_t s;
        if (g.seedInput.empty())
            s = (uint32_t)((uintptr_t)time(nullptr) ^ ((uintptr_t)rand() * 2654435761u));
        else {
            s = 2166136261u;
            for (char c : g.seedInput) s = (s ^ (uint32_t)(unsigned char)c) * 16777619u;
        }
        g.newWorld(s);
    } else if (a == "quit") {
        PostMessage(g_hwnd, WM_CLOSE, 0, 0);
    } else if (a == "quit_to_menu") {
        g.saveToSlot(g.saveSlot);
        g.screen = Screen::MENU;
        g.panel = Panel::NONE;
    } else if (a == "toggle_creative") {
        g.player.creative = !g.player.creative;
        g.showMessage(g.player.creative ? "创造模式：开" : "创造模式：关");
    } else if (a == "respawn") {
        g.respawn();
    } else if (a.rfind("save_slot:", 0) == 0) {
        int slot = atoi(a.c_str() + 10);
        if (slot >= 0 && slot < 6 && g.saveToSlot(slot))
            g.showMessage("已保存到槽位 " + std::to_string(slot + 1));
        else
            g.showMessage("保存失败");
    } else if (a.rfind("load_slot:", 0) == 0) {
        int slot = atoi(a.c_str() + 10);
        if (slot >= 0 && slot < 6) {
            if (!g.loadFromSlot(slot))
                g.showMessage("读取失败" + (g.loadError.empty() ? std::string() : "：" + g.loadError));
        }
    }
}

// ================= 附近是否有工作台 =================
static bool nearCraftingTable(const GameState& g) {
    int px = (int)g.player.x, py = (int)g.player.y;
    for (int y = py - 3; y <= py + 3; y++)
        for (int x = px - 4; x <= px + 4; x++)
            if (g.curW().get(x, y) == B_CRAFT) return true;
    return false;
}

// ================= 窗口过程 =================
static LRESULT CALLBACK WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    GameState* gp = g_game;
    if (!gp) return DefWindowProc(hwnd, uMsg, wParam, lParam);
    GameState& g = *gp;

    switch (uMsg) {
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        case WM_GETMINMAXINFO: {
            // 限制窗口最小尺寸（客户区 800x700，保证帮助面板等完整显示）
            MINMAXINFO* mmi = (MINMAXINFO*)lParam;
            RECT r = {0, 0, 800, 700};
            AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
            mmi->ptMinTrackSize.x = r.right - r.left;
            mmi->ptMinTrackSize.y = r.bottom - r.top;
            return 0;
        }

        case WM_SIZE:
            render::resize(LOWORD(lParam), HIWORD(lParam));
            return 0;

        case WM_MOUSEMOVE:
            g.mouseX = (short)LOWORD(lParam);
            g.mouseY = (short)HIWORD(lParam);
            return 0;

        case WM_LBUTTONDOWN: {
            SetCapture(hwnd);
            g.mouseX = (short)LOWORD(lParam);
            g.mouseY = (short)HIWORD(lParam);
            g.mouseLPressed = true;
            if (!render::handleMouseClick(g, g.mouseX, g.mouseY, false)) {
                if (g.screen == Screen::PLAY && g.panel == Panel::NONE)
                    g.mouseLeft = true; // 持续挖掘/攻击由 tick 处理
            }
            return 0;
        }
        case WM_LBUTTONUP:
            ReleaseCapture();
            g.mouseLeft = false;
            return 0;

        case WM_RBUTTONDOWN: {
            SetCapture(hwnd);
            g.mouseX = (short)LOWORD(lParam);
            g.mouseY = (short)HIWORD(lParam);
            g.mouseRPressed = true;
            if (!render::handleMouseClick(g, g.mouseX, g.mouseY, true)) {
                if (g.screen == Screen::PLAY && g.panel == Panel::NONE)
                    g.useItemOnTarget(); // 放置方块 / 打开容器 / 使用物品
            }
            return 0;
        }
        case WM_RBUTTONUP:
            g.mouseRight = false;
            return 0;

        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            render::handleWheel(g, delta);
            return 0;
        }

        case WM_CHAR: {
            if (render::seedFocused())
                render::handleChar(g, (unsigned int)wParam);
            return 0;
        }

        case WM_KEYDOWN: {
            // 种子输入框聚焦时，除了回退/回车外全部交给输入框
            if (render::seedFocused()) {
                if (wParam == VK_BACK) { render::handleBackspace(g); return 0; }
                if (wParam == VK_RETURN) { g.pendingAction = "new_world"; return 0; }
                if (wParam == VK_ESCAPE) { g.seedInput.clear(); return 0; }
                return 0;
            }

            bool playing = (g.screen == Screen::PLAY);

            switch (wParam) {
                case VK_LEFT: case 'A': g.keyLeft = true; return 0;
                case VK_RIGHT: case 'D': g.keyRight = true; return 0;
                case VK_UP: case 'W': case VK_SPACE: g.keyUp = true; return 0;
                case VK_DOWN: case 'S': g.keyDown = true; return 0;
                case VK_CONTROL: g.keySprint = true; return 0;
                case VK_SHIFT: g.keySneak = true; return 0;
                case VK_ESCAPE:
                    if (g.panel != Panel::NONE) {
                        if (g.panel == Panel::PAUSE && g.screen == Screen::PLAY) {
                            g.panel = Panel::NONE;
                        } else {
                            g.closePanelReturnCursor();
                            g.panel = Panel::NONE;
                        }
                    } else if (playing) {
                        g.panel = Panel::PAUSE;
                    }
                    return 0;
                case 'E':
                    if (playing) {
                        if (g.panel == Panel::INVENTORY) { g.closePanelReturnCursor(); g.panel = Panel::NONE; }
                        else if (g.panel == Panel::NONE) g.openPanel(Panel::INVENTORY);
                    }
                    return 0;
                case 'C':
                    if (playing) {
                        if (g.panel == Panel::CRAFT3) { g.closePanelReturnCursor(); g.panel = Panel::NONE; }
                        else if (g.panel == Panel::NONE) {
                            if (nearCraftingTable(g)) g.openPanel(Panel::CRAFT3);
                            else g.openPanel(Panel::INVENTORY);
                        }
                    }
                    return 0;
                case 'Q':
                    if (playing) {
                        bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                        g.dropHeld(ctrl);
                    }
                    return 0;
                case VK_F1:
                    g.panel = (g.panel == Panel::HELP) ? Panel::NONE : Panel::HELP;
                    return 0;
                case VK_F2:
                    if (playing && g.saveToSlot(g.saveSlot))
                        g.showMessage("已快速保存");
                    return 0;
                case VK_F3:
                    g.debug = !g.debug;
                    return 0;
                case 'K':
                    if (playing)
                        g.pendingAction = "toggle_creative";
                    return 0;
                case 'N':
                    if (playing) {
                        g.nightVision = !g.nightVision;
                        g.showMessage(g.nightVision ? "作弊·夜视：开" : "作弊·夜视：关");
                    }
                    return 0;
                case VK_RETURN:
                    if (g.screen == Screen::MENU && g.panel == Panel::NONE)
                        g.pendingAction = "new_world";
                    return 0;
                default:
                    break;
            }
            // 数字键 1-9 切换快捷栏
            if (wParam >= '1' && wParam <= '9' && playing && g.panel == Panel::NONE)
                g.selectedSlot = wParam - '1';
            return 0;
        }

        case WM_KEYUP:
            switch (wParam) {
                case VK_LEFT: case 'A': g.keyLeft = false; return 0;
                case VK_RIGHT: case 'D': g.keyRight = false; return 0;
                case VK_UP: case 'W': case VK_SPACE: g.keyUp = false; return 0;
                case VK_DOWN: case 'S': g.keyDown = false; return 0;
                case VK_CONTROL: g.keySprint = false; return 0;
                case VK_SHIFT: g.keySneak = false; return 0;
                default: return 0;
            }

        case WM_KILLFOCUS:
            g.keyLeft = g.keyRight = g.keyUp = g.keyDown = false;
            g.keySprint = g.keySneak = false;
            g.mouseLeft = g.mouseRight = false;
            return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

// ================= 入口 =================
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
    srand((unsigned)time(nullptr));

    WNDCLASSW wc = {};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"MiniWorldClass";
    if (!RegisterClassW(&wc)) return 1;

    const int WW = 1280, WH = 720;
    const DWORD WSTYLE = WS_OVERLAPPEDWINDOW;  // 标准边框：标题栏（最小化/最大化/关闭）+ 可缩放边框
    RECT wr = {0, 0, WW, WH};
    AdjustWindowRectEx(&wr, WSTYLE, FALSE, 0);
    RECT sa = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &sa, 0);
    int wx = sa.left + ((sa.right - sa.left) - (wr.right - wr.left)) / 2;
    int wy = sa.top + ((sa.bottom - sa.top) - (wr.bottom - wr.top)) / 2;

    // 标题留空：本机输入法会以内联钩子把进程内窗口标题按错误编码重写，
    // 任何非空标题（含 ASCII）都会被破坏，空标题是唯一干净的选择
    g_hwnd = CreateWindowExW(0, L"MiniWorldClass", L"", WSTYLE,
                             wx, wy, wr.right - wr.left, wr.bottom - wr.top,
                             NULL, NULL, hInstance, NULL);
    if (!g_hwnd) return 1;
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    GameState game;
    g_game = &game;
    game.screen = Screen::MENU;

    render::init(g_hwnd, WW, WH);
    sfxInit();

    const float STEP = 1.0f / 60.0f;
    ULONGLONG last = GetTickCount64();
    ULONGLONG fpsT = last;
    int frames = 0;
    float fps = 60.0f;
    float acc = 0.0f;
    bool running = true;
    MSG msg = {};

    while (running) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { running = false; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;

        ULONGLONG now = GetTickCount64();
        float dt = (float)(now - last) / 1000.0f;
        last = now;
        if (dt > 0.25f) dt = 0.25f; // 防止后台切换时大步长

        if (game.screen != Screen::MENU) {
            acc += dt;
            int iters = 0;
            while (acc >= STEP && iters < 5) {
                game.tick(STEP);
                acc -= STEP;
                iters++;
            }
            if (iters >= 5) acc = 0.0f;
        } else {
            acc = 0.0f;
            game.gameTimeSec += dt; // 菜单背景动画
        }

        consumeAction(game); // UI 动作（新建/读取/退出等）每帧消费
        render::draw(game, fps);

        frames++;
        if (now - fpsT >= 500) {
            fps = frames * 1000.0f / (float)(now - fpsT);
            frames = 0;
            fpsT = now;
        }
    }

    sfxShutdown();
    render::shutdown();
    return (int)msg.wParam;
}