import struct, zlib, sys

path = sys.argv[1] if len(sys.argv) > 1 else r'D:\Code\AnnoyingVillagers\原版贴图-2151张\dirt.png'
data = open(path, 'rb').read()
pos = 8
idat = b''
while pos + 8 <= len(data):
    ln = struct.unpack('>I', data[pos:pos+4])[0]
    typ = data[pos+4:pos+8]
    if typ == b'IDAT':
        idat += data[pos+8:pos+8+ln]
    elif typ == b'IEND':
        break
    pos += 12 + ln

ref = zlib.decompress(idat)

bits = []
for b in idat[2:]:
    for i in range(8):
        bits.append((b >> i) & 1)
N = len(bits)
p = [0]

def bit():
    return bits[p[0]] if p[0] < N else 0

def take(n, lsb=True):
    v = 0
    for k in range(n):
        v |= bit() << (k if lsb else (n - 1 - k))
        p[0] += 1
    return v

def build(lengths, nsym):
    counts = {}
    for i in range(nsym):
        l = lengths[i]
        if l:
            counts[l] = counts.get(l, 0) + 1
    code = [0] * 16
    for l in range(2, 16):
        code[l] = (code[l - 1] + counts.get(l - 1, 0)) << 1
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
            ex = extra(tree[(l, c)]) if callable(extra) else 0
            v = 0
            for k in range(ex):
                v |= bit() << k
                p[0] += 1
            return tree[(l, c)], v
    raise RuntimeError('bad code')

LEN_BASE = [3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,75,83,91,99,107,115,123,258]
LEN_EXTRA = [0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,3,3,3,3,3,3,3,3,0]
DIST_BASE = [1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577]
DIST_EXTRA = [0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13]

def litlen_extra(sym):
    if sym < 256: return 0
    if 257 <= sym <= 285: return LEN_EXTRA[sym - 257]
    return 0

def dist_extra(sym):
    if 0 <= sym <= 29: return DIST_EXTRA[sym]
    return 0

out = bytearray()
final = False
while not final:
    bfinal = bit(); p[0] += 1
    btype = take(2)
    final = bfinal
    if btype == 0:
        p[0] = (p[0] + 7) & ~7
        ln = take(16, lsb=False)  # stored LEN/NLEN 是原始字节（小端），用字节方式读
        # 重新用字节读
        p[0] -= 16
        bytepos = p[0] >> 3
        ln = idat[2 + bytepos] | (idat[2 + bytepos + 1] << 8)
        nlen = idat[2 + bytepos + 2] | (idat[2 + bytepos + 3] << 8)
        assert ln == (~nlen) & 0xFFFF, 'stored nlen mismatch'
        p[0] = (bytepos + 4) * 8
        for i in range(ln):
            out.append(idat[2 + bytepos + 4 + i])
        p[0] += ln * 8
    else:
        if btype == 1:
            litLen = [0] * 288
            for i in range(0, 144): litLen[i] = 8
            for i in range(144, 256): litLen[i] = 9
            for i in range(256, 280): litLen[i] = 7
            for i in range(280, 288): litLen[i] = 8
            dist = [5] * 32
        else:
            HLIT = take(5) + 257
            HDIST = take(5) + 1
            HCLEN = take(4) + 4
            order19 = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15]
            cl = [0] * 19
            for k in range(HCLEN):
                cl[order19[k]] = take(3)
            cltree = build(cl, 19)
            cl_extra_map = {16: 2, 17: 3, 18: 7}
            def clx(sym):
                return cl_extra_map.get(sym, 0)
            total = HLIT + HDIST
            lengths = []
            while len(lengths) < total:
                sym, ex = decode(cltree, clx)
                if sym < 16:
                    lengths.append(sym)
                elif sym == 16:
                    lengths.extend([lengths[-1]] * (3 + ex))
                elif sym == 17:
                    lengths.extend([0] * (3 + ex))
                else:
                    lengths.extend([0] * (11 + ex))
                if len(lengths) > total:
                    raise RuntimeError(f'RLE overflow: {len(lengths)} > {total}')
            litLen = lengths[:HLIT] + [0] * (288 - HLIT)
            dist = lengths[HLIT:] + [0] * (32 - HDIST)
        lt = build(litLen, 288)
        dt = build(dist, 32)
        print('litLen nonzero:', [(i, l) for i, l in enumerate(litLen) if l])
        print('dist nonzero:', [(i, l) for i, l in enumerate(dist) if l])
        dbg = 0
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
                if dbg < 20:
                    print(f'match: len={ln} (sym={sym} ex={ex}) dist={d} (dsym={dsym} dex={dex}) outlen={len(out)}')
                    dbg += 1
                assert d <= len(out), 'bad distance'
                for i in range(ln):
                    out.append(out[-d])
    print('block done, out =', len(out))

print('match zlib:', bytes(out) == ref, len(out), len(ref))
if bytes(out) != ref:
    for i in range(min(len(out), len(ref))):
        if out[i] != ref[i]:
            print('first diff at', i, hex(out[i]), hex(ref[i]))
            break
