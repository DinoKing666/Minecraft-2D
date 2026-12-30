// logic_test.cpp - 核心逻辑自测（无窗口环境运行）
// 编译：g++ -std=c++17 -O2 tests/logic_test.cpp src/world.cpp src/defs.cpp src/game.cpp src/sound.cpp -o logic_test.exe
#include "game.h"
#include <cstdio>
#include <cstring>

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, name) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("  [FAIL] %s (line %d)\n", name, __LINE__); } \
} while (0)

static uint64_t worldHash(const World& w) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < w.id.size(); i++) { h ^= w.id[i]; h *= 1099511628211ULL; }
    return h;
}

int main() {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("=== MiniWorld 逻辑自测 ===\n");

    // ---------- 1. 世界生成 ----------
    printf("[1] 世界生成\n");
    {
        GameState g;
        g.newWorld(12345);
        bool bedrockRow = true;
        for (int x = 0; x < WORLD_W; x += 37)
            if (g.world.get(x, WORLD_H - 1) != B_BEDROCK) bedrockRow = false;
        CHECK(bedrockRow, "底部为基岩");

        int sx = g.world.spawnX, sy = g.world.spawnY;
        CHECK(sy > 0 && sy < WORLD_H, "出生点在范围内");
        CHECK(g.world.get(sx, sy + 1) != B_AIR || sy + 1 >= WORLD_H, "出生点下方有地面");

        bool hasStone = false;
        for (int x = 100; x < 300 && !hasStone; x++)
            for (int y = 200; y < 250 && !hasStone; y++)
                if (g.world.get(x, y) == B_STONE) hasStone = true;
        CHECK(hasStone, "深处有石头");

        bool hasOre = false;
        for (int x = 0; x < WORLD_W && !hasOre; x += 3)
            for (int y = 60; y < 220 && !hasOre; y += 3) {
                int b = g.world.get(x, y);
                if (b == B_COAL_ORE || b == B_IRON_ORE || b == B_DIAMOND_ORE) hasOre = true;
            }
        CHECK(hasOre, "存在矿石");

        int surfaceHits = 0;
        for (int x = 0; x < WORLD_W; x += 13) {
            int y = g.world.surfaceY(x);
            if (y > 0 && y < WORLD_H) surfaceHits++;
        }
        CHECK(surfaceHits > WORLD_W / 26, "地表可探测");
        printf("  世界哈希 = %llu\n", (unsigned long long)worldHash(g.world));
    }

    // ---------- 2. 确定性 ----------
    printf("[2] 同种子确定性\n");
    {
        GameState a, b;
        a.newWorld(777);
        b.newWorld(777);
        CHECK(worldHash(a.world) == worldHash(b.world), "同种子生成相同世界");
        CHECK(a.world.spawnX == b.world.spawnX, "出生点一致");
    }

    // ---------- 3. 存档往返 ----------
    printf("[3] 存档往返\n");
    {
        GameState g;
        g.newWorld(4242);
        printf("  step: newWorld ok\n");
        g.world.setBlock(10, 10, B_DIAMOND_ORE, 0);
        printf("  step: setBlock1 ok\n");
        g.world.setBlock(11, 10, B_TORCH, 0);
        printf("  step: setBlock2 ok\n");
        g.addItem(I_DIAMOND, 5);
        g.addItem(B_DIRT, 100);
        printf("  step: addItem ok\n");
        g.player.health = 13;
        g.player.hunger = 7;
        uint64_t h1 = worldHash(g.world);
        printf("  step: hash ok\n");

        bool saved = g.saveToSlot(3);
        printf("  step: saveToSlot returned %d\n", (int)saved);
        CHECK(saved, "保存成功");

        GameState g2;
        printf("  step: g2 ctor ok\n");
        bool loaded = g2.loadFromSlot(3);
        printf("  step: loadFromSlot returned %d err=%s\n", (int)loaded, g2.loadError.c_str());
        CHECK(loaded, "读取成功");
        CHECK(worldHash(g2.world) == h1, "世界数据一致");
        CHECK(g2.world.get(10, 10) == B_DIAMOND_ORE, "方块往返正确");
        CHECK(g2.world.get(11, 10) == B_TORCH, "特殊方块往返正确");
        CHECK(g2.player.health == 13, "玩家血量往返正确");
        CHECK(g2.player.hunger == 7, "饥饿值往返正确");
        CHECK(g2.countItem(I_DIAMOND) == 5, "物品往返正确");
        CHECK(g2.countItem(B_DIRT) == 100, "堆叠物品往返正确");

        std::string p = GameState::savePath(3);
        remove(p.c_str());
    }

    // ---------- 4. 合成 ----------
    printf("[4] 合成配方\n");
    {
        initRecipes();
        Slot grid2[4] = {}, grid3[9] = {};

        // 2x2：两块木板竖放 -> 4 木棍
        grid2[0].itemId = B_PLANKS; grid2[0].count = 1;
        grid2[2].itemId = B_PLANKS; grid2[2].count = 1;
        int item = 0, count = 0;
        int ri = matchRecipe(grid2, 2, &item, &count);
        CHECK(ri >= 0 && item == I_STICK && count == 4, "木板->木棍");

        // 2x2：四木板 -> 工作台
        for (int i = 0; i < 4; i++) { grid2[i].itemId = B_PLANKS; grid2[i].count = 1; }
        ri = matchRecipe(grid2, 2, &item, &count);
        CHECK(ri >= 0 && item == B_CRAFT, "木板->工作台");

        // 3x3：圆石环 -> 熔炉
        for (int i = 0; i < 9; i++) grid3[i].clear();
        int ring[8] = {0, 1, 2, 3, 5, 6, 7, 8};
        for (int i = 0; i < 8; i++) { grid3[ring[i]].itemId = B_COBBLE; grid3[ring[i]].count = 1; }
        ri = matchRecipe(grid3, 3, &item, &count);
        CHECK(ri >= 0 && item == B_FURNACE, "圆石->熔炉");

        // 3x3：煤炭在木棍上 -> 火把 x4
        for (int i = 0; i < 9; i++) grid3[i].clear();
        grid3[0 + 3].itemId = I_COAL; grid3[0 + 3].count = 1;   // 中上
        grid3[3 + 3].itemId = I_STICK; grid3[3 + 3].count = 1;  // 中中
        ri = matchRecipe(grid3, 3, &item, &count);
        CHECK(ri >= 0 && item == B_TORCH && count == 4, "煤炭+木棍->火把");

        // 3x3：钻石镐
        for (int i = 0; i < 9; i++) grid3[i].clear();
        grid3[0].itemId = grid3[1].itemId = grid3[2].itemId = I_DIAMOND;
        grid3[4].itemId = grid3[7].itemId = I_STICK;
        grid3[0].count = grid3[1].count = grid3[2].count = 1;
        grid3[4].count = 1; grid3[7].count = 1;
        ri = matchRecipe(grid3, 3, &item, &count);
        CHECK(ri >= 0 && item == I_D_PICK, "钻石->钻石镐");

        // 无匹配
        for (int i = 0; i < 9; i++) grid3[i].clear();
        grid3[4].itemId = B_DIRT; grid3[4].count = 1;
        ri = matchRecipe(grid3, 3, &item, &count);
        CHECK(ri == -1, "无意义摆放不产出");
    }

    // ---------- 5. 工具系统 ----------
    printf("[5] 工具系统\n");
    {
        CHECK(toolMatchesClass(TT_PICKAXE, TC_PICKAXE), "镐匹配镐类方块");
        CHECK(!toolMatchesClass(TT_PICKAXE, TC_SHOVEL), "镐不匹配锹类方块");
        CHECK(toolSpeedMult(I_D_PICK) > toolSpeedMult(I_W_PICK), "钻石镐快于木镐");
        CHECK(toolSpeedMult(I_S_PICK) > toolSpeedMult(I_W_PICK), "石镐快于木镐");
        CHECK(getItemDef(I_STICK).maxStack >= 1, "木棍可堆叠");
    }

    // ---------- 6. 光照 ----------
    printf("[6] 光照\n");
    {
        World w;
        // 铺一个地板和墙，中间放 torch
        for (int x = 0; x < WORLD_W; x++) w.setRaw(x, 50, B_STONE, 0);
        w.setBlock(20, 49, B_TORCH, 0);
        w.computeFullLight();
        int nearLight = w.blkAt(21, 49);
        int farLight = w.blkAt(60, 49);
        CHECK(nearLight > 0, "火把点亮邻居");
        CHECK(farLight == 0, "远处无方块光");
        CHECK(w.skyAt(20, 10) == 15, "高空有满天空光");
    }

    // ---------- 7. 流体 ----------
    printf("[7] 流体扩散\n");
    {
        World w;
        for (int x = 0; x < WORLD_W; x++) w.setRaw(x, 60, B_STONE, 0);
        w.setBlock(30, 59, B_WATER, 8); // 水源
        for (int i = 0; i < 20; i++) w.updateFluids(4000);
        CHECK(w.get(30, 59) == B_WATER, "水源保持");
        CHECK(w.get(29, 59) == B_WATER || w.get(31, 59) == B_WATER, "水向侧面扩散");
        CHECK(w.get(28, 59) == B_WATER && w.get(32, 59) == B_WATER, "水继续横向流动");
    }

    // ---------- 8. 爆炸 ----------
    printf("[8] 爆炸破坏\n");
    {
        World w;
        for (int y = 0; y < WORLD_H; y++)
            for (int x = 0; x < WORLD_W; x++)
                if (y > 40) w.setRaw(x, y, B_STONE, 0);
        int gone = 0;
        w.explode(100.5f, 50.5f, 4.0f, [&](int, int, int) { gone++; });
        CHECK(w.get(100, 50) == B_AIR, "爆心被清空");
        CHECK(gone > 10, "破坏计数合理");
        CHECK(w.get(100, 70) == B_STONE, "远处不受影响");
    }

    // ---------- 9. 物品堆叠 ----------
    printf("[9] 物品堆叠\n");
    {
        GameState g;
        g.newWorld(1);
        int left = g.addItem(B_DIRT, 100);
        CHECK(left == 0, "100 泥土全部放入");
        CHECK(g.countItem(B_DIRT) == 100, "计数正确");
        CHECK(g.removeItems(B_DIRT, 50), "移除 50");
        CHECK(g.countItem(B_DIRT) == 50, "剩余 50");
        int maxD = maxStackOf(I_DIAMOND);
        CHECK(maxD >= 16 && maxD <= 64, "钻石堆叠上限合理");
    }

    // ---------- 10. 冒烟模拟：真实主循环长时间运行 ----------
    printf("[10] 冒烟模拟（30 秒游戏时间 + 存读档后再 10 秒）\n");
    {
        GameState g;
        g.newWorld(20261229);
        for (int i = 0; i < 1800; i++) g.tick(1.0f / 60.0f);
        CHECK(g.screen != Screen::MENU, "模拟后仍在游戏内");
        bool ok = g.saveToSlot(4);
        CHECK(ok, "模拟中保存");
        GameState g2;
        bool ok2 = g2.loadFromSlot(4);
        CHECK(ok2, "模拟中读取");
        for (int i = 0; i < 600; i++) g2.tick(1.0f / 60.0f);
        CHECK(g2.screen != Screen::MENU, "读取后继续模拟");
        remove(GameState::savePath(4).c_str());
    }

    printf("=== 结果：%d 通过，%d 失败 ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}