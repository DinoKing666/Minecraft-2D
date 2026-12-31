// defs.cpp - 方块/物品/配方/战利品/生物 数据表实现
#include "defs.h"
#include <cstdio>
#include <cstring>

// ================= 方块表 =================
BlockDef g_blocks[B_COUNT] = {
    // name              hard  tool        tier drop            dc light opaq solid fluid grav plant color
    /*B_AIR*/        {"空气",     -1, TC_NONE,     0, -1,          0, 0, false, false, false, false, false, rgb(0,0,0)},
    /*B_DIRT*/        {"土块",     0.6f, TC_SHOVEL,   0, B_DIRT,       1, 0, true,  true,  false, false, false, rgb(134,96,67)},
    /*B_GRASS*/       {"草方块",   0.7f, TC_SHOVEL,   0, B_DIRT,       1, 0, true,  true,  false, false, false, rgb(106,170,64)},
    /*B_STONE*/       {"石头",     3.0f, TC_PICKAXE,  1, B_COBBLE,     1, 0, true,  true,  false, false, false, rgb(127,127,127)},
    /*B_COBBLE*/      {"圆石",     3.2f, TC_PICKAXE,  1, B_COBBLE,     1, 0, true,  true,  false, false, false, rgb(118,118,118)},
    /*B_SAND*/        {"沙子",     0.5f, TC_SHOVEL,   0, B_SAND,       1, 0, true,  true,  false, true,  false, rgb(222,213,163)},
    /*B_SANDSTONE*/   {"砂岩",     3.0f, TC_PICKAXE,  1, B_SANDSTONE,  1, 0, true,  true,  false, false, false, rgb(216,208,156)},
    /*B_LOG*/         {"原木",     1.6f, TC_AXE,      0, B_LOG,        1, 0, true,  true,  false, false, false, rgb(108,84,52)},
    /*B_LEAVES*/      {"树叶",     0.25f,TC_NONE,     0, -1,          0, 0, false, true,  false, false, false, rgb(76,142,52)},
    /*B_PLANKS*/      {"木板",     1.2f, TC_AXE,      0, B_PLANKS,     1, 0, true,  true,  false, false, false, rgb(168,134,80)},
    /*B_WATER*/       {"水",      -1.0f, TC_NONE,     0, -1,          0, 0, false, false, true,  false, false, rgb(52,110,214)},
    /*B_LAVA*/        {"岩浆",    -1.0f, TC_NONE,     0, -1,          0,13, false, false, true,  false, false, rgb(228,106,26)},
    /*B_COAL_ORE*/    {"煤矿石",   4.5f, TC_PICKAXE,  1, I_COAL,       1, 0, true,  true,  false, false, false, rgb(112,112,112)},
    /*B_IRON_ORE*/    {"铁矿石",   5.0f, TC_PICKAXE,  2, B_IRON_ORE,   1, 0, true,  true,  false, false, false, rgb(154,142,130)},
    /*B_GOLD_ORE*/    {"金矿石",   5.5f, TC_PICKAXE,  3, B_GOLD_ORE,   1, 0, true,  true,  false, false, false, rgb(178,156,92)},
    /*B_DIAMOND_ORE*/ {"钻石矿石", 6.0f, TC_PICKAXE,  3, I_DIAMOND,    1, 0, true,  true,  false, false, false, rgb(120,158,166)},
    /*B_BEDROCK*/     {"基岩",    -1.0f, TC_NONE,     0, -1,          0, 0, true,  true,  false, false, false, rgb(60,60,64)},
    /*B_TORCH*/       {"火把",     0.05f,TC_NONE,     0, B_TORCH,      1,14, false, false, false, false, true,  rgb(255,200,80)},
    /*B_TNT*/         {"TNT",      0.1f, TC_NONE,     0, B_TNT,        1, 0, true,  true,  false, false, false, rgb(204,64,52)},
    /*B_CRAFT*/       {"工作台",   1.5f, TC_AXE,      0, B_CRAFT,      1, 0, true,  true,  false, false, false, rgb(146,110,64)},
    /*B_FURNACE*/     {"熔炉",     4.0f, TC_PICKAXE,  1, B_FURNACE,    1, 0, true,  true,  false, false, false, rgb(112,112,112)},
    /*B_GLASS*/       {"玻璃",     0.4f, TC_PICKAXE,  1, B_GLASS,      1, 0, false, true,  false, false, false, rgb(176,224,238)},
    /*B_BRICK*/       {"红砖块",   4.0f, TC_PICKAXE,  1, B_BRICK,      1, 0, true,  true,  false, false, false, rgb(152,84,62)},
    /*B_MOSSY*/       {"苔石砖",   3.5f, TC_PICKAXE,  1, B_MOSSY,      1, 0, true,  true,  false, false, false, rgb(112,128,102)},
    /*B_CHEST*/       {"箱子",     1.8f, TC_AXE,      0, B_CHEST,      1, 0, true,  true,  false, false, false, rgb(154,114,62)},
    /*B_SNOW*/        {"雪块",     0.6f, TC_SHOVEL,   0, B_SNOW,       1, 0, true,  true,  false, false, false, rgb(240,248,255)},
    /*B_ICE*/         {"冰",       0.6f, TC_PICKAXE,  0, -1,          0, 0, false, true,  false, false, false, rgb(158,200,240)},
    /*B_CACTUS*/      {"仙人掌",   0.5f, TC_NONE,     0, B_CACTUS,     1, 0, true,  true,  false, false, false, rgb(88,142,62)},
    /*B_SPAWNER*/     {"刷怪笼",  10.0f, TC_PICKAXE,  3, -1,          0, 2, false, true,  false, false, false, rgb(64,64,74)},
    /*B_FLOWER_R*/    {"花",       0.05f,TC_NONE,     0, B_FLOWER_R,   1, 0, false, false, false, false, true,  rgb(222,64,60)},
    /*B_FLOWER_Y*/    {"蒲公英",   0.05f,TC_NONE,     0, B_FLOWER_Y,   1, 0, false, false, false, false, true,  rgb(240,220,70)},
    /*B_GRAVEL*/      {"沙砾",     0.7f, TC_SHOVEL,   0, B_GRAVEL,     1, 0, true,  true,  false, true,  false, rgb(132,122,112)},
    // ---- 下界 ----
    /*B_NETHERRACK*/  {"下界岩",   0.4f, TC_PICKAXE,  0, B_NETHERRACK, 1, 0, true,  true,  false, false, false, rgb(126,58,52)},
    /*B_NETHER_BRICKS*/{"下界砖块",2.0f, TC_PICKAXE,  1, B_NETHER_BRICKS,1,0, true,  true,  false, false, false, rgb(74,36,40)},
    /*B_GLOWSTONE*/   {"荧石",     0.3f, TC_PICKAXE,  0, I_GLOWSTONE_DUST,2,15, true, true,  false, false, false, rgb(250,200,90)},
    /*B_SOUL_SAND*/   {"灵魂沙",   0.5f, TC_SHOVEL,   0, B_SOUL_SAND,   1, 0, true,  true,  false, false, false, rgb(100,80,62)},
    /*B_MAGMA*/       {"岩浆块",   0.5f, TC_PICKAXE,  0, B_MAGMA,       1, 0, true,  true,  false, false, false, rgb(196,96,32)},
    /*B_NETHER_QUARTZ_ORE*/{"下界石英矿石",3.0f, TC_PICKAXE, 1, I_QUARTZ, 1, 0, true, true, false, false, false, rgb(190,150,140)},
    /*B_NETHER_GOLD_ORE*/{"下界金矿石",   3.0f, TC_PICKAXE,  1, B_NETHER_GOLD_ORE, 1, 0, true, true, false, false, false, rgb(190,150,80)},
    /*B_OBSIDIAN*/    {"黑曜石",   9.0f, TC_PICKAXE,  3, B_OBSIDIAN,    1, 0, true,  true,  false, false, false, rgb(36,26,54)},
    /*B_QUARTZ_BLOCK*/{"石英块",   1.2f, TC_PICKAXE,  1, B_QUARTZ_BLOCK,1, 0, true,  true,  false, false, false, rgb(228,214,204)},
    /*B_NETHER_PORTAL*/{"传送门", -1.0f, TC_NONE,     0, -1,            0, 10, false, false, false, false, false, rgb(140,60,220)},
    /*B_NETHER_WART*/ {"下界疣",   0.05f,TC_NONE,     0, B_NETHER_WART, 1, 0, false, false, false, false, true,  rgb(178,44,52)},
};

// ================= 物品表 =================
static ItemDef toolDef(const char* name, ToolType tt, ToolTier tier, int dmg, int dur, Color c) {
    ItemDef d;
    d.name = name; d.maxStack = 1; d.toolType = tt; d.tier = tier;
    d.damage = dmg; d.durability = dur; d.food = 0;
    d.isBlock = false; d.blockId = -1; d.color = c;
    return d;
}

ItemDef g_items[I_COUNT] = {};
static void initItemTables() {
    static bool done = false;
    if (done) return;
    done = true;

    auto& it = g_items;
    it[I_STICK]         = {"木棍",     64, TT_NONE, TIER_HAND, 0, 0,    0, false, -1, rgb(150,112,62)};
    it[I_COAL]          = {"煤炭",     64, TT_NONE, TIER_HAND, 0, 0,    0, false, -1, rgb(42,42,46)};
    it[I_IRON_INGOT]    = {"铁锭",     64, TT_NONE, TIER_HAND, 0, 0,    0, false, -1, rgb(222,222,226)};
    it[I_GOLD_INGOT]    = {"金锭",     64, TT_NONE, TIER_HAND, 0, 0,    0, false, -1, rgb(250,222,84)};
    it[I_DIAMOND]       = {"钻石",     64, TT_NONE, TIER_HAND, 0, 0,    0, false, -1, rgb(84,232,222)};
    it[I_GUNPOWDER]     = {"火药",     64, TT_NONE, TIER_HAND, 0, 0,    0, false, -1, rgb(126,126,126)};
    it[I_FLINT]         = {"燧石",     64, TT_NONE, TIER_HAND, 0, 0,    0, false, -1, rgb(92,92,98)};
    it[I_FLINT_STEEL]   = {"打火石",    1, TT_FLINT_STEEL, TIER_HAND, 1, 64, 0, false, -1, rgb(182,182,192)};
    it[I_APPLE]         = {"苹果",     64, TT_NONE, TIER_HAND, 0, 0,    4, false, -1, rgb(222,54,52)};
    it[I_RAW_BEEF]      = {"生牛肉",   64, TT_NONE, TIER_HAND, 0, 0,    3, false, -1, rgb(228,124,124)};
    it[I_COOKED_BEEF]   = {"牛排",     64, TT_NONE, TIER_HAND, 0, 0,    8, false, -1, rgb(164,92,52)};
    it[I_ROTTEN_FLESH]  = {"腐肉",     64, TT_NONE, TIER_HAND, 0, 0,    2, false, -1, rgb(134,124,64)};
    // 下界物品
    it[I_QUARTZ]        = {"下界石英",   64, TT_NONE, TIER_HAND, 0, 0,    0, false, -1, rgb(230,220,210)};
    it[I_GLOWSTONE_DUST]= {"荧石粉",     64, TT_NONE, TIER_HAND, 0, 0,    0, false, -1, rgb(250,210,100)};
    it[I_BLAZE_ROD]     = {"烈焰棒",     64, TT_NONE, TIER_HAND, 0, 0,    0, false, -1, rgb(250,180,60)};
    it[I_GHAST_TEAR]    = {"恶魂之泪",   64, TT_NONE, TIER_HAND, 0, 0,    0, false, -1, rgb(236,196,224)};

    // 工具：木/石/铁/钻石
    const char* matName[4] = {"木", "石", "铁", "钻石"};
    Color matColor[4] = {rgb(168,134,80), rgb(140,140,140), rgb(222,222,226), rgb(100,230,220)};
    int dur[4] = {60, 132, 251, 1562};
    int tierOf[4] = {TIER_WOOD, TIER_STONE, TIER_IRON, TIER_DIAMOND};
    int dmgTool[4] = {2, 3, 4, 5};
    int dmgSword[4] = {4, 5, 6, 7};
    for (int m = 0; m < 4; m++) {
        int base = I_W_PICK + m * 4;
        it[base + 0]     = toolDef((std::string(matName[m]) + "镐").c_str(), TT_PICKAXE, (ToolTier)tierOf[m], dmgTool[m], dur[m], matColor[m]);
        it[base + 1]     = toolDef((std::string(matName[m]) + "斧").c_str(), TT_AXE,     (ToolTier)tierOf[m], dmgTool[m], dur[m], matColor[m]);
        it[base + 2]     = toolDef((std::string(matName[m]) + "锹").c_str(), TT_SHOVEL,  (ToolTier)tierOf[m], dmgTool[m], dur[m], matColor[m]);
        it[base + 3]     = toolDef((std::string(matName[m]) + "剑").c_str(), TT_SWORD,   (ToolTier)tierOf[m], dmgSword[m], dur[m], matColor[m]);
    }

    // 方块类物品：让 isBlock 指向对应方块
    for (int b = 1; b < B_COUNT; b++) {
        // 找到与该方块同名的物品槽位不存在时，方块物品直接用方块 ID 表示
        // （本游戏中方块物品 ID == 方块 ID，见 canPlaceAsItem）
    }
}

// 方块作为物品时，物品 ID 即方块 ID（< B_COUNT）。
// g_items 只为 >= B_COUNT 的物品定义属性；方块物品的属性由 blockAsItemDef 提供。
static ItemDef g_blockItemFallback[B_COUNT];

bool initItemDefsOnce() {
    initItemTables();
    for (int b = 0; b < B_COUNT; b++) {
        ItemDef& d = g_blockItemFallback[b];
        d.name = g_blocks[b].name;
        d.maxStack = 64;
        d.toolType = TT_NONE;
        d.tier = TIER_HAND;
        d.damage = 1;
        d.durability = 0;
        d.food = 0;
        d.isBlock = true;
        d.blockId = b;
        d.color = g_blocks[b].color;
    }
    return true;
}

// 统一的物品定义访问：方块物品 ID < B_COUNT 用 fallback 表
static bool s_inited = initItemDefsOnce();
inline bool ensureInit() { return s_inited; }

int maxStackOf(int itemId) { return getItemDef(itemId).maxStack; }

ItemDef getItemDef(int itemId) {
    ensureInit();
    if (itemId >= 0 && itemId < B_COUNT) return g_blockItemFallback[itemId];
    if (itemId >= B_COUNT && itemId < I_COUNT) return g_items[itemId];
    static ItemDef none = {"未知物品", 64, TT_NONE, TIER_HAND, 0, 0, 0, false, -1, rgb(255,0,255)};
    return none;
}

bool itemIsBlock(int itemId) { return itemId >= 0 && itemId < B_COUNT; }
int itemBlockId(int itemId) { return (itemId >= 0 && itemId < B_COUNT) ? itemId : -1; }

// ================= 配方表 =================
std::vector<Recipe> g_recipes;

static Recipe shaped(const char* out, int outItem, int outCount,
                     const char* p0, const char* p1, const char* p2,
                     int kc0, int ki0, int kc1 = 0, int ki1 = 0) {
    Recipe r{};
    r.outId = out; r.outItem = outItem; r.outCount = outCount;
    r.shaped = true;
    const char* rows[3] = {p0, p1, p2};
    for (int i = 0; i < 3; i++) {
        size_t len = strlen(rows[i]);
        for (int j = 0; j < 3; j++)
            r.pattern[i][j] = ((int)j < (int)len) ? rows[i][j] : ' ';
    }
    r.keyN = 0;
    if (kc0) { r.keyChar[r.keyN] = kc0; r.keyItem[r.keyN] = ki0; r.keyN++; }
    if (kc1) { r.keyChar[r.keyN] = kc1; r.keyItem[r.keyN] = ki1; r.keyN++; }
    return r;
}

static Recipe shapeless(const char* out, int outItem, int outCount,
                        int id0, int c0, int id1 = 0, int c1 = 0) {
    Recipe r{};
    r.outId = out; r.outItem = outItem; r.outCount = outCount;
    r.shaped = false;
    r.shapelessN = 0;
    if (id0) { r.shapelessId[r.shapelessN] = id0; r.shapelessCount[r.shapelessN] = c0; r.shapelessN++; }
    if (id1) { r.shapelessId[r.shapelessN] = id1; r.shapelessCount[r.shapelessN] = c1; r.shapelessN++; }
    return r;
}

void initRecipes() {
    if (!g_recipes.empty()) return;

    g_recipes.push_back(shapeless("木板", B_PLANKS, 4, B_LOG, 1));
    g_recipes.push_back(shaped("木棍", I_STICK, 4, "A", "A", "   ", 'A', B_PLANKS));
    g_recipes.push_back(shaped("工作台", B_CRAFT, 1, "AA", "AA", "   ", 'A', B_PLANKS));
    g_recipes.push_back(shaped("火把", B_TORCH, 4, "A", "B", "   ", 'A', I_COAL, 'B', I_STICK));
    g_recipes.push_back(shaped("熔炉", B_FURNACE, 1, "AAA", "A A", "AAA", 'A', B_COBBLE));
    g_recipes.push_back(shaped("箱子", B_CHEST, 1, "AAA", "A A", "AAA", 'A', B_PLANKS));
    g_recipes.push_back(shapeless("TNT", B_TNT, 1, I_GUNPOWDER, 5, B_SAND, 4));
    g_recipes.push_back(shapeless("打火石", I_FLINT_STEEL, 1, I_IRON_INGOT, 1, I_FLINT, 1));
    g_recipes.push_back(shaped("红砖块", B_BRICK, 4, "AA", "AA", "   ", 'A', B_BRICK));
    // 下界
    g_recipes.push_back(shapeless("荧石", B_GLOWSTONE, 1, I_GLOWSTONE_DUST, 4));
    g_recipes.push_back(shapeless("石英块", B_QUARTZ_BLOCK, 1, I_QUARTZ, 4));

    // 工具（4 种材质）
    const int mats[4] = {B_PLANKS, B_COBBLE, I_IRON_INGOT, I_DIAMOND};
    const char* tname[4] = {"木", "石", "铁", "钻石"};
    for (int m = 0; m < 4; m++) {
        int M = mats[m];
        char nm[32];
        snprintf(nm, sizeof(nm), "%s镐", tname[m]);
        g_recipes.push_back(shaped(nm, I_W_PICK + m * 4 + 0, 1, "AAA", " B ", " B ", 'A', M, 'B', I_STICK));
        snprintf(nm, sizeof(nm), "%s斧", tname[m]);
        g_recipes.push_back(shaped(nm, I_W_PICK + m * 4 + 1, 1, "AA", "AB", " B", 'A', M, 'B', I_STICK));
        snprintf(nm, sizeof(nm), "%s锹", tname[m]);
        g_recipes.push_back(shaped(nm, I_W_PICK + m * 4 + 2, 1, "A", "B", "B", 'A', M, 'B', I_STICK));
        snprintf(nm, sizeof(nm), "%s剑", tname[m]);
        g_recipes.push_back(shaped(nm, I_W_PICK + m * 4 + 3, 1, "A", "A", "B", 'A', M, 'B', I_STICK));
    }
}

// 在合成网格（gridSize x gridSize，行主序）中匹配配方
// 返回配方索引，-1 表示无匹配；used 为消耗的格子物品计数（按网格位置）
int matchRecipe(const Slot* grid, int gridSize, int* outItem, int* outCount) {
    initRecipes();
    int n = gridSize * gridSize;

    if (gridSize == 2 || gridSize == 3) {
        for (size_t ri = 0; ri < g_recipes.size(); ri++) {
            const Recipe& r = g_recipes[ri];
            if (r.shaped) {
                // 计算图案包围盒
                int minR = 3, maxR = -1, minC = 3, maxC = -1;
                for (int i = 0; i < 3; i++)
                    for (int j = 0; j < 3; j++)
                        if (r.pattern[i][j] != ' ') {
                            minR = std::min(minR, i); maxR = std::max(maxR, i);
                            minC = std::min(minC, j); maxC = std::max(maxC, j);
                        }
                if (maxR < 0) continue;
                int pw = maxC - minC + 1, ph = maxR - minR + 1;
                if (pw > gridSize || ph > gridSize) continue;
                // 尝试所有偏移
                for (int or_ = 0; or_ + ph <= gridSize; or_++)
                    for (int oc = 0; oc + pw <= gridSize; oc++) {
                        bool ok = true;
                        for (int i = 0; i < ph && ok; i++)
                            for (int j = 0; j < pw && ok; j++) {
                                char ch = r.pattern[minR + i][minC + j];
                                const Slot& s = grid[(or_ + i) * gridSize + (oc + j)];
                                if (ch == ' ') {
                                    ok = s.empty();
                                } else {
                                    int want = -1;
                                    for (int k = 0; k < r.keyN; k++)
                                        if (r.keyChar[k] == ch) { want = r.keyItem[k]; break; }
                                    ok = (!s.empty() && s.itemId == want);
                                }
                            }
                        if (ok) {
                            // 包围盒之外必须全为空（防止多余物品被忽略）
                            bool clean = true;
                            for (int i = 0; i < gridSize && clean; i++)
                                for (int j = 0; j < gridSize && clean; j++) {
                                    bool inBox = (i >= or_ && i < or_ + ph && j >= oc && j < oc + pw);
                                    if (!inBox && !grid[i * gridSize + j].empty()) clean = false;
                                }
                            if (clean) { *outItem = r.outItem; *outCount = r.outCount; return (int)ri; }
                        }
                    }
            } else {
                // 无序：统计网格内容
                int counts[16] = {0};
                int distinct = 0;
                int ids[16];
                for (int i = 0; i < n; i++) {
                    const Slot& s = grid[i];
                    if (s.empty()) continue;
                    bool found = false;
                    for (int k = 0; k < distinct; k++)
                        if (ids[k] == s.itemId) { counts[k] += s.count; found = true; break; }
                    if (!found && distinct < 16) { ids[distinct] = s.itemId; counts[distinct] = s.count; distinct++; }
                }
                if (distinct != r.shapelessN) continue;
                bool ok = true;
                for (int k = 0; k < r.shapelessN && ok; k++) {
                    bool found = false;
                    for (int d = 0; d < distinct; d++)
                        if (ids[d] == r.shapelessId[k]) {
                            if (counts[d] < r.shapelessCount[k]) { ok = false; }
                            found = true;
                            break;
                        }
                    if (!found) ok = false;
                }
                if (ok) { *outItem = r.outItem; *outCount = r.outCount; return (int)ri; }
            }
        }
    }
    return -1;
}

// ================= 熔炼 =================
std::vector<SmeltEntry> g_smelting = {
    {B_IRON_ORE, I_IRON_INGOT},
    {B_GOLD_ORE, I_GOLD_INGOT},
    {B_SAND, B_GLASS},
    {B_COBBLE, B_STONE},
    {I_RAW_BEEF, I_COOKED_BEEF},
    {B_NETHER_GOLD_ORE, I_GOLD_INGOT},
};

int smeltOutput(int inputId) {
    for (const auto& e : g_smelting)
        if (e.input == inputId) return e.output;
    return -1;
}

int fuelBurnTime(int itemId) {
    switch (itemId) {
        case I_COAL: return 80;
        case B_LOG: return 12;
        case B_PLANKS: return 8;
        case I_STICK: return 3;
        case B_CRAFT: return 8;
        default: return 0;
    }
}

// ================= 战利品 =================
std::vector<LootEntry> g_lootTable = {
    {I_IRON_INGOT, 1, 3, 20},
    {I_GOLD_INGOT, 1, 2, 10},
    {I_DIAMOND, 1, 2, 5},
    {B_TNT, 1, 3, 15},
    {B_TORCH, 4, 10, 20},
    {I_APPLE, 2, 5, 15},
    {I_FLINT_STEEL, 1, 1, 8},
    {I_COOKED_BEEF, 1, 3, 12},
};

void rollLoot(int& outId, int& outCount) {
    float total = 0;
    for (const auto& e : g_lootTable) total += e.weight;
    float pick = randf() * total;
    for (const auto& e : g_lootTable) {
        pick -= e.weight;
        if (pick <= 0) {
            outId = e.itemId;
            outCount = randInt(e.lo, e.hi);
            return;
        }
    }
    outId = I_APPLE; outCount = 1;
}

// ================= 生物表 =================
MobDef g_mobs[MT_COUNT] = {
    /*NONE*/       {"?",        0, 0, 0,    false, false, -1, 0, 0, 0, 0},
    /*ZOMBIE*/     {"僵尸",     20, 3, 2.0f, true,  true,  I_ROTTEN_FLESH, 0, 2, 0.6f, 1.8f},
    /*CREEPER*/    {"苦力怕",   20, 0, 2.2f, true,  false, I_GUNPOWDER,    0, 2, 0.6f, 1.7f},
    /*SPIDER*/     {"蜘蛛",     16, 2, 3.0f, true,  false, -1,             0, 0, 1.0f, 0.8f},
    /*SLIME_BIG*/  {"史莱姆",   16, 2, 1.6f, true,  false, -1,             0, 0, 1.0f, 1.0f},
    /*SLIME_SMALL*/{"小史莱姆",  6, 1, 2.4f, true,  false, -1,             0, 0, 0.5f, 0.5f},
    /*PIG*/        {"猪",      10, 0, 1.2f, false, false, I_RAW_BEEF,     1, 3, 0.9f, 0.8f},
    /*COW*/        {"牛",      10, 0, 1.1f, false, false, I_RAW_BEEF,     1, 3, 1.0f, 1.2f},
    /*VILLAGER*/   {"村民",     20, 0, 1.0f, false, false, -1,             0, 0, 0.6f, 1.8f},
    /*BLAZE*/      {"烈焰人",   20, 4, 1.6f, true,  false, I_BLAZE_ROD,    1, 2, 0.7f, 1.3f},
    /*MAGMA_CUBE*/ {"岩浆怪",   16, 3, 1.5f, true,  false, -1,             0, 0, 0.9f, 0.9f},
    /*GHAST*/      {"恶魂",     10, 0, 1.0f, true,  false, I_GHAST_TEAR,   0, 1, 1.3f, 1.5f},
};
