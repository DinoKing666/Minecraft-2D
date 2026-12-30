// png.cpp - 纯 C++ PNG 解码实现
#include "png.h"
#include <cstdio>
#include <cstring>
#include <algorithm>

// ================= CRC32 =================
static uint32_t g_crcTable[256];
static void crcInit() {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        g_crcTable[i] = c;
    }
}
static uint32_t crc32Buf(const uint8_t* p, size_t n) {
    static bool init = false;
    if (!init) { crcInit(); init = true; }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) c = g_crcTable[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

// ================= 位读取器 =================
// deflate 位序：字节内 LSB 优先；Huffman 码在位流中 MSB 先行。
// peek(k) 返回接下来 k 位，先读到的位作为结果的最高位；越界部分以 0 填充。
struct BitRd {
    const uint8_t* p = nullptr;
    size_t n = 0;         // 字节数
    size_t bitpos = 0;    // 位位置（字节内 LSB 优先）
    BitRd(const uint8_t* d, size_t len) : p(d), n(len) {}
    int peek(int k) { // k <= 31
        uint32_t v = 0;
        for (int i = 0; i < k; i++) {
            size_t bp = bitpos + (size_t)i;
            size_t byteIdx = bp >> 3;
            int b = (byteIdx < n) ? ((p[byteIdx] >> (bp & 7)) & 1) : 0;
            v |= (uint32_t)b << (k - 1 - i);
        }
        return (int)v;
    }
    void consume(int k) { bitpos += (size_t)k; }
    void alignByte() { size_t r = bitpos & 7; if (r) bitpos += 8 - r; }
};

// ================= Huffman（15 位全查找表） =================
static const int MAXBITS = 15;
static const int TSIZE = 1 << MAXBITS;
struct HT {
    uint16_t sym[TSIZE];
    uint8_t nextra[TSIZE];
    uint8_t clen[TSIZE]; // 码长（解码时按实际码长消费位数）
};
static HT g_htLit, g_htDist, g_htCL; // 单线程使用

static void htClear(HT& t) {
    memset(t.sym, 0xFF, sizeof(t.sym)); // 0xFFFF = 无效
    memset(t.nextra, 0, sizeof(t.nextra));
    memset(t.clen, 0, sizeof(t.clen));
}

// lengths: 每个符号的码长（0=未使用）；extraOf: 符号 -> 附加位数
typedef int (*ExtraFn)(int sym, void* ctx);
static bool htBuild(const int* lengths, int nsym, ExtraFn extraOf, void* ctx, HT& t) {
    htClear(t);
    int counts[16] = {0};
    for (int i = 0; i < nsym; i++)
        if (lengths[i] > 0) counts[lengths[i]]++;
    // 过订阅检查：sum(counts[l] * 2^(15-l)) 不得超过表容量
    long used = 0;
    for (int l = 1; l <= MAXBITS; l++) used += (long)counts[l] << (MAXBITS - l);
    if (used > TSIZE) return false;
    // 规范码分配
    int code[16];
    code[1] = 0;
    for (int l = 2; l <= MAXBITS; l++) code[l] = (code[l - 1] + counts[l - 1]) << 1;
    // 按 (码长, 符号) 排序
    std::vector<int> order;
    for (int i = 0; i < nsym; i++) if (lengths[i] > 0) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        return lengths[a] != lengths[b] ? lengths[a] < lengths[b] : a < b;
    });
    for (int s : order) {
        int l = lengths[s];
        int C = code[l]++;
        int lo = C << (MAXBITS - l), hi = (C + 1) << (MAXBITS - l);
        int ex = extraOf(s, ctx);
        for (int i = lo; i < hi; i++) { t.sym[i] = (uint16_t)s; t.nextra[i] = (uint8_t)ex; t.clen[i] = (uint8_t)l; }
    }
    return true;
}

// 反转低 n 位（deflate 的非 Huffman 多比特字段为 LSB 先行）
static inline int revbits(int v, int n) {
    int r = 0;
    for (int i = 0; i < n; i++) { r = (r << 1) | (v & 1); v >>= 1; }
    return r;
}

static int htDecode(BitRd& rd, const HT& t) {
    int v = rd.peek(MAXBITS);
    if (v < 0) return -1;
    uint16_t s = t.sym[v];
    if (s == 0xFFFF) return -1;
    rd.consume(t.clen[v]); // 只消费实际码长
    int ex = t.nextra[v];
    if (ex > 0) {
        int e = rd.peek(ex);
        if (e < 0) return -1;
        rd.consume(ex);
        // 编码 sym*16384+extra：extra 最多 13 位（值<8192），1000 会溢出串符号
        return (int)s * 16384 + revbits(e, ex); // 附加位 LSB 先行，需反转
    }
    return (int)s * 16384;
}

// 长度/距离表
// RFC 1951 3.2.5 官方表：265-268:1extra 269-272:2 273-276:3 277-280:4 281-284:5 285:0
static const int g_lenBase[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
static const int g_lenExtra[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const int g_distBase[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
static const int g_distExtra[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};

static int extraLitLen(int sym, void*) {
    if (sym <= 256) return 0; // 256 = EOB，附加位必须为 0
    if (sym >= 257 && sym <= 285) return g_lenExtra[sym - 257];
    return -1;
}
static int extraDist(int sym, void*) {
    if (sym >= 0 && sym <= 29) return g_distExtra[sym];
    return -1;
}

// ================= inflate =================
static bool inflateStream(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& out, size_t expect) {
    // 跳过 2 字节 zlib 头（CMF/FLG）
    if (srcLen < 3) return false;
    uint32_t cmf = src[0], flg = src[1];
    if (((cmf << 8) | flg) % 31 != 0) return false;
    if ((cmf & 0x0F) != 8) return false; // 仅 deflate
    BitRd rd(src + 2, srcLen - 2);
    out.clear();
    if (expect) out.reserve(expect + 64);
    bool final = false;
    while (!final) {
        int hdr = rd.peek(3);
        rd.consume(3);
        int bfinal = (hdr >> 2) & 1;
        // BTYPE 两位：先读到的位是 LSB
        int btype = ((hdr >> 1) & 1) | ((hdr & 1) << 1);
#ifdef PNG_DEBUG
        printf("  dbg: block bfinal=%d btype=%d out=%zu\n", bfinal, btype, out.size());
#endif
        final = bfinal;
        if (btype == 0) {
            // stored：原始小端字节，直接访问
            rd.alignByte();
            size_t off = rd.bitpos >> 3;
            if (rd.n - off < 4) return false;
            int len = rd.p[off] | (rd.p[off + 1] << 8);
            int nlen = rd.p[off + 2] | (rd.p[off + 3] << 8);
            rd.consume(32);
            if ((uint16_t)len != (uint16_t)(~nlen)) return false;
            if (rd.n - off - 4 < (size_t)len) return false;
            for (int i = 0; i < len; i++) out.push_back(rd.p[off + 4 + (size_t)i]);
            rd.consume((size_t)len * 8);
        } else if (btype == 1 || btype == 2) {
            int litLen[288] = {0}, dist[30 + 2] = {0};
            int dbgHLIT = 0, dbgHDIST = 0;
            if (btype == 1) {
                for (int i = 0; i <= 143; i++) litLen[i] = 8;
                for (int i = 144; i <= 255; i++) litLen[i] = 9;
                for (int i = 256; i <= 279; i++) litLen[i] = 7;
                for (int i = 280; i <= 287; i++) litLen[i] = 8;
                for (int i = 0; i <= 31; i++) dist[i] = 5;
            } else {
                // 动态树头：HLIT(5位) HDIST(5位) HCLEN(4位)，共 14 位，各字段 LSB 先行
                int hdr14 = rd.peek(14);
                if (hdr14 < 0) return false;
                rd.consume(14);
                int HLIT = revbits((hdr14 >> 9) & 31, 5);
                int HDIST = revbits((hdr14 >> 4) & 31, 5);
                int HCLEN = revbits(hdr14 & 15, 4);
                HLIT += 257; HDIST += 1; HCLEN += 4;
                if (HLIT > 288 || HDIST > 30) return false;
                dbgHLIT = HLIT; dbgHDIST = HDIST;
#ifdef PNG_DEBUG
                printf("  dbg: dyn HLIT=%d HDIST=%d HCLEN=%d\n", HLIT, HDIST, HCLEN);
#endif
                static const int order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
                int cl[19] = {0};
                for (int i = 0; i < HCLEN; i++) {
                    int v = rd.peek(3);
                    rd.consume(3);
                    cl[order[i]] = revbits(v, 3);
                }
#ifdef PNG_DEBUG
                printf("  dbg: cl=[");
                for (int i = 0; i < 19; i++) printf("%d,", cl[i]);
                printf("]\n");
#endif
                // 码长字母表的附加位：16->2 位、17->3 位、18->7 位
                auto extraCL = [](int sym, void*) -> int {
                    if (sym == 16) return 2;
                    if (sym == 17) return 3;
                    if (sym == 18) return 7;
                    return 0;
                };
                if (!htBuild(cl, 19, extraCL, nullptr, g_htCL)) {
#ifdef PNG_DEBUG
                    printf("  dbg: htBuild(cl) FAIL\n");
#endif
                    return false;
                }
                int lengths[288 + 30] = {0};
                int total = HLIT + HDIST;
                int filled = 0;
                int dbgRle = 0;
                while (filled < total) {
                    int v = htDecode(rd, g_htCL);
                    if (v < 0) {
#ifdef PNG_DEBUG
                        printf("  dbg: rle decode fail at filled=%d\n", filled);
#endif
                        return false;
                    }
                    int sym = v / 16384, ex = v % 16384; // htDecode 已消费附加位
#ifdef PNG_DEBUG
                    if (dbgRle < 40) { printf("  dbg: rle sym=%d ex=%d filled=%d\n", sym, ex, filled); dbgRle++; }
#endif
                    if (sym < 16) {
                        if (filled >= total) return false;
                        lengths[filled++] = sym;
                    } else if (sym == 16) {
                        if (filled == 0) return false;
                        int rep = 3 + ex;
                        if (filled + rep > total) return false;
                        int prev = lengths[filled - 1];
                        while (rep--) lengths[filled++] = (uint8_t)prev;
                    } else if (sym == 17) {
                        int rep = 3 + ex;
                        if (filled + rep > total) return false;
                        while (rep--) lengths[filled++] = 0;
                    } else if (sym == 18) {
                        int rep = 11 + ex;
                        if (filled + rep > total) return false;
                        while (rep--) lengths[filled++] = 0;
                    } else return false;
                }
                for (int i = 0; i < HLIT; i++) litLen[i] = lengths[i];
                for (int i = 0; i < HDIST; i++) dist[i] = lengths[HLIT + i];
            }
            if (!htBuild(litLen, 288, extraLitLen, nullptr, g_htLit)) {
#ifdef PNG_DEBUG
                printf("  dbg: htBuild(litLen) FAIL\n");
#endif
                return false;
            }
            if (!htBuild(dist, 32, extraDist, nullptr, g_htDist)) {
#ifdef PNG_DEBUG
                printf("  dbg: htBuild(dist) FAIL\n");
#endif
                return false;
            }
#ifdef PNG_DEBUG
            if (btype == 2) printf("  dbg: dyn trees built ok\n");
#endif
            // 解码数据
            int dbgCount = 0;
            for (;;) {
                int v = htDecode(rd, g_htLit);
                if (v < 0) return false;
                int sym = v / 16384, ex = v % 16384;
#ifdef PNG_DEBUG
                if (dbgCount < 12) { printf("  dbg: sym=%d ex=%d\n", sym, ex); dbgCount++; }
#endif
                if (expect && out.size() > expect + 4096) return false; // 失控保护
                if (sym < 256) {
                    out.push_back((uint8_t)sym);
                } else if (sym == 256) {
                    break;
                } else {
                    if (sym > 285) return false;
                    int len = g_lenBase[sym - 257] + ex;
                    int dv = htDecode(rd, g_htDist);
                    if (dv < 0) return false;
                    int dsym = dv / 16384, dex = dv % 16384;
                    if (dsym > 29) return false;
                    int d = g_distBase[dsym] + dex;
                    if (d <= 0 || (size_t)d > out.size()) return false;
                    size_t from = out.size() - (size_t)d;
                    for (int i = 0; i < len; i++) {
                        uint8_t v = out[from + (size_t)i]; // 先取值再 push，避免引用失效
                        out.push_back(v);
                    }
                }
            }
        } else return false;
    }
    return true;
}

// ================= Paeth =================
static int paeth(int a, int b, int c) {
    int p = a + b - c;
    int pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    return pb <= pc ? b : c;
}

// ================= 文件解析 =================
static uint32_t be32(const uint8_t* p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }

bool png_load_file(const std::wstring& path, std::vector<uint32_t>& outRGBA, int& outW, int& outH) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) {
#ifdef PNG_DEBUG
        printf("  dbg: fopen fail\n");
#endif
        return false;
    }
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsz <= 0 || fsz > 64 * 1024 * 1024) { fclose(f);
#ifdef PNG_DEBUG
        printf("  dbg: bad size %ld\n", fsz);
#endif
        return false; }
    std::vector<uint8_t> file((size_t)fsz);
    if (fread(file.data(), 1, (size_t)fsz, f) != (size_t)fsz) { fclose(f);
#ifdef PNG_DEBUG
        printf("  dbg: fread fail\n");
#endif
        return false; }
    fclose(f);

    const uint8_t* p = file.data();
    size_t n = file.size();
    // 签名
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (n < 8 || memcmp(p, sig, 8) != 0) {
#ifdef PNG_DEBUG
        printf("  dbg: bad sig %02X %02X %02X %02X\n", p[0], p[1], p[2], p[3]);
#endif
        return false;
    }
    size_t pos = 8;

    int W = 0, H = 0, depth = 0, ctype = 0, interlace = 0;
    std::vector<uint8_t> plte, trns, idat;
    bool haveIHDR = false;

    while (pos + 8 <= n) {
        uint32_t len = be32(p + pos);
        uint32_t type = be32(p + pos + 4);
        if (pos + 12 + (size_t)len > n) {
#ifdef PNG_DEBUG
            printf("  dbg: chunk overrun type=%08X len=%u pos=%zu\n", type, len, pos);
#endif
            return false;
        }
        const uint8_t* data = p + pos + 8;
        // CRC 校验（类型 + 数据）
        uint32_t crcStored = be32(p + pos + 8 + len);
        uint32_t calc = crc32Buf(data - 4, (size_t)len + 4);
        if (crcStored != calc) {
#ifdef PNG_DEBUG
            printf("  dbg: CRC fail type=%08X\n", type);
#endif
            return false;
        }
        if (type == 0x49484452 /*IHDR*/) {
            if (len != 13) return false;
            W = (int)be32(data); H = (int)be32(data + 4);
            depth = data[8]; ctype = data[9];
            if (data[10] != 0 || data[11] != 0) return false;
            interlace = data[12];
            haveIHDR = true;
        } else if (type == 0x504C5445 /*PLTE*/) {
            plte.assign(data, data + len);
        } else if (type == 0x74524E53 /*tRNS*/) {
            trns.assign(data, data + len);
        } else if (type == 0x49444154 /*IDAT*/) {
            idat.insert(idat.end(), data, data + len);
        } else if (type == 0x49454E44 /*IEND*/) {
            break;
        }
        pos += 12 + (size_t)len;
    }
    if (!haveIHDR || W <= 0 || H <= 0 || W > 8192 || H > 8192) {
#ifdef PNG_DEBUG
        printf("  dbg: bad IHDR (have=%d %dx%d)\n", (int)haveIHDR, W, H);
#endif
        return false;
    }
    if (interlace != 0) {
#ifdef PNG_DEBUG
        printf("  dbg: interlaced\n");
#endif
        return false;
    } // 不支持 Adam7
    int channels = (ctype == 0 || ctype == 3) ? 1 : (ctype == 2) ? 3 : (ctype == 4) ? 2 : (ctype == 6) ? 4 : 0;
    if (channels == 0) {
#ifdef PNG_DEBUG
        printf("  dbg: bad ctype %d\n", ctype);
#endif
        return false;
    }
    if (ctype == 3 && (plte.empty() || plte.size() % 3)) {
#ifdef PNG_DEBUG
        printf("  dbg: bad PLTE\n");
#endif
        return false;
    }
    if (depth != 1 && depth != 2 && depth != 4 && depth != 8 && depth != 16) {
#ifdef PNG_DEBUG
        printf("  dbg: bad depth %d\n", depth);
#endif
        return false;
    }
    // 位深限制：16 位仅支持 6/0/4/2/...（常见）；调色板支持 1/2/4/8
    if (depth == 16 && ctype != 6 && ctype != 0 && ctype != 4 && ctype != 2) return false;

    size_t rowBytes = (size_t)W * depth * channels / 8 + ((size_t)W * depth * channels % 8 ? 1 : 0);
    size_t expect = H * (rowBytes + 1);
    std::vector<uint8_t> raw;
    if (!inflateStream(idat.data(), idat.size(), raw, expect)) {
#ifdef PNG_DEBUG
        printf("  dbg: inflate fail (idat=%zu expect=%zu)\n", idat.size(), expect);
#endif
        return false;
    }
    if (raw.size() < expect) {
#ifdef PNG_DEBUG
        printf("  dbg: raw short %zu < %zu\n", raw.size(), expect);
#endif
        return false;
    }

    // 解过滤 + 展开为 RGBA
    int bpp = (int)((depth * channels + 7) / 8);
    if (bpp < 1) bpp = 1;
    outRGBA.assign((size_t)W * H, 0);
    std::vector<uint8_t> prev(rowBytes, 0), cur(rowBytes, 0);

    // tRNS 解析
    uint32_t trnsGray = 0xFFFFFFFFu; // 无效值
    int trnsR = -1, trnsG = -1, trnsB = -1;
    std::vector<uint8_t> trnsPal; // 每调色板项 alpha
    if (!trns.empty()) {
        if (ctype == 0 && trns.size() >= 2) trnsGray = ((uint32_t)trns[0] << 8) | trns[1];
        else if (ctype == 2 && trns.size() >= 6) {
            trnsR = trns[0]; trnsG = trns[2]; trnsB = trns[4];
        } else if (ctype == 3) {
            // 调色板 tRNS：每个调色板项 1 个 alpha 字节；超出 tRNS 长度的项不透明
            trnsPal.assign(trns.size(), 255);
            for (size_t i = 0; i < trns.size(); i++) trnsPal[i] = trns[i];
        }
    }

    for (int y = 0; y < H; y++) {
        const uint8_t* rowData = raw.data() + (size_t)y * (rowBytes + 1);
        int filter = rowData[0];
        const uint8_t* filt = rowData + 1;
        if (filter < 0 || filter > 4) return false;
        for (size_t x = 0; x < rowBytes; x++) {
            int a = (x >= (size_t)bpp) ? cur[x - bpp] : 0;
            int b = prev[x];
            int c = (x >= (size_t)bpp) ? prev[x - bpp] : 0;
            int v = filt[x];
            switch (filter) {
                case 0: cur[x] = (uint8_t)v; break;
                case 1: cur[x] = (uint8_t)(v + a); break;
                case 2: cur[x] = (uint8_t)(v + b); break;
                case 3: cur[x] = (uint8_t)(v + ((a + b) >> 1)); break;
                default: cur[x] = (uint8_t)(v + paeth(a, b, c)); break;
            }
        }
        // 展开本行到 RGBA
        for (int x = 0; x < W; x++) {
            int r = 0, g = 0, b = 0, a = 255;
            if (depth == 16) {
                const uint8_t* sb = cur.data() + (size_t)x * channels * 2;
                if (ctype == 6) { r = sb[0]; g = sb[2]; b = sb[4]; a = sb[6]; }
                else if (ctype == 0) { r = g = b = sb[0]; a = 255; }
                else if (ctype == 4) { r = g = b = sb[0]; a = sb[2]; }
                else if (ctype == 2) { r = sb[0]; g = sb[2]; b = sb[4]; }
            } else {
                // 位展开（MSB 优先）；像素步长 = depth * channels 位
                int bitBase = x * depth * channels;
                auto getBits = [&](int ch) -> int {
                    int v = 0;
                    for (int i = 0; i < depth; i++) {
                        int bitPos = bitBase + ch * depth + i;
                        int byteIdx = bitPos / 8;
                        int bitIdx = 7 - (bitPos % 8);
                        v = (v << 1) | ((cur[byteIdx] >> bitIdx) & 1);
                    }
                    return v;
                };
                int maxV = (1 << depth) - 1;
                if (ctype == 3) {
                    int idx = getBits(0);
                    if (idx * 3 + 2 < (int)plte.size()) { r = plte[idx * 3]; g = plte[idx * 3 + 1]; b = plte[idx * 3 + 2]; }
                    a = (idx < (int)trnsPal.size()) ? trnsPal[idx] : 255;
                } else if (ctype == 0) {
                    int v = getBits(0);
                    r = g = b = (int)(v * 255.0 / maxV + 0.5);
                    if (trnsGray != 0xFFFFFFFFu && v == (int)(trnsGray >> 8)) a = 0;
                } else if (ctype == 4) {
                    int v = getBits(0);
                    r = g = b = (int)(v * 255.0 / maxV + 0.5);
                    a = getBits(1) * 255 / maxV;
                } else if (ctype == 2) {
                    r = getBits(0) * 255 / maxV; g = getBits(1) * 255 / maxV; b = getBits(2) * 255 / maxV;
                    if (trnsR >= 0 && r == trnsR && g == trnsG && b == trnsB) a = 0;
                } else { // ctype 6
                    r = getBits(0) * 255 / maxV; g = getBits(1) * 255 / maxV;
                    b = getBits(2) * 255 / maxV; a = getBits(3) * 255 / maxV;
                }
            }
            outRGBA[(size_t)y * W + x] = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
        std::swap(prev, cur);
    }
    outW = W; outH = H;
    return true;
}

// ================= 盒式降采样（alpha 加权平均） =================
// 输入/输出均为 0xAARRGGBB 直乘 alpha；输出 RGB 为 alpha 加权平均色。
void png_downsample_box(const std::vector<uint32_t>& src, int sw, int sh, int dw, int dh, std::vector<uint32_t>& out) {
    out.assign((size_t)dw * dh, 0);
    for (int oy = 0; oy < dh; oy++) {
        int y0 = (int)((long)oy * sh / dh), y1 = (int)((long)(oy + 1) * sh / dh);
        if (y1 <= y0) y1 = y0 + 1;
        for (int ox = 0; ox < dw; ox++) {
            int x0 = (int)((long)ox * sw / dw), x1 = (int)((long)(ox + 1) * sw / dw);
            if (x1 <= x0) x1 = x0 + 1;
            long long sr = 0, sg = 0, sb = 0, sa = 0;
            for (int y = y0; y < y1 && y < sh; y++)
                for (int x = x0; x < x1 && x < sw; x++) {
                    uint32_t v = src[(size_t)y * sw + x];
                    int a = (v >> 24) & 255;
                    sa += a;
                    sr += ((v >> 16) & 255) * a;
                    sg += ((v >> 8) & 255) * a;
                    sb += (v & 255) * a;
                }
            uint32_t oa = (uint32_t)(sa ? sa / ((x1 - x0) * (long)(y1 - y0)) : 0);
            uint32_t orr = sa ? (uint32_t)(sr / sa) : 0, og = sa ? (uint32_t)(sg / sa) : 0, ob = sa ? (uint32_t)(sb / sa) : 0;
            out[(size_t)oy * dw + ox] = (oa << 24) | (orr << 16) | (og << 8) | ob;
        }
    }
}
