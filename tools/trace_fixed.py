"""trace_fixed.py - 追踪 level 1 固定树流的第一个匹配失败点"""
import zlib, random, sys

random.seed(42)
payload = bytearray()
texts = [b'Hello world, this is a test. ', b'ABC123 xyz 999! ', b'0123456789' * 20]
for i in range(300):
    payload += texts[i % 3]
    payload += bytes([random.randint(0, 255)])
payload += b'abcdefghij' * 100
payload += bytes(random.randint(0, 255) for _ in range(500))
payload = bytes(payload)

co = zlib.compressobj(1, zlib.DEFLATED, 15)
stream = co.compress(payload) + co.flush()

bits = []
for b in stream[2:]:
    for i in range(8):
        bits.append((b >> i) & 1)
N = len(bits)
p = [0]

def bit():
    return bits[p[0]] if p[0] < N else 0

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
    tree = {}
    for s in sorted([i for i in range(nsym) if lengths[i]], key=lambda i: (lengths[i], i)):
        l = lengths[s]
        tree[(l, code[l])] = s
        code[l] += 1
    return tree

LEN_BASE = [3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,75,83,91,99,107,115,123,258]
LEN_EXTRA = [0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,3,3,3,3,3,3,3,3,0]
DIST_BASE = [1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577]
DIST_EXTRA = [0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13]

litLen = [8]*144 + [9]*112 + [7]*24 + [8]*8 + [0]*8
dist = [5]*30 + [0]*2
lt = build(litLen, 288)
dt = build(dist, 32)

out = bytearray()
match_count = 0
# --- 读块头 ---
bfinal = bits[0]; p[0] = 1
btype = bits[1] | (bits[2] << 1); p[0] = 3
print('bfinal=%d btype=%d' % (bfinal, btype))
assert btype == 1
while True:
    # decode litlen symbol at current position
    start = p[0]
    c = 0
    sym = None
    for l in range(1, 16):
        c = (c << 1) | bit()
        p[0] += 1
        if (l, c) in lt:
            sym = lt[(l, c)]
            break
    assert sym is not None, 'decode fail'
    ex = 0
    if sym > 256:
        ex = LEN_EXTRA[sym - 257]
    v = 0
    for k in range(ex):
        v |= bit() << k
        p[0] += 1
    if sym < 256:
        out.append(sym)
        if len(out) >= 60:
            print('literal %d sym=%d bitpos %d->%d out=%d' % (len(out)-1, sym, start, p[0], len(out)))
            break
    elif sym == 256:
        print('EOB at bitpos %d outlen %d' % (p[0], len(out)))
        break
    else:
        ln = LEN_BASE[sym - 257] + v
        print('MATCH at outlen %d: len_sym=%d ex=%d ln=%d (litlen bits %d->%d)' % (len(out), sym, v, ln, start, p[0]))
        print('  literals check: out[:%d] == payload[:%d]? %s' % (len(out), len(out), bytes(out) == payload[:len(out)]))
        if bytes(out) != payload[:len(out)]:
            for i in range(len(out)):
                if out[i] != payload[i]:
                    print('  DIVERGED literal at %d: mine=%d ref=%d' % (i, out[i], payload[i]))
                    break
        # distance decode
        dstart = p[0]
        c = 0
        dsym = None
        for l in range(1, 16):
            c = (c << 1) | bit()
            p[0] += 1
            if (l, c) in dt:
                dsym = dt[(l, c)]
                break
        dex = DIST_EXTRA[dsym]
        dv = 0
        for k in range(dex):
            dv |= bit() << k
            p[0] += 1
        d = DIST_BASE[dsym] + dv
        print('  dist_sym=%d dex=%d d=%d (dist bits %d->%d) outlen=%d %s' % (dsym, dv, d, dstart, p[0], len(out), 'OK' if d <= len(out) else 'BAD'))
        # 暴力搜索：在 dstart 附近所有偏移找一致的 (len_sym, dist_sym)
        print('  --- brute force consistent interpretations ---')
        print('  raw bits[%d:%d]:' % (start, start + 60))
        for i in range(start, start + 60, 10):
            print('   %4d: %s' % (i, ''.join(str(b) for b in bits[i:i + 10])))
        print('  dist tree: ', {s: (l, c) for (l, c), s in sorted(dt.items(), key=lambda kv: (kv[0][0], kv[0][1]))})
        for q in range(max(0, start - 6), start + 10):
            # 从 q 开始解码一个 litlen 符号（用 lt），再解码 dist
            for ls in range(min(len(lt), 288)):
                pass
            # 简化：尝试所有 (len_sym, dist_sym) 组合太慢；改为：从 q 解码 litlen
            pp = q
            c2 = 0
            ls2 = None
            for l in range(1, 16):
                c2 = (c2 << 1) | (bits[pp] if pp < N else 0)
                pp += 1
                if (l, c2) in lt:
                    ls2 = lt[(l, c2)]
                    break
            if ls2 is None or ls2 < 257 or ls2 > 285:
                continue
            ex2 = LEN_EXTRA[ls2 - 257]
            for k in range(ex2):
                pp += 1
            ln2 = LEN_BASE[ls2 - 257] + int(''.join(str(bits[pp - ex2 + k]) for k in range(ex2)) if False else 0)
            # 正确读 extra
            pp2 = pp - ex2
            ev = 0
            for k in range(ex2):
                ev |= (bits[pp2 + k] if pp2 + k < N else 0) << k
            ln2 = LEN_BASE[ls2 - 257] + ev
            # 解码 dist
            c3 = 0
            ds2 = None
            for l in range(1, 16):
                c3 = (c3 << 1) | (bits[pp] if pp < N else 0)
                pp += 1
                if (l, c3) in dt:
                    ds2 = dt[(l, c3)]
                    break
            if ds2 is None:
                continue
            ev2 = 0
            for k in range(DIST_EXTRA[ds2]):
                ev2 |= (bits[pp + k] if pp + k < N else 0) << k
            pp += DIST_EXTRA[ds2]
            d2 = DIST_BASE[ds2] + ev2
            if d2 < 1 or d2 > len(out):
                continue
            # 校验复制结果
            trial = bytearray(out)
            ok = True
            for i in range(ln2):
                trial.append(trial[-d2])
            if bytes(trial) == payload[:len(trial)]:
                print('  q=%d: len_sym=%d ln=%d dist_sym=%d d=%d -> CONSISTENT' % (q, ls2, ln2, ds2, d2))
        sys.exit(0)
