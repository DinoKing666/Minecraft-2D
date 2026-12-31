// world.h - 世界：数据、生成、光照、流体、爆炸
#pragma once
#include <vector>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include "defs.h"

static const int NETHER_AMBIENT = 4;   // 下界环境光等级（无天空光时的基础亮度）

class World {
public:
    std::vector<uint8_t> id;    // 方块 ID
    std::vector<uint8_t> meta;  // 元数据：流体等级 1-7、8=源；熔炉燃烧位等
    std::vector<uint8_t> skyL;  // 天空光 0-15
    std::vector<uint8_t> blkL;  // 方块光 0-15
    std::vector<int> topOpaque; // 每列第一个不透明方块 y（缓存）
    std::vector<bool> topDirty;

    // 箱子内容：key = y*WORLD_W+x
    std::unordered_map<uint32_t, std::vector<Slot>> chests;

    uint32_t seed = 0;
    int spawnX = WORLD_W / 2, spawnY = 100;
    uint32_t genRng = 12345;

    bool netherMode = false;   // 下界维度：无天空光，全域恒定环境光

    // 流体活动队列（存 y*W+x）
    std::vector<int> qWater, qLava;
    size_t qWaterHead = 0, qLavaHead = 0;
    int fluidTickCounter = 0;

    World();

    // ---------- 访问 ----------
    inline int get(int x, int y) const {
        if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return B_BEDROCK;
        return id[(size_t)y * WORLD_W + x];
    }
    inline int getMeta(int x, int y) const {
        if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return 0;
        return meta[(size_t)y * WORLD_W + x];
    }
    inline void setRaw(int x, int y, int id_, int meta_) {
        if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return;
        id[(size_t)y * WORLD_W + x] = (uint8_t)id_;
        meta[(size_t)y * WORLD_W + x] = (uint8_t)meta_;
    }
    inline void setMeta(int x, int y, int meta_) {
        if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return;
        meta[(size_t)y * WORLD_W + x] = (uint8_t)meta_;
    }

    // 带副作用的放置：光照/流体联动
    void setBlock(int x, int y, int id_, int meta_ = 0);

    // ---------- 列顶端（天空暴露） ----------
    int topOpaqueAt(int x);          // 惰性缓存
    inline bool skyExposed(int x, int y) { return y < topOpaqueAt(x); }

    // ---------- 光照 ----------
    void computeFullLight();                 // 生成/读档后全量计算
    void recomputeLight(int cx, int cy, int r); // 局部增量重算
    inline int skyAt(int x, int y) const {
        if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return 0;
        return skyL[(size_t)y * WORLD_W + x];
    }
    inline int blkAt(int x, int y) const {
        if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return 0;
        return blkL[(size_t)y * WORLD_W + x];
    }
    // 某格的渲染亮度来源（含邻居最大光，供固体块用）
    int lightAtForRender(int x, int y) const;

    // ---------- 流体 ----------
    void pushWater(int x, int y);
    void pushLava(int x, int y);
    void updateFluids(int budget);   // 每 tick 调用
    void wakeFluidNeighbors(int x, int y);

    // ---------- 爆炸 ----------
    // onGone(x, y, oldId) 对每个被摧毁的方块调用
    void explode(float cx, float cy, float radius,
                 const std::function<void(int, int, int)>& onGone);

    // ---------- 生成 ----------
    void gen(uint32_t seed_);
    void genNether(uint32_t seed_);   // 下界生成（netherMode=true，无天空光）

    // ---------- 工具 ----------
    int firstSolidBelow(int x, int fromY) const;   // 向下找第一个实心块，返回 y 或 -1
    int surfaceY(int x) const;                     // 第一个非空气非植物方块
    void randomTick();                             // 草扩展等世界随机刻
    static int emitsLight(int id, int meta);
    bool isWaterSourceLike(int x, int y) const;
};
