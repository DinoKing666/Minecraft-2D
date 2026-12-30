// sound.cpp - 程序合成音效（WAV），完全离线、零素材
#include "sound.h"
#include <windows.h>
#include <cstdint>
#include <vector>
#include <string>
#include <cmath>
#include <cstdio>
#include <cstring>

static const int SR = 22050;
static float g_volume = 0.8f;
static std::string g_dir;

static void ensureDir() {
    if (!g_dir.empty()) return;
    char buf[MAX_PATH];
    GetTempPathA(MAX_PATH, buf);
    g_dir = std::string(buf) + "miniworld_sfx\\";
    CreateDirectoryA(g_dir.c_str(), NULL);
}

static std::string filePath(const char* name) {
    ensureDir();
    return g_dir + name + ".wav";
}

// ---------- 合成基元 ----------
struct Gen {
    std::vector<float> s;
    void add(float v) { s.push_back(v); }
    size_t size() const { return s.size(); }
};

static uint32_t seedState = 8864231;
static float frand() {
    seedState ^= seedState << 13; seedState ^= seedState >> 17; seedState ^= seedState << 5;
    return (float)(seedState & 0xffff) / 65535.0f * 2.0f - 1.0f;
}

// 噪声爆发（带指数衰减与简易低通）
static void noiseBurst(Gen& g, float dur, float decay, float amp, float lowpass = 1.0f) {
    int n = (int)(SR * dur);
    float last = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / n;
        float env = std::exp(-t * decay * 6.0f);
        float v = frand() * amp * env;
        last = last + (v - last) * lowpass; // 简易低通
        g.add(last);
    }
}

// 正弦音（带包络）
static void tone(Gen& g, float freq, float dur, float amp, float attack = 0.01f,
                 float freqEnd = 0, float vibrato = 0) {
    int n = (int)(SR * dur);
    float phase = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / n;
        float f = freq;
        if (freqEnd > 0) f = freq + (freqEnd - freq) * t;
        if (vibrato > 0) f += std::sin(t * 40) * vibrato;
        phase += 2 * 3.14159265f * f / SR;
        float env = 1;
        float at = attack / dur;
        if (t < at) env = t / at;
        env *= std::exp(-t * 2.2);
        g.add(std::sin(phase) * amp * env);
    }
}

// 方波（更"芯片"的声音）
static void square(Gen& g, float freq, float dur, float amp) {
    int n = (int)(SR * dur);
    float phase = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / n;
        phase += 2 * 3.14159265f * freq / SR;
        float v = (std::sin(phase) > 0) ? 1 : -1;
        float env = std::exp(-t * 3.0);
        g.add(v * amp * env * 0.6f);
    }
}

// ---------- WAV 写出 ----------
static bool writeWav(const std::string& path, const Gen& g) {
    int n = (int)g.size();
    std::vector<int16_t> pcm(n);
    for (int i = 0; i < n; i++) {
        float v = g.s[i] * g_volume;
        if (v > 1) v = 1;
        if (v < -1) v = -1;
        pcm[i] = (int16_t)(v * 32767);
    }
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    int dataSize = n * 2;
    char hdr[44];
    memcpy(hdr, "RIFF", 4);
    int riffSize = 36 + dataSize;
    memcpy(hdr + 4, &riffSize, 4);
    memcpy(hdr + 8, "WAVE", 4);
    memcpy(hdr + 12, "fmt ", 4);
    int fmtSize = 16;
    memcpy(hdr + 16, &fmtSize, 4);
    int16_t audioFormat = 1, channels = 1, bitsPerSample = 16;
    int sampleRate = SR;
    memcpy(hdr + 20, &audioFormat, 2);
    memcpy(hdr + 22, &channels, 2);
    memcpy(hdr + 24, &sampleRate, 4);
    int byteRate = SR * 2;
    memcpy(hdr + 28, &byteRate, 4);
    int16_t blockAlign = 2;
    memcpy(hdr + 32, &blockAlign, 2);
    memcpy(hdr + 34, &bitsPerSample, 2);
    memcpy(hdr + 36, "data", 4);
    memcpy(hdr + 40, &dataSize, 4);
    fwrite(hdr, 1, 44, f);
    fwrite(pcm.data(), 2, n, f);
    fclose(f);
    return true;
}

// ---------- 各音效定义 ----------
static void genAll() {
    Gen g;
    // 挖石头：噪声 + 低频闷响
    g.s.clear();
    noiseBurst(g, 0.09f, 3.0f, 0.5f, 0.5f);
    tone(g, 95, 0.07f, 0.35f, 0.005f);
    writeWav(filePath("dig_stone"), g);

    // 挖土：更低更闷
    g.s.clear();
    noiseBurst(g, 0.08f, 3.5f, 0.4f, 0.3f);
    tone(g, 65, 0.06f, 0.3f, 0.005f);
    writeWav(filePath("dig_dirt"), g);

    // 挖木头：中频 + 咔哒
    g.s.clear();
    noiseBurst(g, 0.06f, 4.0f, 0.35f, 0.7f);
    tone(g, 240, 0.05f, 0.25f, 0.003f, 180);
    writeWav(filePath("dig_wood"), g);

    // 放置：踏实声
    g.s.clear();
    tone(g, 150, 0.08f, 0.4f, 0.004f, 110);
    noiseBurst(g, 0.05f, 5.0f, 0.15f, 0.4f);
    writeWav(filePath("place"), g);

    // 跳跃：轻快上滑音
    g.s.clear();
    tone(g, 320, 0.09f, 0.2f, 0.01f, 520);
    writeWav(filePath("jump"), g);

    // 受伤：下坠嘶哑
    g.s.clear();
    tone(g, 220, 0.16f, 0.4f, 0.005f, 110, 12);
    noiseBurst(g, 0.1f, 4.0f, 0.2f, 0.6f);
    writeWav(filePath("hurt"), g);

    // 吃东西：咀嚼声（调幅噪声）
    g.s.clear();
    for (int k = 0; k < 3; k++) {
        int n = (int)(SR * 0.05f);
        for (int i = 0; i < n; i++) {
            float t = (float)i / n;
            float env = std::sin(t * 3.14159f);
            g.add(frand() * env * 0.35f * (0.6f + 0.4f * std::sin(t * 60)));
        }
        // 间隔
        for (int i = 0; i < (int)(SR * 0.03f); i++) g.add(0);
    }
    writeWav(filePath("eat"), g);

    // 拾取：上行叮咚
    g.s.clear();
    tone(g, 620, 0.06f, 0.3f, 0.005f, 900);
    writeWav(filePath("pickup"), g);

    // 合成：双音
    g.s.clear();
    tone(g, 520, 0.09f, 0.3f, 0.005f);
    for (int i = 0; i < (int)(SR * 0.03f); i++) g.add(0);
    tone(g, 780, 0.12f, 0.3f, 0.005f);
    writeWav(filePath("craft"), g);

    // 点击：短促
    g.s.clear();
    square(g, 900, 0.03f, 0.25f);
    writeWav(filePath("click"), g);

    // 爆炸：大噪声 + 低频轰鸣
    g.s.clear();
    noiseBurst(g, 0.12f, 2.0f, 0.9f, 0.8f);   // 初始冲击
    noiseBurst(g, 0.75f, 1.6f, 0.7f, 0.25f);  // 延续轰鸣
    tone(g, 48, 0.6f, 0.5f, 0.01f, 30);
    writeWav(filePath("explode"), g);

    // 引信：嘶嘶声
    g.s.clear();
    noiseBurst(g, 0.55f, 0.8f, 0.22f, 0.9f);
    writeWav(filePath("fuse"), g);

    // 苦力怕嘶嘶
    g.s.clear();
    {
        int n = (int)(SR * 0.8f);
        for (int i = 0; i < n; i++) {
            float t = (float)i / n;
            float env = std::sin(t * 3.14159f);
            g.add(frand() * env * 0.4f);
        }
    }
    writeWav(filePath("hiss"), g);

    // 僵尸受伤：低吼
    g.s.clear();
    tone(g, 130, 0.2f, 0.45f, 0.02f, 85, 8);
    writeWav(filePath("zombie_hurt"), g);

    // 击中
    g.s.clear();
    tone(g, 260, 0.05f, 0.35f, 0.003f, 180);
    noiseBurst(g, 0.04f, 6.0f, 0.2f, 0.5f);
    writeWav(filePath("hit"), g);

    // 生物死亡：下行
    g.s.clear();
    tone(g, 300, 0.22f, 0.35f, 0.01f, 90);
    noiseBurst(g, 0.12f, 3.0f, 0.2f, 0.4f);
    writeWav(filePath("mob_die"), g);

    // 玩家死亡：长下行
    g.s.clear();
    tone(g, 400, 0.55f, 0.4f, 0.01f, 70);
    writeWav(filePath("death"), g);

    // 村民：嗯嗯
    g.s.clear();
    tone(g, 175, 0.11f, 0.3f, 0.02f, 195, 4);
    for (int i = 0; i < (int)(SR * 0.04f); i++) g.add(0);
    tone(g, 195, 0.13f, 0.3f, 0.02f, 160, 5);
    writeWav(filePath("villager_hmm"), g);

    // 工具损坏：碎裂
    g.s.clear();
    noiseBurst(g, 0.06f, 3.0f, 0.5f, 0.8f);
    tone(g, 700, 0.12f, 0.3f, 0.004f, 250);
    writeWav(filePath("tool_break"), g);
}

// ---------- 对外接口 ----------
void sfxInit() {
    seedState = 8864231;
    genAll();
}

void sfxSetVolume(float v) {
    g_volume = v < 0 ? 0 : (v > 1 ? 1 : v);
    genAll();
}

void sfx(const char* name) {
    std::string p = filePath(name);
    // 转宽字符
    wchar_t wbuf[MAX_PATH];
    int n = MultiByteToWideChar(CP_UTF8, 0, p.c_str(), -1, wbuf, MAX_PATH);
    if (n <= 0) return;
    PlaySoundW(wbuf, NULL, SND_ASYNC | SND_FILENAME);
}

void sfxShutdown() {
    PlaySoundW(NULL, NULL, 0);
}