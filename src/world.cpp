// world.cpp - 世界实现：生成、光照、流体、爆炸
#include "world.h"
#include "noise.h"
#include <cstring>
#include <algorithm>

World::World() {
    id.assign((size_t)WORLD_W * WORLD_H, B_AIR);
    meta.assign((size_t)WORLD_W * WORLD_H, 0);
    skyL.assign((size_t)WORLD_W * WORLD_H, 0);
    blkL.assign((size_t)WORLD_W * WORLD_H, 0);
    topOpaque.assign(WORLD_W, 0);
    topDirty.assign(WORLD_W, true);
}

// 生成用 xorshift RNG
static inline uint32_t grnd(World* w) {
    uint32_t& s = w->genRng;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return s;
}
static inline int grndInt(World* w, int n) { return n > 0 ? (int)(grnd(w) % (uint32_t)n) : 0; }

int World::emitsLight(int id_, int meta_) {
    switch (id_) {
        case B_TORCH: return 14;
        case B_LAVA: return 13;
        case B_GLOWSTONE: return 15;
        case B_NETHER_PORTAL: return 10;
        case B_FURNACE: return (meta_ & 1) ? 13 : 0;
        default: return 0;
    }
}

// ================= 生成 =================
static void placeVein(World& w, int cx, int cy, int count, int blockId, bool allowDirt) {
    int x = cx, y = cy;
    for (int i = 0; i < count; i++) {
        if (x >= 0 && y >= 0 && x < WORLD_W && y < WORLD_H) {
            int cur = w.get(x, y);
            if (cur == B_STONE || (allowDirt && cur == B_DIRT))
                w.setRaw(x, y, blockId, 0);
        }
        switch (grndInt(&w, 4)) {
            case 0: x++; break;
            case 1: x--; break;
            case 2: y++; break;
            default: y--; break;
        }
    }
}

void World::gen(uint32_t seed_) {
    seed = seed_;
    netherMode = false;
    genRng = seed_ * 2654435761u + 1013904223u;
    if (!genRng) genRng = 88172645u;

    std::fill(id.begin(), id.end(), B_AIR);
    std::fill(meta.begin(), meta.end(), 0);
    chests.clear();

    // ---- 1. 高度图 + 生物群系 ----
    std::vector<int> height(WORLD_W);
    std::vector<uint8_t> biome(WORLD_W, 0); // 0平原 1森林 2沙漠 3雪原
    for (int x = 0; x < WORLD_W; x++) {
        double base = 104 + (noise::fbm1(x * 0.004, seed, 4) - 0.5) * 64;
        double detail = (noise::fbm1(x * 0.02 + 77.7, seed + 5, 2) - 0.5) * 7;
        int h = (int)(base + detail);
        h = clampi(h, 72, 148);
        height[x] = h;

        double temp = noise::fbm1(x * 0.002 + 300.5, seed + 11, 3);
        double moist = noise::fbm1(x * 0.0025 + 900.5, seed + 23, 3);
        if (temp > 0.60 && moist < 0.45) biome[x] = 2;       // 沙漠
        else if (temp < 0.40) biome[x] = 3;                  // 雪原
        else if (moist > 0.55) biome[x] = 1;                 // 森林
    }

    // ---- 2. 地层 ----
    for (int x = 0; x < WORLD_W; x++) {
        int h = height[x];
        int b = biome[x];
        for (int y = h; y < WORLD_H; y++) {
            if (y >= 247 + (int)(noise::hash01(x, 0, seed + 99) * 4)) {
                setRaw(x, y, B_BEDROCK, 0);
            } else if (y == h) {
                int surf = (b == 2) ? B_SAND : (b == 3) ? B_SNOW : B_GRASS;
                setRaw(x, y, surf, 0);
            } else if (y <= h + (b == 2 ? 5 : 4)) {
                if (b == 2) setRaw(x, y, (y <= h + 5) ? B_SAND : B_SANDSTONE, 0);
                else setRaw(x, y, B_DIRT, 0);
            } else {
                setRaw(x, y, B_STONE, 0);
            }
        }
    }

    // ---- 3. 洞穴（保护湖床：不挖到 height[x]+2 以上） ----
    for (int x = 0; x < WORLD_W; x++) {
        int protect = height[x] + 2;
        for (int y = 118; y < 247; y++) {
            if (y <= protect) continue;
            int cur = get(x, y);
            if (!g_blocks[cur].solid && cur != B_AIR) continue;
            if (cur == B_BEDROCK) continue;
            double n = noise::fbm(x * 0.05, y * 0.08, seed + 33, 3);
            double n2 = noise::fbm(x * 0.018 + 50.3, y * 0.03 + 50.7, seed + 44, 2);
            if (n > 0.615 && n2 > 0.38) setRaw(x, y, B_AIR, 0);
        }
    }
    // 稀有大厅
    for (int i = 0; i < 14; i++) {
        int rx = grndInt(this, WORLD_W - 60) + 30;
        int ry = grndInt(this, 90) + 135;
        int r = grndInt(this, 5) + 4;
        for (int dy = -r; dy <= r; dy++)
            for (int dx = -r; dx <= r; dx++) {
                int y = ry + dy, x = rx + dx;
                if (x <= 1 || y <= 1 || x >= WORLD_W - 1 || y >= WORLD_H - 2) continue;
                if (y <= height[x] + 2) continue;
                if (dx * dx + dy * dy * 2 <= r * r) {
                    int cur = get(x, y);
                    if (cur != B_BEDROCK) setRaw(x, y, B_AIR, 0);
                }
            }
    }

    // ---- 4. 矿脉 ----
    for (int i = 0; i < 110; i++)
        placeVein(*this, grndInt(this, WORLD_W), 60 + grndInt(this, 186), 5 + grndInt(this, 8), B_COAL_ORE, false);
    for (int i = 0; i < 70; i++)
        placeVein(*this, grndInt(this, WORLD_W), 40 + grndInt(this, 170), 4 + grndInt(this, 5), B_IRON_ORE, false);
    for (int i = 0; i < 28; i++)
        placeVein(*this, grndInt(this, WORLD_W), 150 + grndInt(this, 96), 3 + grndInt(this, 4), B_GOLD_ORE, false);
    for (int i = 0; i < 14; i++)
        placeVein(*this, grndInt(this, WORLD_W), 208 + grndInt(this, 40), 2 + grndInt(this, 4), B_DIAMOND_ORE, false);
    for (int i = 0; i < 26; i++)
        placeVein(*this, grndInt(this, WORLD_W), 90 + grndInt(this, 90), 6 + grndInt(this, 9), B_GRAVEL, true);

    // ---- 5. 洞穴中的水潭与岩浆潭 ----
    for (int x = 2; x < WORLD_W - 2; x++) {
        for (int y = 125; y < 246; y++) {
            if (get(x, y) != B_AIR) continue;
            int below = get(x, y + 1);
            if (!g_blocks[below].solid || below == B_AIR) continue;
            if (y > 208) {
                double p = noise::fbm(x * 0.04 + 700.7, y * 0.06 + 700.1, seed + 55, 2);
                if (p > 0.63) { setRaw(x, y, B_LAVA, 8); }
            } else {
                double p = noise::fbm(x * 0.04 + 800.3, y * 0.06 + 800.9, seed + 66, 2);
                if (p > 0.70) { setRaw(x, y, B_WATER, 8); }
            }
        }
    }

    // ---- 6. 地表湖泊 ----
    const int lakeLevel = 116;
    for (int x = 1; x < WORLD_W - 1; x++) {
        if (height[x] > lakeLevel) {
            for (int y = lakeLevel; y < height[x]; y++) {
                if (get(x, y) == B_AIR) setRaw(x, y, B_WATER, 8);
            }
            int bed = height[x];
            int cur = get(x, bed);
            if (cur == B_GRASS || cur == B_DIRT || cur == B_SNOW) setRaw(x, bed, B_SAND, 0);
        }
    }

    // ---- 7. 树木与植物 ----
    auto oak = [&](int tx, int baseY) {
        int h = 4 + grndInt(this, 3);
        for (int dy = 1; dy <= h; dy++) {
            int y = baseY - dy;
            if (y > 2) setRaw(tx, y, B_LOG, 0);
        }
        int topY = baseY - h;
        for (int dy = -2; dy <= 1; dy++)
            for (int dx = -2; dx <= 2; dx++) {
                int x = tx + dx, y = topY + dy;
                if (x <= 0 || y <= 0 || x >= WORLD_W) continue;
                if (get(x, y) != B_AIR) continue;
                if (std::abs(dx) == 2 && std::abs(dy) >= 1 && grndInt(this, 2)) continue;
                setRaw(x, y, B_LEAVES, 0);
            }
        setRaw(tx, topY - 1, B_LEAVES, 0);
    };

    for (int x = 2; x < WORLD_W - 2; x++) {
        int y = surfaceY(x);
        int b = biome[x];
        if (y < 0) continue;
        int surf = get(x, y);
        if (surf == B_GRASS) {
            double density = (b == 1) ? 0.14 : 0.015;
            if (grndInt(this, 1000) < (int)(density * 1000)) {
                bool nearTree = false;
                for (int dx = -2; dx <= 2 && !nearTree; dx++)
                    if (get(x + dx, y - 1) == B_LOG || get(x + dx, y - 2) == B_LOG) nearTree = true;
                if (!nearTree) oak(x, y);
            } else if (grndInt(this, 100) < 8) {
                setRaw(x, y - 1, grndInt(this, 2) ? B_FLOWER_R : B_FLOWER_Y, 0);
            }
        } else if (b == 2 && surf == B_SAND) {
            if (grndInt(this, 100) < 5) {
                int ch = 1 + grndInt(this, 3);
                for (int dy = 1; dy <= ch; dy++)
                    if (y - dy > 2) setRaw(x, y - dy, B_CACTUS, 0);
            }
        }
    }

    // ---- 7.5 废弃传送门（下界传送门遗迹：给玩家第一批黑曜石） ----
    {
        int rx = -1;
        for (int t = 0; t < 240; t++) {
            int x = WORLD_W / 2 - 140 + grndInt(this, 280);
            if (x < 8 || x >= WORLD_W - 12) continue;
            int sy = surfaceY(x);
            if (sy < 40 || sy > 200) continue;
            int b = get(x, sy);
            if (b != B_GRASS && b != B_DIRT && b != B_SAND && b != B_SNOW) continue;
            if (get(x, sy - 1) != B_AIR || get(x, sy - 2) != B_AIR) continue; // 别在水下
            bool flat = true;
            for (int dx = 0; dx < 5 && flat; dx++) {
                int s2 = surfaceY(x + dx);
                if (s2 < 0 || std::abs(s2 - sy) > 1) flat = false;
            }
            if (!flat) continue;
            rx = x;
            break;
        }
        if (rx >= 0) {
            int sy = surfaceY(rx);
            // 外框 4x5（rx..rx+3, sy-4..sy），内部 2x3 空气
            for (int y = sy - 4; y <= sy; y++)
                for (int xx = rx; xx <= rx + 3; xx++) {
                    bool border = (xx == rx || xx == rx + 3 || y == sy - 4 || y == sy);
                    setRaw(xx, y, border ? B_OBSIDIAN : B_AIR, 0);
                }
            // 随机破坏几块（已废弃）
            int holes = 1 + grndInt(this, 2);
            for (int i = 0; i < holes; i++) {
                int hx = rx + grndInt(this, 4), hy = sy - 4 + grndInt(this, 5);
                if (get(hx, hy) == B_OBSIDIAN) setRaw(hx, hy, B_AIR, 0);
            }
        }
    }

    // ---- 8. 地牢（致敬 Dungeons2） ----
    for (int i = 0; i < 8; i++) {
        int dx0 = grndInt(this, WORLD_W - 80) + 40;
        int dy0 = grndInt(this, 85) + 138;
        int w = 5 + grndInt(this, 5);
        int h = 4 + grndInt(this, 3);
        if (dx0 + w >= WORLD_W - 2 || dy0 + h >= 246) continue;

        // 掏空内部
        for (int y = dy0; y < dy0 + h; y++)
            for (int x = dx0; x < dx0 + w; x++)
                setRaw(x, y, B_AIR, 0);
        // 砖墙（含地板天花板）
        for (int x = dx0; x < dx0 + w; x++) {
            setRaw(x, dy0, grndInt(this, 10) < 3 ? B_MOSSY : B_BRICK, 0);
            setRaw(x, dy0 + h - 1, grndInt(this, 10) < 3 ? B_MOSSY : B_BRICK, 0);
        }
        for (int y = dy0; y < dy0 + h; y++) {
            setRaw(dx0, y, grndInt(this, 10) < 3 ? B_MOSSY : B_BRICK, 0);
            setRaw(dx0 + w - 1, y, grndInt(this, 10) < 3 ? B_MOSSY : B_BRICK, 0);
        }
        // 火把
        if (w >= 4 && h >= 4) {
            setRaw(dx0 + 1, dy0 + 1, B_TORCH, 0);
            setRaw(dx0 + w - 2, dy0 + 1, B_TORCH, 0);
        }
        // 刷怪笼或箱子
        int cxm = dx0 + w / 2;
        int floorY = dy0 + h - 2; // 内部最下一行
        if (grndInt(this, 100) < 60) {
            setRaw(cxm, floorY, B_SPAWNER, 0);
            if (w >= 5) {
                uint32_t key = (uint32_t)(floorY * WORLD_W + (dx0 + 1));
                std::vector<Slot>& cs = chests[key];
                int n = 1 + grndInt(this, 2);
                for (int k = 0; k < n; k++) {
                    int id_, cnt;
                    rollLoot(id_, cnt);
                    cs.push_back({id_, cnt});
                }
            }
        } else {
            setRaw(cxm, floorY, B_CHEST, 0);
            uint32_t key = (uint32_t)(floorY * WORLD_W + cxm);
            std::vector<Slot>& cs = chests[key];
            int n = 2 + grndInt(this, 3);
            for (int k = 0; k < n; k++) {
                int id_, cnt;
                rollLoot(id_, cnt);
                cs.push_back({id_, cnt});
            }
        }
    }

    // ---- 9. 出生点 ----
    spawnX = WORLD_W / 2;
    spawnY = 100;
    for (int tries = 0; tries < 400; tries++) {
        int x = WORLD_W / 2 + (tries % 2 ? 1 : -1) * (tries / 2);
        if (x < 4 || x >= WORLD_W - 4) continue;
        int sy = surfaceY(x);
        if (sy < 0) continue;
        int b = get(x, sy);
        if ((b == B_GRASS || b == B_SAND || b == B_SNOW || b == B_DIRT) &&
            get(x, sy - 1) == B_AIR && get(x, sy - 2) == B_AIR) {
            spawnX = x;
            spawnY = sy; // 脚部站在该方块上沿
            break;
        }
    }

    computeFullLight();
}
// ================= 下界生成 =================
void World::genNether(uint32_t seed_) {
    seed = seed_;
    netherMode = true;
    genRng = seed_ * 2654435761u + 2246822519u;
    if (!genRng) genRng = 31415926u;

    std::fill(id.begin(), id.end(), B_AIR);
    std::fill(meta.begin(), meta.end(), 0);
    chests.clear();

    // ---- 1. 地面高度 + 基岩顶/底 ----
    std::vector<int> ground(WORLD_W);
    for (int x = 0; x < WORLD_W; x++) {
        double base = 170 + (noise::fbm1(x * 0.0045 + 31.7, seed + 71, 4) - 0.5) * 64;
        ground[x] = clampi((int)base, 132, 206);
    }
    for (int x = 0; x < WORLD_W; x++) {
        int top = 2 + (int)(noise::hash01(x, 3, seed + 5) * 3);    // 顶盖 2..4
        for (int y = 0; y <= top; y++) setRaw(x, y, B_BEDROCK, 0);
        int bot = 249 - (int)(noise::hash01(x, 7, seed + 9) * 3);  // 底 246..249
        for (int y = bot; y < WORLD_H; y++) setRaw(x, y, B_BEDROCK, 0);
        for (int y = 1; y < WORLD_H - 1; y++) {
            if (get(x, y) == B_BEDROCK) continue;
            setRaw(x, y, y >= ground[x] ? B_NETHERRACK : B_AIR, 0);
        }
    }

    // ---- 2. 洞穴掏空（越深越大） ----
    for (int x = 2; x < WORLD_W - 2; x++) {
        for (int y = ground[x] + 3; y < WORLD_H - 5; y++) {
            if (get(x, y) != B_NETHERRACK) continue;
            double n = noise::fbm(x * 0.045, y * 0.07, seed + 131, 3);
            double n2 = noise::fbm(x * 0.016 + 91.3, y * 0.028 + 17.9, seed + 147, 2);
            if (n > 0.60 && n2 > 0.40) setRaw(x, y, B_AIR, 0);
        }
    }
    // 稀有大型空洞
    for (int i = 0; i < 16; i++) {
        int rx = grndInt(this, WORLD_W - 80) + 40;
        int ry = grndInt(this, 62) + 168;
        int r = grndInt(this, 6) + 5;
        for (int dy = -r; dy <= r; dy++)
            for (int dx = -r; dx <= r; dx++) {
                int y = ry + dy, x = rx + dx;
                if (x <= 1 || y <= 1 || x >= WORLD_W - 1 || y >= WORLD_H - 2) continue;
                if (dx * dx + dy * dy * 2 > r * r) continue;
                if (get(x, y) == B_BEDROCK) continue;
                setRaw(x, y, B_AIR, 0);
            }
    }

    // ---- 3. 岩浆潭（深处更多） ----
    for (int x = 2; x < WORLD_W - 2; x++) {
        for (int y = 198; y < WORLD_H - 4; y++) {
            if (get(x, y) != B_AIR) continue;
            int below = get(x, y + 1);
            if (!g_blocks[below].solid || below == B_AIR) continue;
            double p = noise::fbm(x * 0.04 + 707.7, y * 0.06 + 707.1, seed + 155, 2);
            float th = (y > 232) ? 0.42f : 0.58f;   // 越深岩浆越多
            if (p > th) setRaw(x, y, B_LAVA, 8);
        }
    }

    // ---- 4. 荧石（挂在洞穴顶上） ----
    for (int x = 2; x < WORLD_W - 2; x++) {
        for (int y = 3; y < WORLD_H - 5; y++) {
            if (get(x, y) != B_AIR) continue;
            if (get(x, y - 1) != B_NETHERRACK) continue;
            double p = noise::fbm(x * 0.06 + 401.3, y * 0.06 + 401.9, seed + 163, 2);
            if (p > 0.64) setRaw(x, y, B_GLOWSTONE, 0);
        }
    }

    // ---- 5. 灵魂沙谷（深处洞穴地板）+ 下界疣 ----
    for (int x = 2; x < WORLD_W - 2; x++) {
        for (int y = 188; y < WORLD_H - 5; y++) {
            if (get(x, y) != B_NETHERRACK) continue;
            if (get(x, y - 1) != B_AIR) continue;   // 只处理暴露的洞穴地板
            double p = noise::fbm(x * 0.05 + 901.7, y * 0.05 + 901.3, seed + 171, 2);
            if (p > 0.62) {
                setRaw(x, y, B_SOUL_SAND, 0);
                if (get(x, y + 1) == B_NETHERRACK && grndInt(this, 2)) setRaw(x, y + 1, B_SOUL_SAND, 0);
            }
        }
    }
    for (int x = 2; x < WORLD_W - 2; x++)
        for (int y = 185; y < WORLD_H - 5; y++)
            if (get(x, y) == B_SOUL_SAND && get(x, y - 1) == B_AIR && grndInt(this, 100) < 7)
                setRaw(x, y - 1, B_NETHER_WART, 0);

    // ---- 6. 矿脉 ----
    auto vein = [&](int cx, int cy, int count, int blockId) {
        int x = cx, y = cy;
        for (int i = 0; i < count; i++) {
            if (x >= 0 && y >= 0 && x < WORLD_W && y < WORLD_H && get(x, y) == B_NETHERRACK)
                setRaw(x, y, blockId, 0);
            switch (grndInt(this, 4)) {
                case 0: x++; break;
                case 1: x--; break;
                case 2: y++; break;
                default: y--; break;
            }
        }
    };
    for (int i = 0; i < 150; i++)
        vein(grndInt(this, WORLD_W), 138 + grndInt(this, 104), 4 + grndInt(this, 8), B_NETHER_QUARTZ_ORE);
    for (int i = 0; i < 45; i++)
        vein(grndInt(this, WORLD_W), 186 + grndInt(this, 58), 3 + grndInt(this, 5), B_NETHER_GOLD_ORE);
    // 深处黑曜石（备用资源）
    for (int i = 0; i < 10; i++)
        vein(grndInt(this, WORLD_W), 200 + grndInt(this, 44), 2 + grndInt(this, 3), B_OBSIDIAN);

    // ---- 7. 出生点 ----
    spawnX = WORLD_W / 2;
    spawnY = 160;
    for (int tries = 0; tries < 800; tries++) {
        int x = WORLD_W / 2 + (tries % 2 ? 1 : -1) * (tries / 2);
        if (x < 6 || x >= WORLD_W - 6) continue;
        int sy = ground[x];
        if (get(x, sy) != B_NETHERRACK && get(x, sy) != B_SOUL_SAND) continue;
        if (get(x, sy - 1) != B_AIR || get(x, sy - 2) != B_AIR || get(x, sy - 3) != B_AIR) continue;
        bool nearLava = false;
        for (int dy = -2; dy <= 2 && !nearLava; dy++)
            for (int dx = -3; dx <= 3 && !nearLava; dx++)
                if (get(x + dx, sy + dy) == B_LAVA) nearLava = true;
        if (!nearLava) { spawnX = x; spawnY = sy; break; }
    }

    computeFullLight();
}

int World::surfaceY(int x) const {
    if (x < 0 || x >= WORLD_W) return -1;
    for (int y = 0; y < WORLD_H; y++) {
        int b = get(x, y);
        if (b == B_AIR || g_blocks[b].fluid || g_blocks[b].plant) continue;
        return y;
    }
    return -1;
}

int World::firstSolidBelow(int x, int fromY) const {
    for (int y = std::max(0, fromY); y < WORLD_H; y++) {
        if (g_blocks[get(x, y)].solid) return y;
    }
    return -1;
}

// ================= setBlock（带副作用） =================
void World::setBlock(int x, int y, int id_, int meta_) {
    if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return;
    size_t idx = (size_t)y * WORLD_W + x;
    int old = id[idx], oldMeta = meta[idx];
    if (old == id_ && oldMeta == meta_) return;

    setRaw(x, y, id_, meta_);
    topDirty[x] = true;

    bool oldOpaque = g_blocks[old].opaque, newOpaque = g_blocks[id_].opaque;
    int oldEmit = emitsLight(old, oldMeta), newEmit = emitsLight(id_, meta_);
    if (oldOpaque != newOpaque || oldEmit > 0 || newEmit > 0)
        recomputeLight(x, y, 24);

    bool fluidOld = g_blocks[old].fluid, fluidNew = g_blocks[id_].fluid;
    if (fluidNew) {
        if (id_ == B_WATER) pushWater(x, y);
        else pushLava(x, y);
    }
    if (fluidOld) wakeFluidNeighbors(x, y);
}

int World::topOpaqueAt(int x) {
    if (x < 0 || x >= WORLD_W) return 0;
    if (topDirty[x]) {
        int y = 0;
        for (; y < WORLD_H; y++) {
            int b = get(x, y);
            // 树干不算"地表"：树干列的地面之上始终视为露天，
            // 否则树下的洞/挖掉树后的空气会被判为室内而涂成土壁色
            if (g_blocks[b].opaque && b != B_LOG) break;
        }
        topOpaque[x] = y;
        topDirty[x] = false;
    }
    return topOpaque[x];
}

// ================= 光照 =================
void World::computeFullLight() {
    std::fill(skyL.begin(), skyL.end(), 0);
    std::fill(blkL.begin(), blkL.end(), 0);
    for (int x = 0; x < WORLD_W; x++) topDirty[x] = true;

    std::vector<int> q;
    q.reserve((size_t)WORLD_W * WORLD_H / 2);

    if (netherMode) {
        // 下界：无天空光，全域恒定环境光
        for (int y = 0; y < WORLD_H; y++)
            for (int x = 0; x < WORLD_W; x++)
                if (!g_blocks[get(x, y)].opaque)
                    skyL[(size_t)y * WORLD_W + x] = (uint8_t)NETHER_AMBIENT;
    } else {
        // 天空光种子
        for (int x = 0; x < WORLD_W; x++) {
            int t = topOpaqueAt(x);
            for (int y = 0; y < t && y < WORLD_H; y++) {
                size_t idx = (size_t)y * WORLD_W + x;
                skyL[idx] = 15;
                q.push_back((int)idx);
            }
        }
        // BFS 天空光
        for (size_t head = 0; head < q.size(); head++) {
            int idx = q[head];
            int x = idx % WORLD_W, y = idx / WORLD_W;
            int L = skyL[idx];
            if (L <= 1) continue;
            for (int d = 0; d < 4; d++) {
                int nx = x + (d == 0 ? 1 : d == 1 ? -1 : 0);
                int ny = y + (d == 2 ? 1 : d == 3 ? -1 : 0);
                if (nx < 0 || ny < 0 || nx >= WORLD_W || ny >= WORLD_H) continue;
                if (g_blocks[get(nx, ny)].opaque) continue;
                size_t nidx = (size_t)ny * WORLD_W + nx;
                if (skyL[nidx] < L - 1) {
                    skyL[nidx] = (uint8_t)(L - 1);
                    q.push_back((int)nidx);
                }
            }
        }
    }

    // 方块光种子
    q.clear();
    for (int y = 0; y < WORLD_H; y++)
        for (int x = 0; x < WORLD_W; x++) {
            size_t idx = (size_t)y * WORLD_W + x;
            int e = emitsLight(get(x, y), meta[idx]);
            if (e > 0) {
                blkL[idx] = (uint8_t)e;
                q.push_back((int)idx);
            }
        }
    for (size_t head = 0; head < q.size(); head++) {
        int idx = q[head];
        int x = idx % WORLD_W, y = idx / WORLD_W;
        int L = blkL[idx];
        if (L <= 1) continue;
        for (int d = 0; d < 4; d++) {
            int nx = x + (d == 0 ? 1 : d == 1 ? -1 : 0);
            int ny = y + (d == 2 ? 1 : d == 3 ? -1 : 0);
            if (nx < 0 || ny < 0 || nx >= WORLD_W || ny >= WORLD_H) continue;
            if (g_blocks[get(nx, ny)].opaque) continue;
            size_t nidx = (size_t)ny * WORLD_W + nx;
            if (blkL[nidx] < L - 1) {
                blkL[nidx] = (uint8_t)(L - 1);
                q.push_back((int)nidx);
            }
        }
    }
}

void World::recomputeLight(int cx, int cy, int r) {
    int x0 = clampi(cx - r, 0, WORLD_W - 1), x1 = clampi(cx + r, 0, WORLD_W - 1);
    int y0 = clampi(cy - r, 0, WORLD_H - 1), y1 = clampi(cy + r, 0, WORLD_H - 1);
    for (int x = x0; x <= x1; x++) topOpaqueAt(x);

    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    std::vector<int> q;
    q.reserve((size_t)w * h);

    // 清零区域
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            size_t idx = (size_t)y * WORLD_W + x;
            skyL[idx] = 0;
            blkL[idx] = 0;
        }

    auto inRegion = [&](int x, int y) { return x >= x0 && x <= x1 && y >= y0 && y <= y1; };

    if (netherMode) {
        // 下界：区域内非实心格一律环境光
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++)
                if (!g_blocks[get(x, y)].opaque)
                    skyL[(size_t)y * WORLD_W + x] = (uint8_t)NETHER_AMBIENT;
    } else {
        // 天空光种子
        for (int x = x0; x <= x1; x++) {
            int t = topOpaqueAt(x);
            for (int y = y0; y <= std::min(y1, t - 1); y++) {
                if (y < 0) continue;
                size_t idx = (size_t)y * WORLD_W + x;
                skyL[idx] = 15;
                q.push_back((int)idx);
            }
        }
    }
    // 边界种子（区域外的光流入）
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            if (inRegion(x, y) && (x == x0 || x == x1 || y == y0 || y == y1)) {
                size_t idx = (size_t)y * WORLD_W + x;
                for (int d = 0; d < 4; d++) {
                    int nx = x + (d == 0 ? 1 : d == 1 ? -1 : 0);
                    int ny = y + (d == 2 ? 1 : d == 3 ? -1 : 0);
                    if (inRegion(nx, ny)) continue;
                    if (nx < 0 || ny < 0 || nx >= WORLD_W || ny >= WORLD_H) continue;
                    size_t oidx = (size_t)ny * WORLD_W + nx;
                    if (!netherMode && skyL[oidx] > 1 && !g_blocks[get(nx, ny)].opaque) {
                        int v = skyL[oidx] - 1;
                        if (v > skyL[idx]) { skyL[idx] = (uint8_t)v; q.push_back((int)idx); }
                    }
                    if (blkL[oidx] > 1 && !g_blocks[get(nx, ny)].opaque) {
                        int v = blkL[oidx] - 1;
                        if (v > blkL[idx]) { blkL[idx] = (uint8_t)v; q.push_back((int)idx); }
                    }
                }
            }
        }
    }
    // 发光体种子
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            size_t idx = (size_t)y * WORLD_W + x;
            int e = emitsLight(get(x, y), meta[idx]);
            if (e > blkL[idx]) { blkL[idx] = (uint8_t)e; q.push_back((int)idx); }
        }

    // BFS（两种光共用队列，值即对应地图）
    for (size_t head = 0; head < q.size(); head++) {
        int idx = q[head];
        int x = idx % WORLD_W, y = idx / WORLD_W;
        // 判断该格子当前是天空光还是方块光主导：分别处理太复杂，
        // 这里用统一 BFS：对邻居同时尝试 skyL/blkL 更新
        int sky = skyL[idx], blk = blkL[idx];
        for (int d = 0; d < 4; d++) {
            int nx = x + (d == 0 ? 1 : d == 1 ? -1 : 0);
            int ny = y + (d == 2 ? 1 : d == 3 ? -1 : 0);
            if (!inRegion(nx, ny)) continue;
            if (g_blocks[get(nx, ny)].opaque) continue;
            size_t nidx = (size_t)ny * WORLD_W + nx;
            if (sky > 1 && skyL[nidx] < sky - 1) {
                skyL[nidx] = (uint8_t)(sky - 1);
                q.push_back((int)nidx);
            }
            if (blk > 1 && blkL[nidx] < blk - 1) {
                blkL[nidx] = (uint8_t)(blk - 1);
                q.push_back((int)nidx);
            }
        }
    }
}

int World::lightAtForRender(int x, int y) const {
    // 返回 (sky, blk) 中各自与邻居的最大值（编码到高位）
    int sky = 0, blk = 0;
    auto take = [&](int xx, int yy) {
        if (xx < 0 || yy < 0 || xx >= WORLD_W || yy >= WORLD_H) return;
        sky = std::max(sky, (int)skyL[(size_t)yy * WORLD_W + xx]);
        blk = std::max(blk, (int)blkL[(size_t)yy * WORLD_W + xx]);
    };
    take(x, y);
    take(x - 1, y); take(x + 1, y); take(x, y - 1); take(x, y + 1);
    return (sky << 8) | blk;
}

bool World::isWaterSourceLike(int x, int y) const {
    return get(x, y) == B_WATER && getMeta(x, y) >= 7;
}

// ================= 流体 =================
void World::pushWater(int x, int y) {
    if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return;
    if (qWater.size() > 300000) return;
    qWater.push_back(y * WORLD_W + x);
}
void World::pushLava(int x, int y) {
    if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return;
    if (qLava.size() > 300000) return;
    qLava.push_back(y * WORLD_W + x);
}

void World::wakeFluidNeighbors(int x, int y) {
    for (int d = 0; d < 4; d++) {
        int nx = x + (d == 0 ? 1 : d == 1 ? -1 : 0);
        int ny = y + (d == 2 ? 1 : d == 3 ? -1 : 0);
        int b = get(nx, ny);
        if (b == B_WATER) pushWater(nx, ny);
        else if (b == B_LAVA) pushLava(nx, ny);
    }
}

static void flowFluid(World& w, int x, int y, bool isWater) {
    int self = isWater ? B_WATER : B_LAVA;
    int other = isWater ? B_LAVA : B_WATER;
    int cur = w.get(x, y);
    if (cur != self) return;
    int L = w.getMeta(x, y);
    if (L <= 0) L = 8;

    // 与另一种流体接触 -> 黑曜石（致敬 MC：水浇岩浆）
    for (int d = 0; d < 4; d++) {
        int nx = x + (d == 0 ? 1 : d == 1 ? -1 : 0);
        int ny = y + (d == 2 ? 1 : d == 3 ? -1 : 0);
        if (w.get(nx, ny) == other) {
            if (isWater) {
                w.setBlock(nx, ny, B_OBSIDIAN, 0);
            } else {
                w.setBlock(x, y, B_OBSIDIAN, 0);
                return;
            }
        }
    }

    // 向下流动
    int below = w.get(x, y + 1);
    if (below == B_AIR) {
        w.setBlock(x, y + 1, self, 7);
    } else if (below != self && g_blocks[below].solid) {
        // 水平蔓延
        if (L > 1) {
            for (int s = -1; s <= 1; s += 2) {
                int nx = x + s;
                if (w.get(nx, y) == B_AIR)
                    w.setBlock(nx, y, self, L - 1);
            }
        }
    }

    // 衰减（非源）
    if (L < 8) {
        bool feed = false;
        if (w.get(x, y - 1) == self) feed = true;
        for (int d = 0; d < 4 && !feed; d++) {
            int nx = x + (d == 0 ? 1 : d == 1 ? -1 : 0);
            int ny = y + (d == 2 ? 1 : d == 3 ? -1 : 0);
            if (w.get(nx, ny) == self && w.getMeta(nx, ny) > L) feed = true;
        }
        if (!feed) {
            if (L > 1) {
                w.setMeta(x, y, L - 1);
                if (isWater) w.pushWater(x, y); else w.pushLava(x, y);
            } else {
                w.setBlock(x, y, B_AIR, 0);
                w.wakeFluidNeighbors(x, y);
            }
        }
    }
}

void World::updateFluids(int budget) {
    fluidTickCounter++;
    bool doLava = (fluidTickCounter % 3 == 0);

    int wb = budget;
    while (qWaterHead < qWater.size() && wb-- > 0) {
        int idx = qWater[qWaterHead++];
        flowFluid(*this, idx % WORLD_W, idx / WORLD_W, true);
    }
    if (doLava) {
        int lb = budget / 3;
        while (qLavaHead < qLava.size() && lb-- > 0) {
            int idx = qLava[qLavaHead++];
            flowFluid(*this, idx % WORLD_W, idx / WORLD_W, false);
        }
    }
    if (qWaterHead == qWater.size()) { qWater.clear(); qWaterHead = 0; }
    if (qLavaHead == qLava.size()) { qLava.clear(); qLavaHead = 0; }
    if (qWater.size() > 250000) { qWater.clear(); qWaterHead = 0; }
    if (qLava.size() > 250000) { qLava.clear(); qLavaHead = 0; }
}

// ================= 爆炸 =================
void World::explode(float cx, float cy, float radius,
                    const std::function<void(int, int, int)>& onGone) {
    int r = (int)std::ceil(radius);
    int x0 = clampi((int)cx - r, 0, WORLD_W - 1), x1 = clampi((int)cx + r, 0, WORLD_W - 1);
    int y0 = clampi((int)cy - r, 0, WORLD_H - 1), y1 = clampi((int)cy + r, 0, WORLD_H - 1);

    std::vector<int> destroyed;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            int cur = get(x, y);
            if (cur == B_AIR || cur == B_BEDROCK || cur == B_NETHER_PORTAL) continue;
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            float d = std::sqrt(dx * dx + dy * dy);
            if (d > radius) continue;
            float p = 1.0f - d / radius;
            bool destroy = (d < radius * 0.68f) || (chance(p * 1.5f));
            if (destroy) {
                setRaw(x, y, B_AIR, 0);
                if (onGone) onGone(x, y, cur);
                destroyed.push_back(y * WORLD_W + x);
            }
        }

    for (int idx : destroyed) {
        int x = idx % WORLD_W, y = idx / WORLD_W;
        wakeFluidNeighbors(x, y);
    }
    recomputeLight((int)cx, (int)cy, r + 20);
}

// ================= 随机刻 =================
void World::randomTick() {
    for (int i = 0; i < 30; i++) {
        int x = grndInt(this, WORLD_W);
        int y = surfaceY(x);
        if (y < 0 || get(x, y) != B_GRASS) continue;
        for (int s = -1; s <= 1; s += 2) {
            int nx = x + s;
            if (nx < 0 || nx >= WORLD_W) continue;
            if (get(nx, y) == B_DIRT && get(nx, y - 1) == B_AIR && grndInt(this, 100) < 22)
                setBlock(nx, y, B_GRASS, 0);
        }
    }
}
