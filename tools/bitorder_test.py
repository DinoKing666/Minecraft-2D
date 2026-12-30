"""bitorder_test.py - 在 zlib 生成的合成流上测试所有位序解释组合"""
import zlib, random, sys
sys.path.insert(0, 'tools')

random.seed(42)
payload = bytearray()
texts = [b'Hello world, this is a test. ', b'ABC123 xyz 999! ', b'0123456789' * 20]
for i in range(300):
    payload += texts[i % 3]
    payload += bytes([random.randint(0, 255)])
payload += b'abcdefghij' * 100
payload += bytes(random.randint(0, 255) for _ in range(500))
payload = bytes(payload)

co = zlib.compressobj(9, zlib.DEFLATED, 15)
stream = co.compress(payload) + co.flush()
print('stream len', len(stream), 'btype check...')

# 解析块头（LSB 字节序）
bits_lsb = []
for b in stream[2:]:
    for i in range(8):
        bits_lsb.append((b >> i) & 1)
bits_msb = []
for b in stream[2:]:
    for i in range(7, -1, -1):
        bits_msb.append((b >> i) & 1)

for name, bits in (('LSB-first', bits_lsb), ('MSB-first', bits_msb)):
    p = 0
    bfinal = bits[0]; p = 1
    # BTYPE LSB-first 字段
    btype = bits[p] | (bits[p+1] << 1); p += 2
    print('%s: bfinal=%d btype=%d' % (name, bfinal, btype))

def rev(v, n):
    r = 0
    for i in range(n):
        r = (r << 1) | (v & 1)
        v >>= 1
    return r

def try_decode(bits, code_rev, field_rev, label):
    N = len(bits)
    p = [0]
    def bit():
        return bits[p[0]] if p[0] < N else 0
    def take(n, rev_field=False):
        v = 0
        for k in range(n):
            b = bit()
            v |= b << (k if not rev_field else (n - 1 - k))
            p[0] += 1
        return v if not rev_field else rev(v, n)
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
            c = code[l]
            if code_rev:
                c = rev(c, l)
            tree[(l, c)] = s
            code[l] += 1
        return tree
    def decode(tree, extra):
        c = 0
        for l in range(1, 16):
            c = (c << 1) | bit()
            p[0] += 1
            if (l, c) in tree:
                s = tree[(l, c)]
                ex = extra(s)
                v = take(ex, field_rev)
                return s, v
        raise RuntimeError('decode fail at %d' % p[0])
    LEN_BASE = [3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,75,83,91,99,107,115,123,258]
    LEN_EXTRA = [0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,3,3,3,3,3,3,3,3,0]
    DIST_BASE = [1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577]
    DIST_EXTRA = [0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13]
    def litlen_extra(s):
        if s < 256: return 0
        if 257 <= s <= 285: return LEN_EXTRA[s - 257]
        raise RuntimeError('bad sym')
    def dist_extra(s):
        if 0 <= s <= 29: return DIST_EXTRA[s]
        raise RuntimeError('bad dsym')
    def cl_extra(s):
        return {16: 2, 17: 3, 18: 7}.get(s, -1)
    out = bytearray()
    try:
        while True:
            bfinal = bit(); p[0] += 1
            btype = take(2, field_rev)
            if btype != 2:
                return 'btype=%d unexpected' % btype
            HLIT = take(5, field_rev) + 257
            HDIST = take(5, field_rev) + 1
            HCLEN = take(4, field_rev) + 4
            order19 = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15]
            cl = {s: 0 for s in range(19)}
            for k in range(HCLEN):
                cl[order19[k]] = take(3, field_rev)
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
                if len(lengths) > total:
                    raise RuntimeError('RLE overflow')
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
                    if d > len(out):
                        raise RuntimeError('bad dist %d at %d' % (d, len(out)))
                    for i in range(ln):
                        out.append(out[-d])
            if bfinal:
                break
        return 'OK match=%s' % (bytes(out) == payload)
    except Exception as e:
        return 'FAIL: %s' % e

for byte_order, bits in (('LSB', bits_lsb), ('MSB', bits_msb)):
    for code_rev in (False, True):
        for field_rev in (False, True):
            r = try_decode(bits, code_rev, field_rev, '')
            print('bytes=%s code_rev=%d field_rev=%d -> %s' % (byte_order, code_rev, field_rev, r))