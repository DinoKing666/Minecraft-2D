// defs.h - 游戏核心定义：方块、物品、配方、熔炼、战利品表
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "common.h"

// ================= 世界常量 =================
static const int WORLD_W = 1024;        // 世界宽（方块）
static const int WORLD_H = 256;         // 世界高（方块）
static const int BS = 32;               // 每个方块渲染像素
static const int TEX = 32;              // 纹理边长（16x16 逻辑像素 x2）
static const int INV_SIZE = 36;         // 背包格子数（含快捷栏）
static const int HOTBAR = 9;
static const int DAY_LENGTH_MS = 12 * 60 * 1000;  // 一个昼夜 12 分钟

// ================= 方块 ID =================
enum BlockID : uint8_t {
    B_AIR = 0,
    B_DIRT, B_GRASS, B_STONE, B_COBBLE, B_SAND, B_SANDSTONE,
    B_LOG, B_LEAVES, B_PLANKS,
    B_WATER, B_LAVA,
    B_COAL_ORE, B_IRON_ORE, B_GOLD_ORE, B_DIAMOND_ORE, B_BEDROCK,
    B_TORCH, B_TNT, B_CRAFT, B_FURNACE, B_GLASS,
    B_BRICK, B_MOSSY, B_CHEST,
    B_SNOW, B_ICE, B_CACTUS, B_SPAWNER,
    B_FLOWER_R, B_FLOWER_Y, B_GRAVEL,
    // ---- 下界 ----
    B_NETHERRACK, B_NETHER_BRICKS, B_GLOWSTONE, B_SOUL_SAND, B_MAGMA,
    B_NETHER_QUARTZ_ORE, B_NETHER_GOLD_ORE, B_OBSIDIAN, B_QUARTZ_BLOCK,
    B_NETHER_PORTAL, B_NETHER_WART,
    B_COUNT
};

// ================= 物品 ID（方块之后的连续 ID） =================
enum ItemID : int {
    I_STICK = B_COUNT,
    I_COAL, I_IRON_INGOT, I_GOLD_INGOT, I_DIAMOND,
    I_GUNPOWDER, I_FLINT, I_FLINT_STEEL,
    I_APPLE, I_RAW_BEEF, I_COOKED_BEEF, I_ROTTEN_FLESH,
    // 工具：4 材质 x 4 种类
    I_W_PICK, I_W_AXE, I_W_SHOVEL, I_W_SWORD,
    I_S_PICK, I_S_AXE, I_S_SHOVEL, I_S_SWORD,
    I_I_PICK, I_I_AXE, I_I_SHOVEL, I_I_SWORD,
    I_D_PICK, I_D_AXE, I_D_SHOVEL, I_D_SWORD,
    // ---- 下界物品 ----
    I_QUARTZ, I_GLOWSTONE_DUST, I_BLAZE_ROD, I_GHAST_TEAR,
    I_COUNT
};

// ================= 方块属性 =================
enum ToolClass : uint8_t { TC_NONE = 0, TC_SHOVEL, TC_AXE, TC_PICKAXE };

struct BlockDef {
    const char* name;       // 中文名（UTF-8）
    float hardness;         // 空手挖掘秒数（<0 = 不可破坏）
    ToolClass tool;         // 最佳工具类型
    int requireTier;        // 掉落所需工具等级 0=空手 1=木 2=石 3=铁
    int dropItem;           // 掉落物 ID（-1 = 不掉落）
    int dropCount;
    uint8_t light;          // 发光等级 0-15
    bool opaque;            // 是否阻挡光线/视线
    bool solid;             // 是否碰撞实体
    bool fluid;             // 是否为流体
    bool gravity;           // 是否受重力下落
    bool plant;             // 植物（可踩坏？这里仅装饰）
    Color color;            // 纹理基色/粒子颜色
};

extern BlockDef g_blocks[B_COUNT];

inline bool isOpaque(int id) { return g_blocks[id].opaque; }
inline bool isSolid(int id) { return g_blocks[id].solid; }
inline bool isFluid(int id) { return g_blocks[id].fluid; }
inline bool isBreakable(int id) { return g_blocks[id].hardness >= 0 && id != B_AIR; }

// ================= 物品属性 =================
enum ToolType : uint8_t { TT_NONE = 0, TT_PICKAXE, TT_AXE, TT_SHOVEL, TT_SWORD, TT_FLINT_STEEL };
enum ToolTier : int { TIER_HAND = 0, TIER_WOOD = 1, TIER_STONE = 2, TIER_IRON = 3, TIER_DIAMOND = 4 };

struct ItemDef {
    const char* name;       // 中文名
    int maxStack;
    ToolType toolType;
    ToolTier tier;          // 工具等级（也用于 requireTier 比较）
    int damage;             // 武器伤害
    int durability;         // 耐久（0 = 无）
    int food;               // 食物值（0 = 非食物）
    bool isBlock;           // 是否为可放置方块
    int blockId;            // 对应方块（isBlock 时有效）
    Color color;            // 图标基色
};

extern ItemDef g_items[I_COUNT];

// 统一访问物品定义（方块物品 ID < B_COUNT，工具等 >= B_COUNT）
ItemDef getItemDef(int itemId);
bool itemIsBlock(int itemId);
int itemBlockId(int itemId);
int maxStackOf(int itemId);

// 工具挖掘速度倍率（对正确类型的方块）
inline float toolSpeedMult(int itemId) {
    const ItemDef& d = getItemDef(itemId);
    if (d.toolType == TT_NONE) return 1.0f;
    switch (d.tier) {
        case TIER_WOOD: return 2.0f;
        case TIER_STONE: return 4.0f;
        case TIER_IRON: return 6.0f;
        case TIER_DIAMOND: return 8.0f;
        default: return 1.0f;
    }
}

// 工具类型与方块工具类别是否匹配（两个枚举值不同，必须映射）
inline bool toolMatchesClass(int toolType, ToolClass tc) {
    switch (tc) {
        case TC_SHOVEL: return toolType == TT_SHOVEL;
        case TC_AXE: return toolType == TT_AXE;
        case TC_PICKAXE: return toolType == TT_PICKAXE;
        default: return false;
    }
}

// ================= 配方 =================
struct Recipe {
    const char* outId;          // 输出物品名（用于显示，实际用 outItem）
    int outItem, outCount;
    bool shaped;
    // 有序配方：pattern 行（空格=空），keys[i] 为字符对应的物品
    char pattern[3][3];
    int keyChar[4];             // 'A'..'D'
    int keyItem[4];
    int keyN;
    // 无序配方
    int shapelessId[4];
    int shapelessCount[4];
    int shapelessN;
};

extern std::vector<Recipe> g_recipes;
void initRecipes();
// 在合成网格中匹配配方，返回配方索引或 -1
int matchRecipe(const Slot* grid, int gridSize, int* outItem, int* outCount);

// 熔炼：输入 -> 输出
struct SmeltEntry { int input, output; };
extern std::vector<SmeltEntry> g_smelting;
int smeltOutput(int inputId);

// 燃料：物品 -> 燃烧秒数
int fuelBurnTime(int itemId);

// ================= 战利品表（地牢箱子） =================
struct LootEntry { int itemId; int lo, hi; float weight; };
extern std::vector<LootEntry> g_lootTable;
void rollLoot(int& outId, int& outCount);

// ================= 生物定义 =================
enum MobType : uint8_t {
    MT_NONE = 0,
    MT_ZOMBIE, MT_CREEPER, MT_SPIDER, MT_SLIME_BIG, MT_SLIME_SMALL,
    MT_PIG, MT_COW, MT_VILLAGER,
    MT_BLAZE, MT_MAGMA_CUBE, MT_GHAST,
    MT_COUNT
};

struct MobDef {
    const char* name;
    int health;
    int damage;          // 接触伤害
    float speed;         // 移动速度（方块/秒）
    bool hostile;
    bool burnsInDay;     // 白天阳光下燃烧
    int dropId;          // 主要掉落
    int dropLo, dropHi;
    float width, height; // 碰撞盒（方块单位）
};

extern MobDef g_mobs[MT_COUNT];
