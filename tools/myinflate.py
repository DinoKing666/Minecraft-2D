"""myinflate.py - 自实现 inflate（与 C++ png.cpp 同逻辑），用于对照验证。
用法: python myinflate.py <streamfile>  或作为模块: from myinflate import inflate
"""

def inflate(stream):
    """输入完整 zlib 流（含 2 字节头），返回解压字节。"""
    assert stream[0] & 0x0F == 8, 'not deflate'
    bits = []
    for b in stream[2:]:
        for i in range(8):
            bits.append((b >> i) & 1)
    N = len(bits)
    p = [0]

    def bit():
        if p[0] >= N:
            raise RuntimeError('bit stream exhausted at %d' % p[0])
        return bits[p[0]]

    def take(n):
        v = 0
        for k in range(n):
            v |= bit() << k
            p[0] += 1
        return v

    def build(lengths, nsym):
        counts = {}
        for i in range(nsym):
            l = lengths[i]
            if l:
                counts[l] = counts.get(l, 0) + 1
        code = [0] * 17
        for l in range(1, 16):
            code[l + 1] = (code[l] + counts.get(l, 0)) << 1
        order = sorted([i for i in range(nsym) if lengths[i]], key=lambda i: (lengths[i], i))
        tree = {}
        for s in order:
            l = lengths[s]
            tree[(l, code[l])] = s
            code[l] += 1
        return tree

    def decode(tree, extra):
        c = 0
        for l in range(1, 16):
            c = (c << 1) | bit()
            p[0] += 1
            if (l, c) in tree:
                s = tree[(l, c)]
                ex = extra(s) if callable(extra) else 0
                v = 0
                for k in range(ex):
                    v |= bit() << k
                    p[0] += 1
                return s, v
        raise RuntimeError('huffman decode fail at bitpos %d' % p[0])

    # RFC 1951 3.2.5 官方表（273-276:3extra, 277-280:4extra, 281-284:5extra）
    LEN_BASE = [3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258]
    LEN_EXTRA = [0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0]
    DIST_BASE = [1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577]
    DIST_EXTRA = [0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13]

    def litlen_extra(s):
        if s <= 256: return 0
        if 257 <= s <= 285: return LEN_EXTRA[s - 257]
        raise RuntimeError('bad litlen sym %d' % s)

    def dist_extra(s):
        if 0 <= s <= 29: return DIST_EXTRA[s]
        raise RuntimeError('bad dist sym %d' % s)

    def cl_extra(s):
        return {16: 2, 17: 3, 18: 7}.get(s, -1)

    out = bytearray()
    while True:
        bfinal = bit(); p[0] += 1
        btype = take(2)
        if btype == 0:
            # stored：对齐到字节边界
            while p[0] % 8 != 0:
                p[0] += 1
            bytepos = p[0] // 8
            ln = stream[2 + bytepos] | (stream[2 + bytepos + 1] << 8)
            nln = stream[2 + bytepos + 2] | (stream[2 + bytepos + 3] << 8)
            assert ln == (~nln) & 0xFFFF
            for i in range(ln):
                out.append(stream[2 + bytepos + 4 + i])
            p[0] = (bytepos + 4 + ln) * 8
        elif btype == 1:
            # 固定树
            litLen = [8]*144 + [9]*112 + [7]*24 + [8]*8
            litLen = litLen + [0]*(288-280)
            dist = [5]*30 + [0]*2
            lt = build(litLen, 288)
            dt = build(dist, 32)
            while True:
                sym, ex = decode(lt, litlen_extra)
                if sym < 256:
                    out.append(sym)
                elif sym == 256:
                    break
                else:
                    ln = LEN_BASE[sym - 257] + ex
                    dsym, dex = decode(dt, dist_extra)
                    d = DIST_BASE[dsym] + dex
                    assert d <= len(out)
                    for i in range(ln):
                        out.append(out[-d])
        elif btype == 2:
            HLIT = take(5) + 257
            HDIST = take(5) + 1
            HCLEN = take(4) + 4
            order19 = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15]
            cl = {s: 0 for s in range(19)}
            for k in range(HCLEN):
                cl[order19[k]] = take(3)
            cldt = build(cl, 19)
            total = HLIT + HDIST
            lengths = []
            while len(lengths) < total:
                sym, ex = decode(cldt, cl_extra)
                if sym < 16:
                    lengths.append(sym)
                elif sym == 16:
                    lengths.extend([lengths[-1]] * (3 + ex))
                elif sym == 17:
                    lengths.extend([0] * (3 + ex))
                elif sym == 18:
                    lengths.extend([0] * (11 + ex))
                assert len(lengths) <= total, 'RLE overflow'
            litLen = (lengths[:HLIT] + [0] * 288)[:288]
            dist = (lengths[HLIT:] + [0] * 32)[:32]
            lt = build(litLen, 288)
            dt = build(dist, 32)
            while True:
                sym, ex = decode(lt, litlen_extra)
                if sym < 256:
                    out.append(sym)
                elif sym == 256:
                    break
                else:
                    ln = LEN_BASE[sym - 257] + ex
                    dsym, dex = decode(dt, dist_extra)
                    d = DIST_BASE[dsym] + dex
                    assert d <= len(out), 'bad distance %d at outlen %d (sym=%d dex=%d)' % (d, len(out), dsym, dex)
                    for i in range(ln):
                        out.append(out[-d])
        else:
            raise RuntimeError('bad btype')
        if bfinal:
            break
    return bytes(out)


if __name__ == '__main__':
    import sys
    data = open(sys.argv[1], 'rb').read()
    print(len(inflate(data)))
