// game.h - 游戏状态：玩家、实体、背包、合成、熔炉、刷怪、存档
#pragma once
#include "world.h"
#include <string>
#include <vector>

enum class Screen { MENU, PLAY, DEAD };
enum class Panel { NONE, INVENTORY, CRAFT3, FURNACE, CHEST, PAUSE, SAVE_LIST, LOAD_LIST, HELP };

// 容器类型（用于 UI 点击分发）
enum class Container { INV, CRAFT_GRID, CRAFT_OUT, F_IN, F_FUEL, F_OUT, CHEST_SLOT };

struct Player {
    float x = 0, y = 0;       // x=中心, y=脚部（世界方块坐标）
    float vx = 0, vy = 0;
    bool onGround = false;
    bool inWater = false, headInWater = false, inLava = false;
    bool flying = false;
    bool creative = false;
    int health = 20, maxHealth = 20;
    int hunger = 20, maxHunger = 20;
    int breath = 300, maxBreath = 300;
    int faceDir = 1;
    float walkAnim = 0;
    float attackCd = 0;
    float hurtFlash = 0;
    float fallStartY = 0;
    bool wasFalling = false;
    float regenTimer = 0, starveTimer = 0, drownTimer = 0;
    float hungerAcc = 0;
    float cactusCd = 0;
    int kills = 0;
    float spaceTapTime = -10; // 双击空格检测
    float swingAnim = 0;      // 挥手/挖掘动画
};

struct ItemDrop {
    int itemId = 0, count = 0;
    int dur = -1;
    float x = 0, y = 0, vx = 0, vy = 0;
    float age = 0, pickupDelay = 0.3f;
    bool active = true;
};

struct Mob {
    int type = 0;
    float x = 0, y = 0, vx = 0, vy = 0;
    int faceDir = 1;
    int health = 1, maxHealth = 1;
    bool onGround = false;
    float hurtFlash = 0, attackCd = 0;
    float fuse = -1;          // 苦力怕引信（<0 未点燃）
    float aiTimer = 0, wanderDir = 0;
    float hopTimer = 0;       // 史莱姆
    float giftCd = 0;         // 村民礼物冷却（天）
    float burnTimer = 0;
    float shootCd = 0;        // 烈焰人/恶魂 发射火药冷却
    bool active = true;
};

// 火焰弹（烈焰人/恶魂发射）
struct Fireball {
    float x = 0, y = 0, vx = 0, vy = 0;
    int damage = 5;
    int size = 0;             // 0=烈焰人（小而快） 1=恶魂（大而慢）
    float age = 0;
    bool active = true;
};

struct TntEnt {
    float x = 0, y = 0, vx = 0, vy = 0;
    float fuse = 1.5f;
    bool onGround = false;
    bool active = true;
};

struct FallingBlock {
    int blockId = 0;
    float x = 0, y = 0, vy = 0;
    bool active = true;
};

struct Particle {
    float x = 0, y = 0, vx = 0, vy = 0;
    float life = 0, maxLife = 1;
    Color color = rgb(255, 255, 255);
    int size = 3;
    bool active = true;
};

struct FurnaceRec {
    int x = 0, y = 0;
    int dim = 0;              // 所在维度：0 主世界 1 下界
    Slot in, fuel, out;
    float burnLeft = 0, burnTotal = 0, cook = 0;
};

class GameState {
public:
    World world;
    World nether;             // 下界维度
    int dimension = 0;        // 0=主世界 1=下界
    Player player;
    Screen screen = Screen::MENU;
    Panel panel = Panel::NONE;

    // 当前维度世界
    inline World& curW() { return dimension == 0 ? world : nether; }
    inline const World& curW() const { return dimension == 0 ? world : nether; }

    // ---------- 背包 ----------
    std::vector<Slot> inv;           // 36 格（0-8 快捷栏）
    int selectedSlot = 0;
    Slot cursorSlot;                 // 鼠标上跟随的物品
    Slot craftGrid[9];
    int craftGridSize = 2;
    int craftOutItem = 0, craftOutCount = 0;

    // ---------- 熔炉/箱子 ----------
    std::vector<FurnaceRec> furnaces;
    int openFurnace = -1;            // furnaces 下标
    int chestKey = -1;               // world.chests 的 key
    std::vector<int> spawners;       // 刷怪笼位置（y*W+x）

    // ---------- 实体 ----------
    std::vector<ItemDrop> drops;
    std::vector<Mob> mobs;
    std::vector<TntEnt> tnts;
    std::vector<FallingBlock> fallings;
    std::vector<Particle> particles;
    std::vector<Fireball> fireballs;

    // ---------- 传送门 ----------
    int owPortalX = -1, owPortalY = -1;   // 主世界传送门（内部中点 x、底行 y）
    int nePortalX = -1, nePortalY = -1;   // 下界传送门
    float portalCd = 0;                   // 穿越冷却（防止抖动回弹）

    // ---------- 世界状态 ----------
    float dayTime = 0.10f;           // 0-1，0=日出
    float gameTimeSec = 0;
    int dayCount = 1;
    uint32_t seed = 0;
    int saveSlot = 0;
    float shakeX = 0, shakeY = 0, shakeT = 0;
    std::string message;
    float messageT = 0;
    float autoSaveT = 0;
    float randomTickT = 0;
    float spawnT = 0;
    float passiveSpawnT = 0;
    float spawnerT = 0;

    // ---------- 菜单/输入 ----------
    std::string seedInput;
    std::string loadError;
    int hoverButton = -1;
    bool debug = false;              // F3 调试信息
    bool nightVision = false;        // 夜视（作弊）：N 键开关，全局提亮便于在黑暗处视物
    std::string pendingAction;       // 渲染层触发的动作，由 main 消费

    // 相机（渲染器每帧设置，单位：方块）
    float camX = 0, camY = 0;
    int screenW = 1280, screenH = 720;

    // 输入状态（main 每帧写入）
    bool keyLeft = false, keyRight = false, keyUp = false, keyDown = false;
    bool keySprint = false, keySneak = false;
    bool mouseLeft = false, mouseRight = false;
    bool mouseLPressed = false, mouseRPressed = false;
    float mouseX = 0, mouseY = 0;

    GameState();

    // ---------- 生命周期 ----------
    void newWorld(uint32_t s);
    bool saveToSlot(int slot);
    bool loadFromSlot(int slot);
    bool slotExists(int slot) const;
    std::string slotInfo(int slot) const;
    static std::string saveDir();
    static std::string savePath(int slot);
    void respawn();
    void rebuildEntityLists();   // 读档后重建熔炉/刷怪笼列表

    // ---------- 主更新 ----------
    void tick(float dt);

    // ---------- 内部更新 ----------
    void updatePlayer(float dt);
    void updateMobs(float dt);
    void updateTnts(float dt);
    void updateFallings(float dt);
    void updateDrops(float dt);
    void updateParticles(float dt);
    void updateFurnaces(float dt);
    void updateSpawners(float dt);
    void updateMobSpawning(float dt);
    void updateFireballs(float dt);

    // ---------- 物品操作 ----------
    int addItem(int id, int count, int dur = -1);   // 返回放不下剩余
    bool removeItems(int id, int count);
    int countItem(int id) const;
    int heldItem() const { return inv[selectedSlot].itemId; }
    int heldCount() const { return inv[selectedSlot].count; }
    void consumeHeld(int n = 1);

    // ---------- UI 交互 ----------
    void trySlotClick(Container c, int index, bool right);
    void closePanelReturnCursor();
    void refreshCraftOutput();
    void openPanel(Panel p);
    void togglePanel(Panel p);

    // ---------- 世界交互 ----------
    int lightAt(float wx, float wy) const;     // 游戏用合并亮度（含日照）
    float daylight() const;
    void breakBlock(int x, int y, bool byPlayer, bool byExplosion = false);
    bool placeBlock(int x, int y, int blockId);
    void igniteTntBlock(int x, int y);
    void explodeAt(float cx, float cy, float radius);
    void damagePlayer(int dmg, const std::string& reason);
    void damageMob(int idx, int dmg, float knockX, float knockY);
    void spawnDrop(int id, int count, float x, float y, float vx = 0, float vy = 0, float pickupDelay = 0.3f, int dur = -1);
    void spawnParticles(float x, float y, int count, Color c, float speed = 3.0f);
    void showMessage(const std::string& msg);
    void addShake(float amount);

    // 鼠标瞄准
    void aimWorldPos(float& wx, float& wy) const;
    bool targetBlockAt(int& bx, int& by) const;   // 准星指向的可达方块

    // 玩家交互（右键）
    void useItemOnTarget();
    void dropHeld(bool whole);
    void eatHeld();

    // 传送门
    bool ignitePortalAt(int x, int y);    // 打火石点燃黑曜石框
    void travelPortal();                 // 穿越到另一维度
    void buildNetherPortal(int nearX);   // 在下界建造回程传送门
    void placePlayerNearPortal(int px, int py); // 把玩家放到门旁

    // 火焰弹（烈焰人/恶魂）
    void spawnFireballFrom(Mob& m);

    // 挖掘状态
    int p_mineX = -1, p_mineY = -1;
    float p_mineProgress = 0;

    // 合成
    const std::vector<Slot>& gridSlots() const {
        static std::vector<Slot> g;
        g.assign(craftGrid, craftGrid + craftGridSize * craftGridSize);
        return g;
    }
};
