// game.cpp - 游戏逻辑实现
#include "game.h"
#include "sound.h"
#include <cstring>
#include <cstdio>
#include <fstream>
#include <algorithm>
#include <direct.h>

// ================= 常量 =================
static const float GRAVITY = 30.0f;
static const float JUMP_VY = 8.8f;
static const float WALK_SPEED = 4.4f;
static const float SPRINT_SPEED = 6.4f;
static const float PLAYER_W = 0.6f, PLAYER_H = 1.8f;
static const float REACH = 4.5f;
static const int MAX_HOSTILE = 14, MAX_PASSIVE = 10, MAX_MOBS = 40;
static const int MAX_DROPS = 220, MAX_PARTS = 700, MAX_TNTS = 40, MAX_FALLING = 80;

static const int SAVE_VERSION = 2;   // v2：加入下界维度数据（v1 仍可读，下界即时生成）
static const int SAVE_SLOTS = 6; // 0-4 手动，5 自动

// ================= 工具 =================
static bool boxSolid(World& w, float cx, float cy, float hw, float h) {
    int x0 = (int)std::floorf(cx - hw), x1 = (int)std::floorf(cx + hw - 0.001f);
    int y0 = (int)std::floorf(cy - h), y1 = (int)std::floorf(cy - 0.001f);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (g_blocks[w.get(x, y)].solid) return true;
    return false;
}

static void moveEntity(World& w, float& x, float& y, float& vx, float& vy,
                       float hw, float h, float dt, bool& onGround, bool& hitX) {
    onGround = false; hitX = false;
    // X 轴
    float nx = x + vx * dt;
    if (boxSolid(w, nx, y, hw, h)) {
        if (vx > 0) nx = (float)(int)std::floorf(nx + hw) - hw - 0.002f;
        else nx = (float)(int)std::ceilf(nx - hw) + hw + 0.002f;
        if (boxSolid(w, nx, y, hw, h)) nx = x;
        vx = 0; hitX = true;
    }
    x = nx;
    // Y 轴
    float ny = y + vy * dt;
    if (boxSolid(w, x, ny, hw, h)) {
        if (vy > 0) {
            ny = (float)(int)std::floorf(ny);
            onGround = true;
        } else {
            ny = (float)(int)std::floorf(ny - h) + 1.0f + h;
        }
        if (boxSolid(w, x, ny, hw, h)) ny = y;
        vy = 0;
    }
    y = ny;
}

static bool cellOverlapsAABB(int bx, int by, float cx, float cy, float hw, float h) {
    return bx + 1 > cx - hw && bx < cx + hw && by + 1 > cy - h && by < cy;
}

static std::string exeDir() {
    char buf[1024];
    GetModuleFileNameA(NULL, buf, 1024);
    std::string p(buf);
    size_t pos = p.find_last_of("\\/");
    return pos == std::string::npos ? std::string(".") : p.substr(0, pos);
}

static int specialDropFor(int blockId, int& extraId) {
    extraId = -1;
    switch (blockId) {
        case B_LEAVES:
            if (chance(0.30f)) return I_STICK;
            if (chance(0.08f)) return I_APPLE;
            return -1;
        case B_GRAVEL:
            if (chance(0.10f)) return I_FLINT;
            return B_GRAVEL;
        default:
            return g_blocks[blockId].dropItem;
    }
}

// ================= 构造 =================
GameState::GameState() {
    inv.assign(INV_SIZE, Slot());
    for (int i = 0; i < 9; i++) craftGrid[i].clear();
}

// ================= 存档 =================
std::string GameState::saveDir() {
    std::string d = exeDir() + "\\saves";
    CreateDirectoryA(d.c_str(), NULL);
    return d;
}

std::string GameState::savePath(int slot) {
    return saveDir() + "\\slot" + std::to_string(slot) + ".mws";
}

bool GameState::slotExists(int slot) const {
    std::ifstream f(savePath(slot), std::ios::binary);
    return f.good();
}

std::string GameState::slotInfo(int slot) const {
    if (!slotExists(slot)) return "空槽位";
    std::ifstream f(savePath(slot), std::ios::binary);
    if (!f.good()) return "空槽位";
    char magic[4];
    f.read(magic, 4);
    if (memcmp(magic, "MWSV", 4) != 0) return "损坏的存档";
    uint32_t ver, seed_;
    f.read((char*)&ver, 4); f.read((char*)&seed_, 4);
    float dayTime_, gameTime_;
    f.read((char*)&dayTime_, 4); f.read((char*)&gameTime_, 4);
    int32_t dayCount_;
    f.read((char*)&dayCount_, 4);
    float px, py, pvx, pvy;
    f.read((char*)&px, 4); f.read((char*)&py, 4); f.read((char*)&pvx, 4); f.read((char*)&pvy, 4);
    int32_t hp, hunger_, breath_, kills;
    f.read((char*)&hp, 4); f.read((char*)&hunger_, 4); f.read((char*)&breath_, 4); f.read((char*)&kills, 4);
    uint8_t creative_, flying_;
    f.read((char*)&creative_, 1); f.read((char*)&flying_, 1);
    char buf[256];
    snprintf(buf, sizeof(buf), "第%d天  坐标(%d,%d)  生命%d/%d  %s%s",
             dayCount_, (int)px, (int)py, hp, 20,
             creative_ ? "[创造] " : "", flying_ ? "[飞行]" : "");
    return std::string(buf);
}

bool GameState::saveToSlot(int slot) {
    if (slot < 0 || slot >= SAVE_SLOTS) return false;
    std::string path = savePath(slot);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f.good()) return false;

    auto w32 = [&](uint32_t v) { f.write((char*)&v, 4); };
    (void)w32;
    auto w16 = [&](uint16_t v) { f.write((char*)&v, 2); };
    (void)w16;
    auto w8 = [&](uint8_t v) { f.write((char*)&v, 1); };
    (void)w8;
    auto wf = [&](float v) { f.write((char*)&v, 4); };
    (void)wf;
    auto wi = [&](int32_t v) { f.write((char*)&v, 4); };
    (void)wi;

    // 先在内存缓冲中组装，最后计算校验和再落盘
    std::vector<uint8_t> buf;
    struct SW {
        std::vector<uint8_t>* b;
        void u32(uint32_t v) { b->insert(b->end(), (const uint8_t*)&v, (const uint8_t*)&v + 4); }
        void u8(uint8_t v) { b->push_back(v); }
        void f32(float v) { uint32_t u; memcpy(&u, &v, 4); u32(u); }
        void i32(int32_t v) { u32((uint32_t)v); }
    } sw{&buf};

    buf.insert(buf.end(), {'M', 'W', 'S', 'V'});
    sw.u32(SAVE_VERSION);
    sw.u32(seed);
    sw.f32(dayTime); sw.f32(gameTimeSec);
    sw.i32(dayCount);
    sw.f32(player.x); sw.f32(player.y); sw.f32(player.vx); sw.f32(player.vy);
    sw.i32(player.health); sw.i32(player.hunger); sw.i32(player.breath); sw.i32(player.kills);
    sw.u8(player.creative ? 1 : 0); sw.u8(player.flying ? 1 : 0);
    sw.i32(selectedSlot);
    for (const auto& s : inv) { sw.i32(s.itemId); sw.i32(s.count); sw.i32(s.dur); }
    // 熔炉
    sw.u32((uint32_t)furnaces.size());
    for (const auto& fr : furnaces) {
        sw.i32(fr.x); sw.i32(fr.y);
        sw.i32(fr.dim);
        const Slot* ss[3] = {&fr.in, &fr.fuel, &fr.out};
        for (const Slot* s : ss) { sw.i32(s->itemId); sw.i32(s->count); sw.i32(s->dur); }
        sw.f32(fr.burnLeft); sw.f32(fr.burnTotal); sw.f32(fr.cook);
    }
    // 箱子
    sw.u32((uint32_t)world.chests.size());
    for (const auto& kv : world.chests) {
        sw.u32(kv.first);
        sw.u32((uint32_t)kv.second.size());
        for (const auto& s : kv.second) { sw.i32(s.itemId); sw.i32(s.count); sw.i32(s.dur); }
    }
    // 刷怪笼
    sw.u32((uint32_t)spawners.size());
    for (int k : spawners) sw.u32((uint32_t)k);
    // ---- 下界维度（v2） ----
    sw.u32((uint32_t)dimension);
    sw.i32(owPortalX); sw.i32(owPortalY); sw.i32(nePortalX); sw.i32(nePortalY);
    sw.u32((uint32_t)nether.chests.size());
    for (const auto& kv : nether.chests) {
        sw.u32(kv.first);
        sw.u32((uint32_t)kv.second.size());
        for (const auto& s : kv.second) { sw.i32(s.itemId); sw.i32(s.count); sw.i32(s.dur); }
    }
    // 下界 RLE
    {
        std::vector<std::pair<uint32_t, std::pair<uint8_t, uint8_t>>> runs;
        size_t n = (size_t)WORLD_W * WORLD_H;
        size_t i = 0;
        while (i < n) {
            uint8_t idv = nether.id[i], mv = nether.meta[i];
            uint32_t len = 1;
            while (i + len < n && nether.id[i + len] == idv && nether.meta[i + len] == mv && len < 0xFFFFFF) len++;
            runs.push_back({len, {idv, mv}});
            i += len;
        }
        sw.u32((uint32_t)runs.size());
        for (const auto& r : runs) {
            sw.u32(r.first);
            sw.u8(r.second.first);
            sw.u8(r.second.second);
        }
    }
    // 世界 RLE
    {
        std::vector<std::pair<uint32_t, std::pair<uint8_t, uint8_t>>> runs;
        size_t n = (size_t)WORLD_W * WORLD_H;
        size_t i = 0;
        while (i < n) {
            uint8_t idv = world.id[i], mv = world.meta[i];
            uint32_t len = 1;
            while (i + len < n && world.id[i + len] == idv && world.meta[i + len] == mv && len < 0xFFFFFF) len++;
            runs.push_back({len, {idv, mv}});
            i += len;
        }
        sw.u32((uint32_t)runs.size());
        for (const auto& r : runs) {
            sw.u32(r.first);
            sw.u8(r.second.first);
            sw.u8(r.second.second);
        }
    }
    // 校验和
    uint32_t checksum = 2166136261u;
    for (uint8_t b : buf) { checksum ^= b; checksum *= 16777619u; }
    sw.u32(checksum);

    f.write((char*)buf.data(), (long)buf.size());
    f.close();
    saveSlot = slot;
    return true;
}

bool GameState::loadFromSlot(int slot) {
    if (!slotExists(slot)) { loadError = "存档不存在"; return false; }
    std::ifstream f(savePath(slot), std::ios::binary);
    if (!f.good()) { loadError = "无法读取存档"; return false; }
    std::vector<uint8_t> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    f.close();
    if (buf.size() < 64) { loadError = "存档损坏"; return false; }
    if (memcmp(buf.data(), "MWSV", 4) != 0) { loadError = "不是存档文件"; return false; }

    size_t p = 4;
    auto r32 = [&]() -> uint32_t {
        if (p + 4 > buf.size()) { p = buf.size(); return 0; }
        uint32_t v; memcpy(&v, buf.data() + p, 4); p += 4; return v;
    };
    auto r8 = [&]() -> uint8_t {
        if (p >= buf.size()) return 0;
        return buf[p++];
    };
    auto rf = [&]() -> float { uint32_t v = r32(); float f2; memcpy(&f2, &v, 4); return f2; };
    auto ri = [&]() -> int32_t { return (int32_t)r32(); };

    uint32_t ver = r32();
    if (ver != 1 && ver != SAVE_VERSION) { loadError = "存档版本不兼容"; return false; }
    seed = r32();
    dayTime = rf(); gameTimeSec = rf();
    dayCount = ri();
    player.x = rf(); player.y = rf(); player.vx = rf(); player.vy = rf();
    player.health = ri(); player.hunger = ri(); player.breath = ri(); player.kills = ri();
    player.creative = r8() != 0; player.flying = r8() != 0;
    selectedSlot = ri();
    for (auto& s : inv) { s.itemId = ri(); s.count = ri(); s.dur = ri(); if (s.count <= 0) s.clear(); }

    // 熔炉
    furnaces.clear();
    uint32_t nf = r32();
    for (uint32_t i = 0; i < nf; i++) {
        FurnaceRec fr;
        fr.x = ri(); fr.y = ri();
        if (ver >= 2) fr.dim = ri();
        Slot* ss[3] = {&fr.in, &fr.fuel, &fr.out};
        for (Slot* s : ss) { s->itemId = ri(); s->count = ri(); s->dur = ri(); if (s->count <= 0) s->clear(); }
        fr.burnLeft = rf(); fr.burnTotal = rf(); fr.cook = rf();
        furnaces.push_back(fr);
    }
    // 箱子
    world.chests.clear();
    uint32_t nc = r32();
    for (uint32_t i = 0; i < nc; i++) {
        uint32_t key = r32();
        uint32_t cnt = r32();
        std::vector<Slot>& cs = world.chests[key];
        for (uint32_t k = 0; k < cnt; k++) {
            Slot s; s.itemId = ri(); s.count = ri(); s.dur = ri();
            if (s.count > 0) cs.push_back(s);
        }
    }
    // 刷怪笼
    spawners.clear();
    uint32_t nsp = r32();
    for (uint32_t i = 0; i < nsp; i++) spawners.push_back((int)r32());

    // ---- 下界维度（v2） ----
    if (ver >= 2) {
        dimension = (int)r32();
        owPortalX = ri(); owPortalY = ri(); nePortalX = ri(); nePortalY = ri();
        nether.chests.clear();
        uint32_t nch = r32();
        for (uint32_t i = 0; i < nch; i++) {
            uint32_t key = r32();
            uint32_t cnt = r32();
            std::vector<Slot>& cs = nether.chests[key];
            for (uint32_t k = 0; k < cnt; k++) {
                Slot s; s.itemId = ri(); s.count = ri(); s.dur = ri();
                if (s.count > 0) cs.push_back(s);
            }
        }
        uint32_t nruns = r32();
        std::fill(nether.id.begin(), nether.id.end(), B_AIR);
        std::fill(nether.meta.begin(), nether.meta.end(), 0);
        size_t ni = 0;
        for (uint32_t i = 0; i < nruns && ni < nether.id.size(); i++) {
            uint32_t len = r32();
            uint8_t idv = r8(), mv = r8();
            for (uint32_t k = 0; k < len && ni < nether.id.size(); k++, ni++) {
                nether.id[ni] = idv;
                nether.meta[ni] = mv;
            }
        }
        nether.netherMode = true;
        nether.computeFullLight();
    } else {
        // 老存档（v1）：没有下界数据，用同一颗种子现生成
        dimension = 0;
        nether.genNether(seed);
    }

    // 世界 RLE
    uint32_t nruns = r32();
    std::fill(world.id.begin(), world.id.end(), B_AIR);
    std::fill(world.meta.begin(), world.meta.end(), 0);
    size_t wi = 0;
    for (uint32_t i = 0; i < nruns && wi < world.id.size(); i++) {
        uint32_t len = r32();
        uint8_t idv = r8(), mv = r8();
        for (uint32_t k = 0; k < len && wi < world.id.size(); k++, wi++) {
            world.id[wi] = idv;
            world.meta[wi] = mv;
        }
    }
    // 校验
    uint32_t stored = r32();
    uint32_t checksum = 2166136261u;
    for (size_t i = 0; i + 4 < buf.size(); i++) { checksum ^= buf[i]; checksum *= 16777619u; }
    if (stored != checksum) { loadError = "校验失败，存档可能损坏"; return false; }

    // 清理运行时状态
    drops.clear(); mobs.clear(); tnts.clear(); fallings.clear(); particles.clear();
    cursorSlot.clear();
    for (auto& s : craftGrid) s.clear();
    craftOutItem = 0; craftOutCount = 0;
    player.onGround = false; player.hurtFlash = 0; player.attackCd = 0;
    p_mineX = -1; p_mineY = -1; p_mineProgress = 0;
    panel = Panel::NONE;
    screen = Screen::PLAY;
    openFurnace = -1; chestKey = -1;
    saveSlot = slot;
    world.computeFullLight();
    rebuildEntityLists();
    loadError.clear();
    return true;
}

void GameState::rebuildEntityLists() {
    // 熔炉：保留已有记录（含内容物），只补缺失、剔除失效；两个维度都扫描
    std::vector<FurnaceRec> kept;
    for (auto& fr : furnaces) {
        World& w = fr.dim == 0 ? world : nether;
        if (w.get(fr.x, fr.y) == B_FURNACE) kept.push_back(fr);
    }
    std::vector<int> sp;
    for (int dim = 0; dim <= 1; dim++) {
        World& w = dim == 0 ? world : nether;
        for (int y = 0; y < WORLD_H; y++)
            for (int x = 0; x < WORLD_W; x++) {
                int b = w.get(x, y);
                if (b == B_FURNACE) {
                    bool found = false;
                    for (const auto& fr : kept)
                        if (fr.dim == dim && fr.x == x && fr.y == y) { found = true; break; }
                    if (!found) kept.push_back({x, y, dim, Slot(), Slot(), Slot(), 0, 0, 0});
                } else if (b == B_SPAWNER) {
                    sp.push_back((y * WORLD_W + x) | (dim << 31));
                }
            }
    }
    furnaces = std::move(kept);
    spawners = std::move(sp);
}

void GameState::newWorld(uint32_t s) {
    seed = s;
    world.gen(s);
    nether.genNether(s ^ 0x51EdC0D7u);
    dimension = 0;
    owPortalX = owPortalY = nePortalX = nePortalY = -1;
    portalCd = 0;
    inv.assign(INV_SIZE, Slot());
    // 新玩家初始物品：给点火把用的煤炭+木棍？给基础包：木镐? 参考 TNT.cpp 给了初始物品。
    // 这里给：火把x8、苹果x3，帮助新手。
    addItem(B_TORCH, 8, -1);
    addItem(I_APPLE, 3, -1);
    selectedSlot = 0;
    cursorSlot.clear();
    for (auto& sl : craftGrid) sl.clear();
    craftOutItem = 0;
    drops.clear(); mobs.clear(); tnts.clear(); fallings.clear(); particles.clear();
    fireballs.clear();
    furnaces.clear(); spawners.clear(); world.chests.clear();
    nether.chests.clear();
    rebuildEntityLists();
    player = Player();
    player.creative = false;
    player.x = (float)world.spawnX + 0.5f;
    player.y = (float)world.spawnY;
    dayTime = 0.10f;
    gameTimeSec = 0;
    dayCount = 1;
    autoSaveT = 0;
    screen = Screen::PLAY;
    panel = Panel::NONE;
    openFurnace = -1; chestKey = -1;
    srand(s ^ 0x5bf03635);
    showMessage("欢迎来到方块世界！按 F1 查看操作帮助");
}

// ================= 物品操作 =================
int GameState::addItem(int id, int count, int dur) {
    if (id <= 0 || count <= 0) return 0;
    int ms = maxStackOf(id);
    bool isTool = dur > 0 || (id >= B_COUNT && g_items[id].durability > 0);
    if (isTool && dur < 0) dur = g_items[id].durability;

    // 工具不堆叠
    if (isTool || ms <= 1) {
        for (int i = 0; i < INV_SIZE && count > 0; i++) {
            if (inv[i].empty()) {
                inv[i] = {id, std::min(count, ms), dur};
                count -= inv[i].count;
            }
        }
        return count;
    }
    // 先合并到已有堆
    for (int i = 0; i < INV_SIZE && count > 0; i++) {
        if (!inv[i].empty() && inv[i].itemId == id && inv[i].count < ms) {
            int can = ms - inv[i].count;
            int mv = std::min(can, count);
            inv[i].count += mv;
            count -= mv;
        }
    }
    // 再放空槽
    for (int i = 0; i < INV_SIZE && count > 0; i++) {
        if (inv[i].empty()) {
            inv[i] = {id, std::min(count, ms), -1};
            count -= inv[i].count;
        }
    }
    return count;
}

bool GameState::removeItems(int id, int count) {
    if (countItem(id) < count) return false;
    for (int i = 0; i < INV_SIZE && count > 0; i++) {
        if (!inv[i].empty() && inv[i].itemId == id) {
            int mv = std::min(count, inv[i].count);
            inv[i].count -= mv;
            count -= mv;
            if (inv[i].count <= 0) inv[i].clear();
        }
    }
    return true;
}

int GameState::countItem(int id) const {
    int t = 0;
    for (const auto& s : inv) if (!s.empty() && s.itemId == id) t += s.count;
    return t;
}

void GameState::consumeHeld(int n) {
    Slot& s = inv[selectedSlot];
    if (s.empty()) return;
    s.count -= n;
    if (s.count <= 0) s.clear();
}

void GameState::spawnDrop(int id, int count, float x, float y, float vx, float vy, float pickupDelay, int dur) {
    if (id <= 0 || count <= 0) return;
    if ((int)drops.size() >= MAX_DROPS) {
        // 挤掉最老的
        drops.erase(drops.begin());
    }
    if (dur < 0 && id >= B_COUNT && g_items[id].durability > 0) dur = g_items[id].durability;
    drops.push_back({id, count, dur, x, y, vx, vy, 0, pickupDelay, true});
}

// ================= 光照/时间 =================
float GameState::daylight() const {
    if (dimension != 0) return 1.0f;   // 下界没有昼夜
    float t = dayTime;
    if (t < 0.05f) return lerp(0.15f, 1.0f, t / 0.05f);
    if (t < 0.45f) return 1.0f;
    if (t < 0.55f) return lerp(1.0f, 0.15f, (t - 0.45f) / 0.10f);
    if (t < 0.95f) return 0.15f;
    return lerp(0.15f, 1.0f, (t - 0.95f) / 0.05f);
}

int GameState::lightAt(float wx, float wy) const {
    int x = (int)std::floorf(wx), y = (int)std::floorf(wy);
    if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return 0;
    float df = daylight();
    int sky = (int)(curW().skyAt(x, y) * df);
    int blk = curW().blkAt(x, y);
    return std::max(sky, blk);
}

// ================= 玩家 =================
void GameState::aimWorldPos(float& wx, float& wy) const {
    wx = camX + mouseX / (float)BS;
    wy = camY + mouseY / (float)BS;
}

bool GameState::targetBlockAt(int& bx, int& by) const {
    float wx, wy;
    aimWorldPos(wx, wy);
    bx = (int)std::floorf(wx);
    by = (int)std::floorf(wy);
    if (bx < 0 || by < 0 || bx >= WORLD_W || by >= WORLD_H) return false;
    float dx = bx + 0.5f - player.x, dy = by + 0.5f - (player.y - PLAYER_H * 0.5f);
    return dx * dx + dy * dy <= REACH * REACH;
}

void GameState::damagePlayer(int dmg, const std::string& reason) {
    if (player.creative || screen != Screen::PLAY) return;
    player.health -= dmg;
    player.hurtFlash = 0.45f;
    addShake(0.12f + dmg * 0.01f);
    sfx("hurt");
    if (player.health <= 0) {
        player.health = 0;
        screen = Screen::DEAD;
        sfx("death");
        showMessage(reason);
        spawnParticles(player.x, player.y - 0.9f, 20, rgb(200, 40, 40), 4);
    }
}

void GameState::damageMob(int idx, int dmg, float knockX, float knockY) {
    if (idx < 0 || idx >= (int)mobs.size()) return;
    Mob& m = mobs[idx];
    m.health -= dmg;
    m.hurtFlash = 0.3f;
    m.vx += knockX;
    m.vy += knockY;
    const MobDef& def = g_mobs[m.type];
    if (def.hostile) sfx(m.type == MT_ZOMBIE ? "zombie_hurt" : "hit");
    else sfx("hit");
    if (m.health <= 0) {
        m.active = false;
        player.kills++;
        spawnParticles(m.x, m.y - def.height * 0.5f, 14, rgb(180, 60, 60), 3.5f);
        if (def.dropId > 0) {
            int n = randInt(def.dropLo, def.dropHi);
            if (n > 0) spawnDrop(def.dropId, n, m.x, m.y - def.height * 0.5f, randf(-1.5f, 1.5f), -2.5f);
        }
        sfx("mob_die");
    }
}

void GameState::breakBlock(int x, int y, bool byPlayer, bool byExplosion) {
    int b = curW().get(x, y);
    if (!isBreakable(b)) return;

    // 特殊容器内容处理
    if (b == B_CHEST) {
        uint32_t key = (uint32_t)(y * WORLD_W + x);
        auto it = curW().chests.find(key);
        if (it != curW().chests.end()) {
            for (const auto& s : it->second)
                if (!s.empty()) spawnDrop(s.itemId, s.count, x + 0.5f, y + 0.3f, randf(-1.5f, 1.5f), -2.5f, 0.3f, s.dur);
            curW().chests.erase(it);
        }
    } else if (b == B_FURNACE) {
        for (int i = 0; i < (int)furnaces.size(); i++) {
            if (furnaces[i].x == x && furnaces[i].y == y && furnaces[i].dim == dimension) {
                FurnaceRec& fr = furnaces[i];
                const Slot* ss[3] = {&fr.in, &fr.fuel, &fr.out};
                for (const Slot* s : ss)
                    if (!s->empty()) spawnDrop(s->itemId, s->count, x + 0.5f, y + 0.3f, randf(-1.5f, 1.5f), -2.5f, 0.3f, s->dur);
                furnaces.erase(furnaces.begin() + i);
                break;
            }
        }
        if (openFurnace >= (int)furnaces.size()) openFurnace = -1;
    } else if (b == B_SPAWNER) {
        int key = (y * WORLD_W + x) | (dimension << 31);
        for (auto it = spawners.begin(); it != spawners.end(); ++it)
            if (*it == key) { spawners.erase(it); break; }
    }

    curW().setBlock(x, y, B_AIR, 0);

    // 掉落
    bool canDrop = true;
    if (byPlayer && !byExplosion) {
        int held = heldItem();
        int tier = 0;
        if (held >= B_COUNT) tier = g_items[held].tier;
        if (g_blocks[b].requireTier > tier) canDrop = false;
        if (canDrop) {
            int extra;
            int dropId = specialDropFor(b, extra);
            if (dropId > 0) spawnDrop(dropId, g_blocks[b].dropCount, x + 0.5f, y + 0.3f, randf(-1.0f, 1.0f), -2.5f);
        }
    } else if (byExplosion) {
        if (chance(0.18f)) {
            int extra;
            int dropId = specialDropFor(b, extra);
            if (dropId > 0) spawnDrop(dropId, 1, x + 0.5f, y + 0.5f, randf(-2, 2), randf(-4, -1));
        }
    }

    // 耐久
    if (byPlayer && !player.creative) {
        Slot& s = inv[selectedSlot];
        if (!s.empty() && s.dur > 0 && (g_blocks[b].hardness > 0.2f)) {
            s.dur--;
            if (s.dur <= 0) {
                s.clear();
                sfx("tool_break");
                showMessage("工具损坏了！");
            }
        }
    }

    // 效果
    spawnParticles(x + 0.5f, y + 0.5f, 10, g_blocks[b].color, 2.6f);
    if (!byExplosion) {
        if (g_blocks[b].tool == TC_PICKAXE) sfx("dig_stone");
        else if (g_blocks[b].tool == TC_AXE) sfx("dig_wood");
        else sfx("dig_dirt");
    }

    // 上方重力方块连锁
    for (int yy = y - 1; yy >= 0; yy--) {
        int ab = curW().get(x, yy);
        if (!g_blocks[ab].gravity) break;
        if ((int)fallings.size() < MAX_FALLING) {
            curW().setRaw(x, yy, B_AIR, 0);
            fallings.push_back({ab, (float)x, (float)yy, 0, true});
        } else break;
    }
}

bool GameState::placeBlock(int x, int y, int blockId) {
    int cur = curW().get(x, y);
    if (cur != B_AIR && !g_blocks[cur].fluid) return false;
    // 不能放在实体身上
    if (cellOverlapsAABB(x, y, player.x, player.y, PLAYER_W / 2 + 0.05f, PLAYER_H)) return false;
    for (const auto& m : mobs) {
        if (!m.active) continue;
        const MobDef& def = g_mobs[m.type];
        if (cellOverlapsAABB(x, y, m.x, m.y, def.width / 2 + 0.05f, def.height)) return false;
    }
    // 附着检查：需要至少一个相邻实心或下方实心
    bool attached = false;
    for (int d = 0; d < 4 && !attached; d++) {
        int nx = x + (d == 0 ? 1 : d == 1 ? -1 : 0);
        int ny = y + (d == 2 ? 1 : d == 3 ? -1 : 0);
        if (g_blocks[curW().get(nx, ny)].solid) attached = true;
    }
    if (!attached && !g_blocks[curW().get(x, y + 1)].solid) return false;
    // 植物需要下方实心
    if (g_blocks[blockId].plant && !g_blocks[curW().get(x, y + 1)].solid) return false;

    curW().setBlock(x, y, blockId, 0);

    if (blockId == B_FURNACE) furnaces.push_back({x, y, dimension, Slot(), Slot(), Slot(), 0, 0, 0});
    else if (blockId == B_SPAWNER) spawners.push_back((y * WORLD_W + x) | (dimension << 31));
    else if (blockId == B_CHEST) curW().chests[(uint32_t)(y * WORLD_W + x)] = {};

    // 重力方块立即下落
    if (g_blocks[blockId].gravity && !g_blocks[curW().get(x, y + 1)].solid) {
        curW().setRaw(x, y, B_AIR, 0);
        if ((int)fallings.size() < MAX_FALLING)
            fallings.push_back({blockId, (float)x, (float)y, 0, true});
    }
    sfx("place");
    return true;
}

void GameState::igniteTntBlock(int x, int y) {
    if (curW().get(x, y) != B_TNT) return;
    curW().setBlock(x, y, B_AIR, 0);
    if ((int)tnts.size() < MAX_TNTS)
        tnts.push_back({(float)x + 0.5f, (float)(y + 1), 0, 0, 1.5f, false, true});
    sfx("fuse");
}

void GameState::explodeAt(float cx, float cy, float radius) {
    curW().explode(cx, cy, radius, [&](int x, int y, int oldId) {
        if (oldId == B_CHEST) {
            uint32_t key = (uint32_t)(y * WORLD_W + x);
            auto it = curW().chests.find(key);
            if (it != curW().chests.end()) {
                for (const auto& s : it->second)
                    if (!s.empty()) spawnDrop(s.itemId, s.count, x + 0.5f, y + 0.3f, randf(-2, 2), randf(-4, -1), 0.3f, s.dur);
                curW().chests.erase(it);
            }
        } else if (oldId == B_FURNACE) {
            for (int i = 0; i < (int)furnaces.size(); i++) {
                if (furnaces[i].x == x && furnaces[i].y == y && furnaces[i].dim == dimension) {
                    FurnaceRec& fr = furnaces[i];
                    const Slot* ss[3] = {&fr.in, &fr.fuel, &fr.out};
                    for (const Slot* s : ss)
                        if (!s->empty()) spawnDrop(s->itemId, s->count, x + 0.5f, y + 0.3f, randf(-2, 2), randf(-4, -1), 0.3f, s->dur);
                    furnaces.erase(furnaces.begin() + i);
                    break;
                }
            }
        } else if (oldId == B_SPAWNER) {
            int key = (y * WORLD_W + x) | (dimension << 31);
            for (auto it = spawners.begin(); it != spawners.end(); ++it)
                if (*it == key) { spawners.erase(it); break; }
        }
    });

    // 伤害实体
    float r2 = radius * 1.7f;
    {
        float dx = player.x - cx, dy = (player.y - 0.9f) - cy;
        float d = std::sqrt(dx * dx + dy * dy);
        if (d < r2) {
            int dmg = (int)std::ceil(19.0f * (1.0f - d / r2));
            float kn = 9.0f * (1.0f - d / r2) + 3;
            player.vx += (d > 0.01f ? dx / d : 1) * kn;
            player.vy -= kn * 0.8f;
            damagePlayer(dmg, "被炸死了");
        }
    }
    for (auto& m : mobs) {
        if (!m.active) continue;
        float dx = m.x - cx, dy = (m.y - 0.5f) - cy;
        float d = std::sqrt(dx * dx + dy * dy);
        if (d < r2) {
            int dmg = (int)std::ceil(19.0f * (1.0f - d / r2));
            float kn = 9.0f * (1.0f - d / r2) + 3;
            m.vx += (d > 0.01f ? dx / d : 1) * kn;
            m.vy -= kn * 0.8f;
            damageMob((int)(&m - mobs.data()), dmg, 0, 0);
        }
    }

    // 链式引燃
    int r = (int)std::ceil(radius) + 2;
    int x0 = clampi((int)cx - r, 0, WORLD_W - 1), x1 = clampi((int)cx + r, 0, WORLD_W - 1);
    int y0 = clampi((int)cy - r, 0, WORLD_H - 1), y1 = clampi((int)cy + r, 0, WORLD_H - 1);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (curW().get(x, y) == B_TNT) igniteTntBlock(x, y);
    for (auto& t : tnts) {
        if (!t.active) continue;
        float d = distf(t.x, t.y - 0.5f, cx, cy);
        if (d < radius + 1.5f) t.fuse = std::min(t.fuse, 0.2f + randf() * 0.5f);
    }

    // 效果
    addShake(0.55f);
    sfx("explode");
    spawnParticles(cx, cy, 34, rgb(255, 160, 40), 7.0f);
    spawnParticles(cx, cy, 26, rgb(90, 90, 90), 5.0f);
    spawnParticles(cx, cy, 16, rgb(40, 40, 40), 3.5f);
}

void GameState::spawnParticles(float x, float y, int count, Color c, float speed) {
    for (int i = 0; i < count; i++) {
        if ((int)particles.size() >= MAX_PARTS) particles.erase(particles.begin());
        float a = randf() * 6.283f;
        float sp = speed * (0.3f + randf() * 0.7f);
        particles.push_back({x, y, std::cos(a) * sp, std::sin(a) * sp - 1.5f,
                             0.4f + randf() * 0.7f, 0.4f + randf() * 0.7f,
                             c, 2 + randInt(0, 2), true});
    }
}

void GameState::showMessage(const std::string& msg) {
    message = msg;
    messageT = 3.2f;
}

void GameState::addShake(float amount) {
    shakeT = std::max(shakeT, amount);
}

// ================= 右键使用 =================
void GameState::eatHeld() {
    int held = heldItem();
    if (held < B_COUNT || held >= I_COUNT) return;
    const ItemDef& d = g_items[held];
    if (d.food <= 0) return;
    if (player.hunger >= player.maxHunger && held != I_ROTTEN_FLESH) {
        showMessage("现在已经吃饱了");
        return;
    }
    player.hunger = std::min(player.maxHunger, player.hunger + d.food);
    if (held == I_ROTTEN_FLESH && chance(0.3f)) {
        player.hunger = std::max(0, player.hunger - 2);
        showMessage("腐肉好像不太新鲜...");
    }
    consumeHeld(1);
    sfx("eat");
    spawnParticles(player.x, player.y - 1.2f, 6, d.color, 1.5f);
}

void GameState::useItemOnTarget() {
    int bx, by;
    if (!targetBlockAt(bx, by)) return;
    float wx, wy;
    aimWorldPos(wx, wy);
    float bcx = bx + 0.5f, bcy = by + 0.5f;
    float pcx = player.x, pcy = player.y - 0.9f;
    float d2block = distf(pcx, pcy, bcx, bcy);
    if (d2block > REACH + 0.6f) return;

    int b = curW().get(bx, by);
    int held = heldItem();

    // 1. 打开容器 UI
    if (b == B_CRAFT) { openPanel(Panel::CRAFT3); sfx("click"); return; }
    if (b == B_FURNACE) {
        for (int i = 0; i < (int)furnaces.size(); i++)
            if (furnaces[i].x == bx && furnaces[i].y == by && furnaces[i].dim == dimension) { openFurnace = i; openPanel(Panel::FURNACE); sfx("click"); return; }
        return;
    }
    if (b == B_CHEST) {
        chestKey = by * WORLD_W + bx;
        openPanel(Panel::CHEST);
        sfx("click");
        return;
    }
    // 1.5 传送门：右键直接穿越
    if (b == B_NETHER_PORTAL) { travelPortal(); return; }

    // 2. 村民互动
    for (auto& m : mobs) {
        if (!m.active || m.type != MT_VILLAGER) continue;
        if (distf(player.x, player.y - 0.9f, m.x, m.y - 0.9f) > 3.0f) continue;
        m.faceDir = player.x > m.x ? 1 : -1;
        if (m.giftCd <= 0) {
            m.giftCd = 1.0f;
            float r = randf();
            int giftId;
            if (r < 0.30f) giftId = I_APPLE;
            else if (r < 0.55f) giftId = B_TORCH;
            else if (r < 0.70f) giftId = I_IRON_INGOT;
            else if (r < 0.76f) giftId = I_GOLD_INGOT;
            else giftId = I_COAL; //  annoying!
            spawnDrop(giftId, 1, m.x + (m.x > player.x ? 0.8f : -0.8f), m.y - 1.4f,
                      (m.x > player.x ? 1.5f : -1.5f), -3.0f, 0.8f);
            sfx("villager_hmm");
            showMessage(std::string("村民嗯嗯啊啊地给了你一些东西"));
        } else {
            sfx("villager_hmm");
            showMessage("村民今天已经给过你东西了");
        }
        return;
    }

    // 3. 打火石点火
    if (held == I_FLINT_STEEL) {
        if (b == B_TNT) {
            igniteTntBlock(bx, by);
            Slot& s = inv[selectedSlot];
            if (s.dur > 0) {
                s.dur--;
                if (s.dur <= 0) { s.clear(); sfx("tool_break"); }
            }
            return;
        }
        if (b == B_OBSIDIAN) {
            if (ignitePortalAt(bx, by)) {
                Slot& s = inv[selectedSlot];
                if (s.dur > 0) {
                    s.dur--;
                    if (s.dur <= 0) { s.clear(); sfx("tool_break"); }
                }
            } else {
                showMessage("需要一个完整的黑曜石门框（内空 2x3 以上）");
            }
            return;
        }
        return;
    }

    // 4. 食物
    if (held >= B_COUNT && g_items[held].food > 0) {
        eatHeld();
        return;
    }

    // 5. 放置方块
    if (itemIsBlock(held) && heldCount() > 0) {
        if (placeBlock(bx, by, held) && !player.creative) {
            consumeHeld(1);
        }
    }
}

void GameState::dropHeld(bool whole) {
    Slot& s = inv[selectedSlot];
    if (s.empty()) return;
    int n = whole ? s.count : 1;
    float vx = player.faceDir * (5.0f + randf()), vy = -2.0f + randf();
    spawnDrop(s.itemId, n, player.x + player.faceDir * 0.7f, player.y - 1.1f, vx, vy, 1.2f, s.dur);
    s.count -= n;
    if (s.count <= 0) s.clear();
    sfx("click");
}

// ================= UI 容器点击 =================
void GameState::refreshCraftOutput() {
    int size = craftGridSize;
    int item = 0, count = 0;
    std::vector<Slot> g;
    g.assign(craftGrid, craftGrid + size * size);
    int ri = matchRecipe(g.data(), size, &item, &count);
    craftOutItem = (ri >= 0) ? item : 0;
    craftOutCount = (ri >= 0) ? count : 0;
}

void GameState::openPanel(Panel p) {
    panel = p;
    if (p == Panel::CRAFT3) craftGridSize = 3;
    else if (p == Panel::INVENTORY) craftGridSize = 2;
    if (p == Panel::CRAFT3 || p == Panel::INVENTORY) refreshCraftOutput();
}

void GameState::togglePanel(Panel p) {
    if (panel == p) {
        closePanelReturnCursor();
        panel = Panel::NONE;
    } else if (panel == Panel::NONE) {
        openPanel(p);
    } else {
        // 已在别的面板：切换
        closePanelReturnCursor();
        openPanel(p);
    }
}

void GameState::closePanelReturnCursor() {
    if (!cursorSlot.empty()) {
        int left = addItem(cursorSlot.itemId, cursorSlot.count, cursorSlot.dur);
        if (left > 0) spawnDrop(cursorSlot.itemId, left, player.x, player.y - 1, 0, -2);
        cursorSlot.clear();
    }
    // 关闭面板时把合成格里的物品放回背包（放不下则掉落），防止物品卡死在格子里
    for (auto& s : craftGrid) {
        if (s.empty()) continue;
        int left = addItem(s.itemId, s.count, s.dur);
        if (left > 0) spawnDrop(s.itemId, left, player.x, player.y - 1, 0, -2);
        s.clear();
    }
    if (panel == Panel::FURNACE) openFurnace = -1;
    if (panel == Panel::CHEST) chestKey = -1;
}

void GameState::trySlotClick(Container c, int index, bool right) {
    auto slotPtr = [&](Container cc, int ii) -> Slot* {
        switch (cc) {
            case Container::INV: return (ii >= 0 && ii < INV_SIZE) ? &inv[ii] : nullptr;
            case Container::CRAFT_GRID: return (ii >= 0 && ii < 9) ? &craftGrid[ii] : nullptr;
            case Container::F_IN:
            case Container::F_FUEL:
            case Container::F_OUT: {
                if (openFurnace < 0 || openFurnace >= (int)furnaces.size()) return nullptr;
                FurnaceRec& fr = furnaces[openFurnace];
                return cc == Container::F_IN ? &fr.in : (cc == Container::F_FUEL ? &fr.fuel : &fr.out);
            }
            case Container::CHEST_SLOT: {
                if (chestKey < 0) return nullptr;
                auto it = curW().chests.find((uint32_t)chestKey);
                if (it == curW().chests.end()) return nullptr;
                std::vector<Slot>& v = it->second;
                // 压缩到 27 格显示
                while ((int)v.size() < 27) v.push_back(Slot());
                if (v.size() > 27) v.resize(27);
                return (ii >= 0 && ii < 27) ? &v[ii] : nullptr;
            }
            default: return nullptr;
        }
    };

    if (c == Container::CRAFT_OUT) {
        if (craftOutItem > 0 && (cursorSlot.empty() || cursorSlot.itemId == craftOutItem)) {
            {
                int take = right ? 1 : craftOutCount;
                take = std::min(take, craftOutCount);
                // 消耗合成格
                for (auto& s : craftGrid) {
                    if (!s.empty()) {
                        s.count--;
                        if (s.count <= 0) s.clear();
                    }
                }
                int dur = -1;
                if (craftOutItem >= B_COUNT && g_items[craftOutItem].durability > 0)
                    dur = g_items[craftOutItem].durability;
                cursorSlot = {craftOutItem, take, dur};
                refreshCraftOutput();
                sfx("craft");
            }
        }
        return;
    }

    Slot* s = slotPtr(c, index);
    if (!s) return;

    if (right) {
        if (cursorSlot.empty()) {
            if (!s->empty()) {
                int half = (s->count + 1) / 2;
                cursorSlot = {*s};
                cursorSlot.count = half;
                s->count -= half;
                if (s->count <= 0) s->clear();
            }
        } else {
            if (s->empty()) {
                *s = cursorSlot;
                cursorSlot.clear();
            } else if (s->itemId == cursorSlot.itemId && s->count < maxStackOf(s->itemId)) {
                s->count++;
                cursorSlot.count--;
                if (cursorSlot.count <= 0) cursorSlot.clear();
            }
        }
    } else {
        if (cursorSlot.empty()) {
            if (!s->empty()) {
                cursorSlot = *s;
                s->clear();
            }
        } else {
            if (s->empty()) {
                *s = cursorSlot;
                cursorSlot.clear();
            } else if (s->itemId == cursorSlot.itemId) {
                int ms = maxStackOf(s->itemId);
                int can = ms - s->count;
                if (can > 0) {
                    int mv = std::min(can, cursorSlot.count);
                    s->count += mv;
                    cursorSlot.count -= mv;
                    if (cursorSlot.count <= 0) cursorSlot.clear();
                } else {
                    std::swap(*s, cursorSlot);
                }
            } else {
                std::swap(*s, cursorSlot);
            }
        }
    }
    if (c == Container::CRAFT_GRID || c == Container::INV) refreshCraftOutput();
}

// ================= 刷怪 =================
static bool spawnHostileAt(GameState& g, Mob& m) {
    // 在玩家附近寻找黑暗处
    for (int tries = 0; tries < 40; tries++) {
        float ang = randf() * 6.283f;
        float d = 24.0f + randf() * 24.0f;
        int x = (int)std::floorf(g.player.x + std::cos(ang) * d);
        if (x < 2 || x >= WORLD_W - 2) continue;
        int y = (int)std::floorf(g.player.y + (randf() * 40.0f - 24.0f));
        if (y < 2 || y >= WORLD_H - 3) continue;
        if (g.curW().get(x, y) != B_AIR || g.curW().get(x, y - 1) != B_AIR) continue;
        if (!g_blocks[g.curW().get(x, y + 1)].solid) continue;
        int below = g.curW().get(x, y + 1);
        if (g_blocks[below].fluid) continue;
        if (g.lightAt(x + 0.5f, y + 0.5f) >= 7) continue;
        if (g.dimension == 1) {
            // 下界怪物池
            float r = randf();
            if (r < 0.38f) m.type = MT_BLAZE;
            else if (r < 0.74f) m.type = MT_MAGMA_CUBE;
            else m.type = MT_GHAST;
        } else {
            m.type = MT_ZOMBIE;
            float r = randf();
            if (r < 0.45f) m.type = MT_ZOMBIE;
            else if (r < 0.70f) m.type = MT_CREEPER;
            else if (r < 0.90f) m.type = MT_SPIDER;
            else m.type = MT_SLIME_BIG;
        }
        const MobDef& def = g_mobs[m.type];
        m.x = x + 0.5f;
        m.y = y + 1.0f; // 脚部
        m.vx = m.vy = 0;
        m.health = m.maxHealth = def.health;
        m.active = true;
        m.fuse = -1;
        return true;
    }
    return false;
}

static void trySpawnPassive(GameState& g) {
    for (int tries = 0; tries < 24; tries++) {
        float ang = randf() * 6.283f;
        float d = 24.0f + randf() * 40.0f;
        int x = (int)std::floorf(g.player.x + std::cos(ang) * d);
        if (x < 2 || x >= WORLD_W - 2) continue;
        int sy = g.curW().surfaceY(x);
        if (sy < 1) continue;
        if (g.curW().get(x, sy) != B_GRASS) continue;
        if (g.curW().get(x, sy - 1) != B_AIR || g.curW().get(x, sy - 2) != B_AIR) continue;
        if (g.daylight() < 0.5f) continue;
        Mob m;
        float r = randf();
        m.type = (r < 0.45f) ? MT_PIG : (r < 0.9f) ? MT_COW : MT_VILLAGER;
        const MobDef& def = g_mobs[m.type];
        m.x = x + 0.5f;
        m.y = (float)sy;
        m.health = m.maxHealth = def.health;
        m.active = true;
        m.giftCd = 0;
        g.mobs.push_back(m);
        return;
    }
}

// ================= 主更新 =================
void GameState::tick(float dt) {
    if (screen != Screen::PLAY) {
        // 菜单/死亡界面只更新粒子与震动
        if (screen == Screen::DEAD) {
            // 死亡界面：世界静止
        }
        shakeT = std::max(0.0f, shakeT - dt * 2.2f);
        messageT = std::max(0.0f, messageT - dt);
        return;
    }

    gameTimeSec += dt;
    portalCd = std::max(0.0f, portalCd - dt);
    float prevDay = dayTime;
    dayTime += dt / (DAY_LENGTH_MS / 1000.0f);
    if (dayTime >= 1.0f) {
        dayTime -= 1.0f;
        dayCount++;
        for (auto& m : mobs)
            if (m.type == MT_VILLAGER && m.giftCd > 0) m.giftCd -= 1.0f;
    }
    (void)prevDay;

    // 世界流体 + 随机刻
    curW().updateFluids(6000);
    randomTickT += dt;
    if (randomTickT >= 1.5f) {
        randomTickT = 0;
        curW().randomTick();
    }

    updatePlayer(dt);
    updateMobs(dt);
    updateTnts(dt);
    updateFallings(dt);
    updateDrops(dt);
    updateParticles(dt);
    updateFurnaces(dt);
    updateSpawners(dt);
    updateMobSpawning(dt);
    updateFireballs(dt);
    fireballs.erase(std::remove_if(fireballs.begin(), fireballs.end(),
                                   [](const Fireball& f) { return !f.active; }),
                    fireballs.end());

    // 震动/消息
    shakeT = std::max(0.0f, shakeT - dt * 2.2f);
    if (shakeT > 0) {
        shakeX = (randf() * 2 - 1) * shakeT * 14.0f;
        shakeY = (randf() * 2 - 1) * shakeT * 14.0f;
    } else { shakeX = shakeY = 0; }
    messageT = std::max(0.0f, messageT - dt);

    // 自动保存
    autoSaveT += dt;
    if (autoSaveT >= 180.0f && panel == Panel::NONE) {
        autoSaveT = 0;
        if (saveToSlot(5)) showMessage("已自动保存");
    }

    // 清理失活实体
    drops.erase(std::remove_if(drops.begin(), drops.end(), [](const ItemDrop& d) { return !d.active; }), drops.end());
    mobs.erase(std::remove_if(mobs.begin(), mobs.end(), [](const Mob& m) { return !m.active; }), mobs.end());
    tnts.erase(std::remove_if(tnts.begin(), tnts.end(), [](const TntEnt& t) { return !t.active; }), tnts.end());
    fallings.erase(std::remove_if(fallings.begin(), fallings.end(), [](const FallingBlock& f) { return !f.active; }), fallings.end());
    particles.erase(std::remove_if(particles.begin(), particles.end(), [](const Particle& p) { return !p.active; }), particles.end());
}

void GameState::updatePlayer(float dt) {
    Player& p = player;
    p.attackCd = std::max(0.0f, p.attackCd - dt);
    p.hurtFlash = std::max(0.0f, p.hurtFlash - dt);
    p.cactusCd = std::max(0.0f, p.cactusCd - dt);
    p.swingAnim = std::max(0.0f, p.swingAnim - dt * 3.0f);

    // 环境检测
    int feetCell = (int)std::floorf(p.y - 0.1f);
    int headCell = (int)std::floorf(p.y - PLAYER_H + 0.3f);
    int bodyCell = (int)std::floorf(p.y - 0.9f);
    p.inWater = curW().get((int)std::floorf(p.x), feetCell) == B_WATER ||
                curW().get((int)std::floorf(p.x), bodyCell) == B_WATER;
    p.headInWater = curW().get((int)std::floorf(p.x), headCell) == B_WATER;
    p.inLava = curW().get((int)std::floorf(p.x), bodyCell) == B_LAVA ||
               curW().get((int)std::floorf(p.x), feetCell) == B_LAVA;

    // 水平移动
    bool uiOpen = panel != Panel::NONE;
    float speed = WALK_SPEED;
    if (keySprint) speed = SPRINT_SPEED;
    if (keySneak) speed *= 0.4f;
    if (p.inWater || p.inLava) speed *= 0.45f;
    if (p.flying) speed *= 1.8f;
    // 灵魂沙减速
    if (p.onGround && curW().get((int)std::floorf(p.x), (int)std::floorf(p.y + 0.001f)) == B_SOUL_SAND)
        speed *= 0.45f;
    float target = 0;
    if (!uiOpen) {
        if (keyLeft) target -= speed;
        if (keyRight) target += speed;
    }
    if (target != 0) {
        p.faceDir = target > 0 ? 1 : -1;
        p.walkAnim += dt * speed * 1.7f;
    }
    float accel = p.onGround || p.flying ? 42.0f : 13.0f;
    p.vx += clampf(target - p.vx, -accel * dt, accel * dt);
    if (target == 0) {
        float fr = p.onGround || p.flying ? 14.0f : 2.0f;
        p.vx -= p.vx * std::min(1.0f, fr * dt);
        if (std::fabs(p.vx) < 0.05f) p.vx = 0;
    }

    // 垂直移动
    if (p.flying) {
        p.vy = 0;
        if (keyUp) p.vy = -8.0f;
        if (keyDown) p.vy = 8.0f;
        p.wasFalling = false;
    } else if (p.inWater || p.inLava) {
        float g = p.inLava ? 12.0f : 7.0f;
        p.vy += g * dt;
        if (keyUp) p.vy -= 26.0f * dt;
        p.vy = clampf(p.vy, p.inLava ? -2.5f : -4.0f, p.inLava ? 1.5f : 3.5f);
        p.wasFalling = false;
    } else {
        p.vy += GRAVITY * dt;
        if (keyUp && p.onGround && !uiOpen) {
            p.vy = -JUMP_VY;
            p.onGround = false;
            sfx("jump");
        }
        p.vy = clampf(p.vy, -38.0f, 38.0f);
        if (!p.onGround && p.vy > 1.0f && !p.wasFalling) {
            p.wasFalling = true;
            p.fallStartY = p.y;
        }
    }

    bool hitX = false;
    moveEntity(curW(), p.x, p.y, p.vx, p.vy, PLAYER_W / 2, PLAYER_H, dt, p.onGround, hitX);

    // 落地
    if (p.onGround) {
        if (p.wasFalling) {
            float dist = p.y - p.fallStartY;
            if (dist > 3.2f && !p.inWater && !p.flying) {
                int dmg = (int)(dist - 3.0f);
                if (dmg > 0) damagePlayer(dmg, "摔死了");
            }
            p.wasFalling = false;
        }
    }

    // 边界
    p.x = clampf(p.x, 1.0f, WORLD_W - 1.0f);
    if (p.y > WORLD_H + 16.0f) {
        p.y = WORLD_H + 16.0f;
        damagePlayer(999, "掉出了世界");
    }
    if (p.y < 0) { p.y = 0; p.vy = 0; }

    // 传送门穿越检测（玩家碰到传送门方块）
    if (portalCd <= 0.0f && panel == Panel::NONE && screen == Screen::PLAY) {
        int px0 = (int)std::floorf(p.x - PLAYER_W / 2), px1 = (int)std::floorf(p.x + PLAYER_W / 2 - 0.001f);
        int py0 = (int)std::floorf(p.y - PLAYER_H), py1 = (int)std::floorf(p.y - 0.001f);
        bool inPortal = false;
        for (int yy = py0; yy <= py1 && !inPortal; yy++)
            for (int xx = px0; xx <= px1 && !inPortal; xx++)
                if (curW().get(xx, yy) == B_NETHER_PORTAL) inPortal = true;
        if (inPortal) travelPortal();
    }

    // 环境伤害
    if (p.inLava) {
        if (p.cactusCd <= 0) { damagePlayer(3, "岩浆烫死了"); p.cactusCd = 0.8f; }
        spawnParticles(p.x, p.y - 0.5f, 2, rgb(255, 140, 30), 2);
    }
    // 岩浆块烫脚
    if (p.onGround && curW().get((int)std::floorf(p.x), (int)std::floorf(p.y + 0.001f)) == B_MAGMA) {
        if (p.cactusCd <= 0) { damagePlayer(1, "被岩浆块烫死了"); p.cactusCd = 0.5f; }
        spawnParticles(p.x, p.y - 0.2f, 2, rgb(255, 140, 30), 2);
    }
    // 仙人掌
    for (int dx = -1; dx <= 1; dx++)
        for (int dy = -1; dy <= 1; dy++) {
            if (curW().get((int)std::floorf(p.x) + dx, (int)std::floorf(p.y - 0.9f) + dy) == B_CACTUS) {
                if (p.cactusCd <= 0) { damagePlayer(1, "被仙人掌扎死了"); p.cactusCd = 0.6f; }
            }
        }

    // 溺水
    if (p.headInWater && !p.creative) {
        p.breath -= dt * 30.0f;
        if (p.breath <= 0) {
            p.breath = 0;
            p.drownTimer += dt;
            if (p.drownTimer >= 1.2f) {
                p.drownTimer = 0;
                damagePlayer(2, "淹死了");
            }
        }
        if (chance(0.1f)) spawnParticles(p.x, p.y - PLAYER_H + 0.2f, 1, rgb(180, 220, 255), 1);
    } else {
        p.breath = std::min(p.maxBreath, (int)(p.breath + dt * 120.0f));
        p.drownTimer = 0;
    }

    // 饥饿
    if (!p.creative) {
        float drain = 0.022f; // 每秒饥饿点
        if (keySprint && (keyLeft || keyRight)) drain += 0.05f;
        if (mouseLeft) drain += 0.02f;
        if (std::fabs(p.vx) > 0.5f) drain += 0.012f;
        p.hungerAcc += drain * dt;
        if (p.hungerAcc >= 1.0f) {
            p.hungerAcc -= 1.0f;
            if (p.hunger > 0) p.hunger--;
        }
        if (p.hunger <= 0) {
            p.starveTimer += dt;
            if (p.starveTimer >= 4.0f) {
                p.starveTimer = 0;
                damagePlayer(1, "饿死了");
            }
        } else p.starveTimer = 0;
        // 回复
        if (p.hunger >= 17 && p.health < p.maxHealth) {
            p.regenTimer += dt;
            if (p.regenTimer >= 3.5f) {
                p.regenTimer = 0;
                p.health++;
                p.hungerAcc += 0.35f;
            }
        } else p.regenTimer = 0;
    } else {
        p.health = p.maxHealth;
        p.hunger = p.maxHunger;
        p.breath = p.maxBreath;
    }

    // ---- 挖掘 / 攻击 ----
    if (panel == Panel::NONE) {
        float wx, wy;
        aimWorldPos(wx, wy);
        int bx = (int)std::floorf(wx), by = (int)std::floorf(wy);
        bool inReach = targetBlockAt(bx, by);

        // 攻击怪物优先
        bool attacked = false;
        if (mouseLeft && p.attackCd <= 0 && inReach) {
            for (int i = 0; i < (int)mobs.size(); i++) {
                Mob& m = mobs[i];
                if (!m.active) continue;
                const MobDef& def = g_mobs[m.type];
                if (wx >= m.x - def.width / 2 - 0.25f && wx <= m.x + def.width / 2 + 0.25f &&
                    wy >= m.y - def.height - 0.25f && wy <= m.y + 0.25f) {
                    if (distf(p.x, p.y - 0.9f, m.x, m.y - def.height * 0.5f) > REACH + 1.0f) continue;
                    int held = heldItem();
                    int dmg = (held >= B_COUNT) ? g_items[held].damage : 1;
                    float kx = (m.x > p.x ? 1 : -1) * 5.5f;
                    damageMob(i, dmg, kx, -3.0f);
                    p.attackCd = 0.45f;
                    p.swingAnim = 1;
                    attacked = true;
                    // 耐久
                    Slot& s = inv[selectedSlot];
                    if (!s.empty() && s.dur > 0) {
                        s.dur--;
                        if (s.dur <= 0) { s.clear(); sfx("tool_break"); showMessage("工具损坏了！"); }
                    }
                    break;
                }
            }
        }

        if (!attacked && inReach && mouseLeft && isBreakable(curW().get(bx, by))) {
            int b = curW().get(bx, by);
            if (p.creative) {
                if (mouseLPressed) {
                    breakBlock(bx, by, true);
                    mouseLPressed = false;
                }
            } else {
                if (bx != p_mineX || by != p_mineY) {
                    p_mineX = bx; p_mineY = by; p_mineProgress = 0;
                }
                float mult = 1.0f;
                int held = heldItem();
                if (held >= B_COUNT && toolMatchesClass(g_items[held].toolType, g_blocks[b].tool))
                    mult = toolSpeedMult(held);
                float rate = mult / std::max(0.05f, g_blocks[b].hardness);
                p_mineProgress += rate * dt;
                p.swingAnim = 1;
                if (chance(dt * 8.0f)) spawnParticles(bx + 0.5f, by + 0.5f, 1, g_blocks[b].color, 1.5f);
                if (p_mineProgress >= 1.0f) {
                    breakBlock(bx, by, true);
                    p_mineProgress = 0;
                    p_mineX = -1;
                }
            }
        } else if (!mouseLeft) {
            p_mineX = -1; p_mineY = -1; p_mineProgress = 0;
        }

        // 右键（边沿触发）
        if (mouseRPressed) {
            mouseRPressed = false;
            useItemOnTarget();
        }
    }
}

// 挖掘状态在类内声明（game.h），此处不再重复定义。

void GameState::updateMobs(float dt) {
    float dayF = daylight();
    for (auto& m : mobs) {
        if (!m.active) continue;
        const MobDef& def = g_mobs[m.type];
        m.hurtFlash = std::max(0.0f, m.hurtFlash - dt);
        m.attackCd = std::max(0.0f, m.attackCd - dt);
        m.shootCd = std::max(0.0f, m.shootCd - dt);
        m.aiTimer -= dt;

        float dx = player.x - m.x;
        float dy = (player.y - 0.9f) - (m.y - def.height * 0.5f);
        float d = std::sqrt(dx * dx + dy * dy);

        bool inWaterM = curW().get((int)std::floorf(m.x), (int)std::floorf(m.y - 0.4f)) == B_WATER;
        bool flyingMob = (m.type == MT_BLAZE || m.type == MT_GHAST);

        if (def.hostile) {
            bool chase = d < 18.0f;
            if (chase) {
                float dir = dx > 0 ? 1 : -1;
                if (m.type == MT_CREEPER) {
                    // 苦力怕：靠近后引爆
                    if (d < 2.6f && std::fabs(dy) < 2.2f) {
                        if (m.fuse < 0) {
                            m.fuse = 1.5f;
                            sfx("hiss");
                        }
                        m.fuse -= dt;
                        m.vx *= 0.8f;
                        if (m.fuse <= 0) {
                            explodeAt(m.x, m.y - def.height * 0.5f, 2.9f);
                            m.active = false;
                            continue;
                        }
                    } else {
                        m.fuse = -1;
                        m.vx = dir * def.speed * (inWaterM ? 0.5f : 1.0f);
                    }
                } else if (m.type == MT_SLIME_BIG || m.type == MT_SLIME_SMALL || m.type == MT_MAGMA_CUBE) {
                    // 史莱姆/岩浆怪跳跃
                    m.hopTimer -= dt;
                    if (m.onGround && m.hopTimer <= 0) {
                        m.vy = -7.5f;
                        m.vx = dir * def.speed * 1.6f;
                        m.hopTimer = 1.1f + randf() * 0.5f;
                    } else if (m.onGround) {
                        m.vx *= 0.85f;
                    }
                } else if (flyingMob) {
                    // 烈焰人/恶魂：飞向玩家并悬停，发射火球
                    float wantY = (player.y - 1.2f) - (m.type == MT_GHAST ? 3.5f : 0.8f);
                    float dyv = wantY - (m.y - def.height * 0.5f);
                    m.vy = clampf(dyv * 1.8f + std::sin(gameTimeSec * 1.9f + m.x * 0.7f) * 0.9f, -3.2f, 3.2f);
                    if (d > 3.4f) m.vx = dir * def.speed;
                    else if (d < 1.8f) m.vx = -dir * def.speed * 0.7f;
                    else m.vx *= 0.85f;
                    m.faceDir = dir;
                    if (d < (m.type == MT_GHAST ? 22.0f : 14.0f)) {
                        if (m.shootCd <= 0) {
                            m.shootCd = (m.type == MT_GHAST) ? (3.2f + randf() * 2.2f) : (1.9f + randf() * 1.1f);
                            spawnFireballFrom(m);
                        }
                    }
                } else {
                    m.vx = dir * def.speed * (inWaterM ? 0.5f : 1.0f);
                    // 遇到墙跳：预判前方一格脚下有墙
                    int fx = (int)std::floorf(m.x + dir * (def.width / 2 + 0.2f));
                    int fy = (int)std::floorf(m.y - 0.5f);
                    if (m.onGround && g_blocks[curW().get(fx, fy)].solid)
                        m.vy = -8.6f;
                }
                // 接触攻击
                if (def.damage > 0 && d < 1.35f + def.width * 0.5f && m.attackCd <= 0 && std::fabs(dy) < 2.0f) {
                    damagePlayer(def.damage, "被" + std::string(def.name) + "打死了");
                    float kx = (player.x > m.x ? 1 : -1) * 6.0f;
                    player.vx += kx;
                    player.vy -= 2.5f;
                    m.attackCd = 1.0f;
                }
            } else {
                // 游荡
                if (m.aiTimer <= 0) {
                    m.wanderDir = randf() < 0.5f ? -1 : (randf() < 0.5f ? 1 : 0);
                    m.aiTimer = 1.5f + randf() * 2.5f;
                }
                m.vx = m.wanderDir * def.speed * 0.5f;
                if (flyingMob) {
                    m.vy = std::sin(gameTimeSec * 1.3f + m.x * 1.1f) * 0.9f;
                } else if (m.vx != 0 && m.onGround) {
                    int fx = (int)std::floorf(m.x + (m.vx > 0 ? 1 : -1) * (def.width / 2 + 0.2f));
                    int fy = (int)std::floorf(m.y - 0.5f);
                    if (g_blocks[curW().get(fx, fy)].solid) m.vy = -8.0f;
                }
            }

            // 僵尸白天燃烧
            if (def.burnsInDay && dayF > 0.55f) {
                int hx = (int)std::floorf(m.x), hy = (int)std::floorf(m.y - def.height + 0.3f);
                if (curW().skyExposed(hx, hy) && curW().skyAt(hx, hy) >= 13) {
                    m.burnTimer += dt;
                    if (chance(dt * 10.0f)) spawnParticles(m.x, m.y - def.height * 0.6f, 1, rgb(255, 150, 40), 1.5f);
                    if (m.burnTimer >= 1.0f) {
                        m.burnTimer = 0;
                        m.health -= 2;
                        if (m.health <= 0) {
                            m.active = false;
                            spawnParticles(m.x, m.y - 0.8f, 10, rgb(90, 90, 90), 2.5f);
                            continue;
                        }
                    }
                } else m.burnTimer = 0;
            }
        } else {
            //  Passive：随机游走
            if (m.aiTimer <= 0) {
                m.wanderDir = randf() < 0.4f ? 0 : (randf() < 0.5f ? -1 : 1);
                m.aiTimer = 2.0f + randf() * 4.0f;
                if (m.type == MT_VILLAGER && chance(0.15f)) sfx("villager_hmm");
            }
            m.vx = m.wanderDir * def.speed;
            if (m.vx != 0) {
                m.faceDir = m.vx > 0 ? 1 : -1;
                // 避免走进水里/悬崖
                int fx = (int)std::floorf(m.x + (m.vx > 0 ? 1 : -1) * (def.width / 2 + 0.3f));
                int belowY = (int)std::floorf(m.y + 0.5f);
                int cur = curW().get(fx, belowY);
                if (!g_blocks[cur].solid || cur == B_WATER || cur == B_LAVA) {
                    m.wanderDir = -m.wanderDir;
                    m.vx = 0;
                }
            }
        }

        // 物理
        float g = inWaterM ? 8.0f : GRAVITY;
        if (!flyingMob) m.vy += g * dt;   // 飞行生物不受重力
        if (inWaterM && !flyingMob) {
            m.vy = clampf(m.vy, -3.0f, 2.5f);
            if (chance(dt * 2.0f) && m.type == MT_VILLAGER) { }
        }
        m.vy = clampf(m.vy, -30.0f, 30.0f);
        bool hitX = false;
        moveEntity(curW(), m.x, m.y, m.vx, m.vy, def.width / 2, def.height, dt, m.onGround, hitX);
        (void)hitX;

        // 掉出世界
        if (m.y > WORLD_H + 8) { m.active = false; continue; }
        // 岩浆
        if (curW().get((int)std::floorf(m.x), (int)std::floorf(m.y - 0.5f)) == B_LAVA) {
            m.health -= 6 * dt * 10.0f;
            if (chance(dt * 8.0f)) spawnParticles(m.x, m.y - 0.5f, 1, rgb(255, 140, 30), 1.5f);
            if (m.health <= 0) { m.active = false; continue; }
        }
        //  despawn
        float dFromPlayer = distf(m.x, m.y, player.x, player.y);
        if (def.hostile && dFromPlayer > 75.0f) { m.active = false; continue; }
        if (!def.hostile && dFromPlayer > 95.0f) { m.active = false; continue; }
    }
}

void GameState::updateTnts(float dt) {
    for (auto& t : tnts) {
        if (!t.active) continue;
        t.fuse -= dt;
        t.vy += GRAVITY * dt;
        t.vy = clampf(t.vy, -30, 30);
        bool onG = false, hitX = false;
        moveEntity(curW(), t.x, t.y, t.vx, t.vy, 0.45f, 0.9f, dt, onG, hitX);
        t.onGround = onG;
        t.vx *= 0.9f;
        if (chance(dt * 12.0f)) spawnParticles(t.x, t.y - 0.9f, 1, rgb(200, 200, 200), 1.0f);
        if (t.fuse <= 0) {
            t.active = false;
            explodeAt(t.x, t.y - 0.45f, 3.4f);
        }
    }
}

void GameState::updateFallings(float dt) {
    for (auto& f : fallings) {
        if (!f.active) continue;
        f.vy += 26.0f * dt;
        f.vy = std::min(f.vy, 30.0f);
        float ny = f.y + f.vy * dt;
        int cx = (int)std::floorf(f.x);
        int row = (int)std::floorf(ny);
        int below = curW().get(cx, row + 1);
        if (g_blocks[below].solid || g_blocks[below].fluid) {
            // 落地
            if (curW().get(cx, row) == B_AIR || g_blocks[curW().get(cx, row)].fluid) {
                curW().setBlock(cx, row, f.blockId, 0);
            } else {
                spawnDrop(f.blockId, 1, cx + 0.5f, row + 0.5f, 0, -1);
            }
            f.active = false;
            sfx("place");
            // 上方连锁
            if (g_blocks[curW().get(cx, row - 1)].gravity && (int)fallings.size() < MAX_FALLING) {
                int ab = curW().get(cx, row - 1);
                curW().setRaw(cx, row - 1, B_AIR, 0);
                fallings.push_back({ab, (float)cx, (float)(row - 1), 0, true});
            }
        } else {
            f.y = ny;
        }
        if (f.y > WORLD_H) f.active = false;
    }
}

void GameState::updateDrops(float dt) {
    for (auto& d : drops) {
        if (!d.active) continue;
        d.age += dt;
        // 物理
        bool inW = curW().get((int)std::floorf(d.x), (int)std::floorf(d.y)) == B_WATER;
        d.vy += (inW ? 6.0f : 22.0f) * dt;
        if (inW) d.vy = std::min(d.vy, 2.0f);
        d.vy = std::min(d.vy, 24.0f);
        float ny = d.y + d.vy * dt;
        int cx = (int)std::floorf(d.x);
        if (g_blocks[curW().get(cx, (int)std::floorf(ny + 0.3f))].solid) {
            d.vy = 0;
        } else {
            d.y = ny;
        }
        // 水平摩擦
        d.vx *= (inW ? 0.9f : 0.98f);
        d.x += d.vx * dt;
        if (d.x < 1) d.x = 1;
        if (d.x > WORLD_W - 1) d.x = WORLD_W - 1;
        if (d.y > WORLD_H) { d.active = false; continue; }

        // 拾取
        if (d.age > d.pickupDelay) {
            float pd = distf(d.x, d.y, player.x, player.y - 0.9f);
            if (pd < 1.5f) {
                int left = addItem(d.itemId, d.count, d.dur);
                if (left <= 0) {
                    d.active = false;
                    sfx("pickup");
                } else {
                    d.count = left;
                }
            }
        }
        // 合并
        if (d.age > 0.5f) {
            for (auto& o : drops) {
                if (&o == &d || !o.active || o.age < 0.5f) continue;
                if (o.itemId == d.itemId && distf(o.x, o.y, d.x, d.y) < 0.9f) {
                    int ms = maxStackOf(d.itemId);
                    int total = o.count + d.count;
                    if (total <= ms) {
                        o.count = total;
                        d.active = false;
                    }
                }
            }
        }
    }
}

void GameState::updateParticles(float dt) {
    for (auto& p : particles) {
        if (!p.active) continue;
        p.life -= dt;
        if (p.life <= 0) { p.active = false; continue; }
        p.vy += 16.0f * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        // 简单碰撞：碰到实心就消失
        if (g_blocks[curW().get((int)std::floorf(p.x), (int)std::floorf(p.y))].solid) {
            p.vy = 0; p.vx *= 0.5f;
        }
    }
}

void GameState::updateFurnaces(float dt) {
    for (auto& fr : furnaces) {
        if (fr.dim != dimension) continue;   // 只更新当前维度的熔炉
        World& fw = fr.dim == 0 ? world : nether;
        int outId = smeltOutput(fr.in.itemId);
        bool smeltable = fr.in.itemId > 0 && outId > 0 &&
                         (fr.out.empty() || (fr.out.itemId == outId && fr.out.count < 64));
        bool wasLit = (fw.getMeta(fr.x, fr.y) & 1) != 0;
        if (fr.burnLeft <= 0 && smeltable && fuelBurnTime(fr.fuel.itemId) > 0) {
            fr.burnTotal = fr.burnLeft = (float)fuelBurnTime(fr.fuel.itemId);
            fr.fuel.count--;
            if (fr.fuel.count <= 0) fr.fuel.clear();
        }
        if (fr.burnLeft > 0) {
            fr.burnLeft -= dt;
            if (smeltable) {
                fr.cook += dt / 5.0f;
                if (fr.cook >= 1.0f) {
                    fr.cook = 0;
                    fr.in.count--;
                    if (fr.in.count <= 0) fr.in.clear();
                    if (fr.out.empty()) {
                        int dur = -1;
                        if (outId >= B_COUNT && g_items[outId].durability > 0) dur = g_items[outId].durability;
                        fr.out = {outId, 1, dur};
                    } else {
                        fr.out.count++;
                    }
                }
            } else {
                fr.cook = 0;
            }
            if (fr.burnLeft <= 0) fr.burnLeft = 0;
        }
        bool nowLit = fr.burnLeft > 0;
        if (nowLit != wasLit) {
            fw.setBlock(fr.x, fr.y, B_FURNACE, nowLit ? 1 : 0);
        }
    }
}

void GameState::updateSpawners(float dt) {
    spawnerT += dt;
    if (spawnerT < 2.0f) return;
    spawnerT = 0;
    for (int k : spawners) {
        int dim = (k >> 31) & 1;
        if (dim != dimension) continue;   // 只激活当前维度的刷怪笼
        int key = k & 0x7fffffff;
        int x = key % WORLD_W, y = key / WORLD_W;
        if (curW().get(x, y) != B_SPAWNER) continue;
        float d = distf(x + 0.5f, y + 0.5f, player.x, player.y);
        if (d > 18.0f) continue;
        if (lightAt(x + 0.5f, y + 0.5f) >= 10) continue;
        // 附近怪物数量
        int nearCount = 0;
        for (const auto& m : mobs)
            if (m.active && distf(m.x, m.y, x, y) < 9.0f) nearCount++;
        if (nearCount >= 6) continue;
        if (!chance(0.35f)) continue;
        // 在周围找空位生成
        for (int tries = 0; tries < 12; tries++) {
            int sx = x + randInt(-5, 5), sy = y + randInt(-4, 4);
            if (sx < 1 || sy < 1 || sx >= WORLD_W - 1 || sy >= WORLD_H - 2) continue;
            if (curW().get(sx, sy) != B_AIR || curW().get(sx, sy - 1) != B_AIR) continue;
            if (!g_blocks[curW().get(sx, sy + 1)].solid) continue;
            Mob m;
            m.type = (dimension == 1) ? (chance(0.5f) ? MT_BLAZE : MT_MAGMA_CUBE)
                                      : (chance(0.7f) ? MT_ZOMBIE : MT_SPIDER);
            const MobDef& def = g_mobs[m.type];
            m.x = sx + 0.5f;
            m.y = sy + 1.0f;
            m.health = m.maxHealth = def.health;
            m.active = true;
            m.fuse = -1;
            if ((int)mobs.size() < MAX_MOBS) mobs.push_back(m);
            break;
        }
    }
}

void GameState::updateMobSpawning(float dt) {
    spawnT += dt;
    passiveSpawnT += dt;

    int hostile = 0, passive = 0;
    for (const auto& m : mobs) {
        if (!m.active) continue;
        if (g_mobs[m.type].hostile) hostile++;
        else passive++;
    }

    if (spawnT >= 1.6f) {
        spawnT = 0;
        int cap = (dimension == 1) ? 10 : MAX_HOSTILE;   // 下界刷怪上限低一些
        if (hostile < cap && (int)mobs.size() < MAX_MOBS && chance(0.65f)) {
            // 只在夜晚或玩家地下时刷敌对怪物？MC 任何黑暗处都刷。保持黑暗即可。
            Mob m;
            if (spawnHostileAt(*this, m)) mobs.push_back(m);
        }
    }
    if (passiveSpawnT >= 3.0f) {
        passiveSpawnT = 0;
        if (dimension == 0 && passive < MAX_PASSIVE && daylight() > 0.5f && chance(0.5f))
            trySpawnPassive(*this);
    }
}

void GameState::respawn() {
    player.health = player.maxHealth;
    player.hunger = player.maxHunger;
    player.breath = player.maxBreath;
    player.vx = player.vy = 0;
    dimension = 0;          // 重生回主世界
    fireballs.clear();
    player.x = (float)world.spawnX + 0.5f;
    player.y = (float)world.spawnY;
    player.hurtFlash = 0;
    player.flying = false;
    screen = Screen::PLAY;
    panel = Panel::NONE;
    // 清理附近怪物，防止重生即死
    for (auto& m : mobs) {
        if (m.active && g_mobs[m.type].hostile && distf(m.x, m.y, player.x, player.y) < 24.0f)
            m.active = false;
    }
    showMessage("重生了");
}

// ================= 传送门 =================
// 点燃：以点击的黑曜石为框的一部分，找完整门框并点燃
bool GameState::ignitePortalAt(int x, int y) {
    World& w = curW();
    if (w.get(x, y) != B_OBSIDIAN) return false;
    for (int iw = 2; iw <= 4; iw++)
        for (int ih = 3; ih <= 5; ih++)
            for (int cx = x - iw; cx <= x + 1; cx++)
                for (int cy = y - ih; cy <= y + 1; cy++) {
                    // 内部区域 [cx, cx+iw) x [cy, cy+ih)，外框 [cx-1, cx+iw] x [cy-1, cy+ih]
                    int x0 = cx - 1, y0 = cy - 1, x1 = cx + iw, y1 = cy + ih;
                    if (x < x0 || x > x1 || y < y0 || y > y1) continue;
                    if (x != x0 && x != x1 && y != y0 && y != y1) continue; // 点击的必须在框上
                    bool ok = true;
                    for (int xx = x0; xx <= x1 && ok; xx++)
                        for (int yy = y0; yy <= y1 && ok; yy++) {
                            bool border = (xx == x0 || xx == x1 || yy == y0 || yy == y1);
                            if (border) { if (w.get(xx, yy) != B_OBSIDIAN) ok = false; }
                            else if (w.get(xx, yy) != B_AIR) ok = false;
                        }
                    if (!ok) continue;
                    // 点燃！内部填传送门；两侧门柱在门高内打开成门洞——
                    // 2D 侧视下封闭的黑曜石柱会像树一样挡住玩家走入，必须开口
                    for (int yy = cy; yy < cy + ih; yy++)
                        for (int xx = cx; xx < cx + iw; xx++)
                            w.setBlock(xx, yy, B_NETHER_PORTAL, 0);
                    for (int yy = cy; yy < cy + ih; yy++) {
                        w.setBlock(cx - 1, yy, B_NETHER_PORTAL, 0);
                        w.setBlock(cx + iw, yy, B_NETHER_PORTAL, 0);
                    }
                    int midX = cx + iw / 2, botY = cy + ih - 1;
                    if (dimension == 0) { owPortalX = midX; owPortalY = botY; }
                    else { nePortalX = midX; nePortalY = botY; }
                    sfx("fuse");
                    spawnParticles(midX + 0.5f, (float)(cy + ih / 2) + 0.5f, 30, rgb(160, 70, 220), 4.0f);
                    addShake(0.15f);
                    showMessage(dimension == 0 ? "下界传送门已激活！走进去穿越" : "主世界传送门已激活！");
                    return true;
                }
    return false;
}

// 在下界 nearX 附近找安全地面建回程传送门
void GameState::buildNetherPortal(int nearX) {
    World& nw = nether;
    for (int t = 0; t < 600; t++) {
        int x = nearX + (t % 2 ? 1 : -1) * (t / 2);
        if (x < 6 || x >= WORLD_W - 10) continue;
        int sy = -1;
        for (int y = 60; y < WORLD_H - 6; y++) {
            if (g_blocks[nw.get(x, y)].solid) { sy = y; break; }
        }
        if (sy < 60) continue;
        int b = nw.get(x, sy);
        if (b != B_NETHERRACK && b != B_SOUL_SAND && b != B_NETHER_BRICKS) continue;
        // 地面上方要空 6 行（门框 5 高 + 余量），附近不能是岩浆
        bool ok = true;
        for (int dx = 0; dx < 4 && ok; dx++) {
            if (!g_blocks[nw.get(x + dx, sy)].solid) ok = false;
            for (int dy = 1; dy <= 6 && ok; dy++)
                if (nw.get(x + dx, sy - dy) != B_AIR) ok = false;
        }
        for (int dy = -1; dy <= 2 && ok; dy++)
            for (int dx = -2; dx <= 5 && ok; dx++)
                if (nw.get(x + dx, sy + dy) == B_LAVA) ok = false;
        if (!ok) continue;
        // 建框：外 4x5，内 2x3
        for (int y = sy - 4; y <= sy; y++)
            for (int xx = x; xx <= x + 3; xx++) {
                bool border = (xx == x || xx == x + 3 || y == sy - 4 || y == sy);
                nw.setBlock(xx, y, border ? B_OBSIDIAN : B_AIR, 0);
            }
        for (int y = sy - 3; y <= sy - 1; y++)
            for (int xx = x + 1; xx <= x + 2; xx++)
                nw.setBlock(xx, y, B_NETHER_PORTAL, 0);
        // 两侧门柱同样开门洞，玩家可直接走入回程门
        for (int y = sy - 3; y <= sy - 1; y++) {
            nw.setBlock(x, y, B_NETHER_PORTAL, 0);
            nw.setBlock(x + 3, y, B_NETHER_PORTAL, 0);
        }
        nePortalX = x + 1;
        nePortalY = sy - 1;
        return;
    }
    nePortalX = -1;
    nePortalY = -1;
}

// 把玩家放到传送门旁边（避免站在门里被反复传送）
void GameState::placePlayerNearPortal(int px, int py) {
    World& w = curW();
    const int offs[6] = {2, -2, 3, -3, 4, -4};
    for (int i = 0; i < 6; i++) {
        int cx = px + offs[i];
        if (cx < 2 || cx >= WORLD_W - 2) continue;
        for (int y = py - 2; y <= py + 8; y++) {
            int b = w.get(cx, y);
            if (!g_blocks[b].solid || g_blocks[b].fluid) continue;
            if (w.get(cx, y - 1) != B_AIR || w.get(cx, y - 2) != B_AIR) continue;
            if (w.get(cx, y - 1) == B_LAVA || w.get(cx, y - 2) == B_LAVA) continue;
            player.x = (float)cx + 0.5f;
            player.y = (float)y;
            player.vx = player.vy = 0;
            player.onGround = true;
            player.wasFalling = false;
            return;
        }
    }
    // 兜底：回到本维度出生点
    if (dimension == 1) { player.x = (float)nether.spawnX + 0.5f; player.y = (float)nether.spawnY; }
    else { player.x = (float)world.spawnX + 0.5f; player.y = (float)world.spawnY; }
    player.vx = player.vy = 0;
}

void GameState::travelPortal() {
    if (portalCd > 0 || screen != Screen::PLAY) return;
    int target = 1 - dimension;

    int destX = -1, destY = -1;
    if (target == 1) {
        // 去下界：确认下界有门，没有就现建一个
        if (nePortalX >= 0 && nether.get(nePortalX, nePortalY) == B_NETHER_PORTAL) {
            destX = nePortalX; destY = nePortalY;
        } else {
            buildNetherPortal(nether.spawnX);
            destX = nePortalX; destY = nePortalY;
        }
        if (destX < 0) {
            // 建不出门：直接送到下界出生点
            dimension = 1;
            drops.clear(); mobs.clear(); tnts.clear(); fallings.clear(); fireballs.clear(); particles.clear();
            player.x = (float)nether.spawnX + 0.5f;
            player.y = (float)nether.spawnY;
            player.vx = player.vy = 0;
            panel = Panel::NONE;
            portalCd = 2.0f;
            sfx("fuse");
            spawnParticles(player.x, player.y - 0.9f, 24, rgb(160, 70, 220), 4);
            showMessage("进入了下界！小心烈焰人和恶魂");
            return;
        }
    } else {
        // 回主世界：门没了就送回出生点
        if (owPortalX >= 0 && world.get(owPortalX, owPortalY) == B_NETHER_PORTAL) {
            destX = owPortalX; destY = owPortalY;
        } else {
            dimension = 0;
            drops.clear(); mobs.clear(); tnts.clear(); fallings.clear(); fireballs.clear(); particles.clear();
            player.x = (float)world.spawnX + 0.5f;
            player.y = (float)world.spawnY;
            player.vx = player.vy = 0;
            panel = Panel::NONE;
            portalCd = 2.0f;
            sfx("fuse");
            showMessage("传送门不见了，把你送回了主世界出生点");
            return;
        }
    }

    // 穿越！
    dimension = target;
    drops.clear(); mobs.clear(); tnts.clear(); fallings.clear(); fireballs.clear(); particles.clear();
    panel = Panel::NONE;
    openFurnace = -1;
    chestKey = -1;
    p_mineX = -1; p_mineY = -1; p_mineProgress = 0;
    placePlayerNearPortal(destX, destY);
    portalCd = 1.6f;
    sfx("fuse");
    spawnParticles(player.x, player.y - 0.9f, 26, rgb(160, 70, 220), 4.5f);
    addShake(0.2f);
    showMessage(target == 1 ? "进入了下界！小心烈焰人和恶魂" : "回到了主世界");
}

// ================= 火焰弹 =================
void GameState::spawnFireballFrom(Mob& m) {
    if ((int)fireballs.size() >= 60) return;
    const MobDef& def = g_mobs[m.type];
    float sx = m.x, sy = m.y - def.height * 0.5f;
    float tx = player.x - sx, ty = (player.y - 0.9f) - sy;
    float len = std::sqrt(tx * tx + ty * ty);
    if (len < 0.2f) return;
    bool ghast = (m.type == MT_GHAST);
    float sp = ghast ? 5.0f : 9.5f;
    fireballs.push_back({sx, sy, tx / len * sp, ty / len * sp, ghast ? 6 : 5, ghast ? 1 : 0, 0, true});
    sfx(ghast ? "hiss" : "fuse");
}

void GameState::updateFireballs(float dt) {
    for (auto& fb : fireballs) {
        if (!fb.active) continue;
        fb.age += dt;
        if (fb.age > 8.0f) { fb.active = false; continue; }
        fb.x += fb.vx * dt;
        fb.y += fb.vy * dt;
        if (fb.x < 0 || fb.x >= WORLD_W || fb.y < 0 || fb.y >= WORLD_H) { fb.active = false; continue; }
        // 撞实心方块
        if (g_blocks[curW().get((int)std::floorf(fb.x), (int)std::floorf(fb.y))].solid) {
            fb.active = false;
            spawnParticles(fb.x, fb.y, 10, rgb(255, 150, 40), 3.5f);
            continue;
        }
        // 撞玩家
        float r = 0.45f + fb.size * 0.15f;
        if (std::fabs(fb.x - player.x) < r + PLAYER_W / 2 &&
            fb.y > player.y - PLAYER_H - 0.2f && fb.y < player.y + 0.3f) {
            fb.active = false;
            damagePlayer(fb.damage, fb.size ? "被恶魂火球烧死了" : "被烈焰人火球烧死了");
            spawnParticles(fb.x, fb.y, 12, rgb(255, 150, 40), 4.0f);
            addShake(0.15f);
            continue;
        }
        // 拖尾
        if (chance(dt * 18.0f)) spawnParticles(fb.x, fb.y, 1, rgb(255, 170, 60), 0.6f);
    }
}
