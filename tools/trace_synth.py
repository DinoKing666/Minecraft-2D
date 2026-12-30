"""trace_synth.py - 逐符号追踪合成流，找出与 payload 的第一个分歧"""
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

bits = []
for b in stream[2:]:
    for i in range(8):
        bits.append((b >> i) & 1)
N = len(bits)
p = [0]
log = []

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
    order = sorted([i for i in range(nsym) if lengths[i]], key=lambda i: (lengths[i], i))
    tree = {}
    codes = {}
    for s in order:
        l = lengths[s]
        tree[(l, code[l])] = s
        codes[s] = (l, code[l])
        code[l] += 1
    return tree, codes

def decode(tree, extra, name):
    c = 0
    start = p[0]
    for l in range(1, 16):
        c = (c << 1) | bit()
        p[0] += 1
        if (l, c) in tree:
            s = tree[(l, c)]
            ex = extra(s)
            v = 0
            for k in range(ex):
                v |= bit() << k
                p[0] += 1
            log.append('%s sym=%d ex=%d code=%d bits[%d:%d] -> bitpos %d' % (name, s, v, c, start, p[0], p[0]))
            return s, v
    raise RuntimeError('decode fail at %d' % p[0])

LEN_BASE = [3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,75,83,91,99,107,115,123,258]
LEN_EXTRA = [0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,3,3,3,3,3,3,3,3,0]
DIST_BASE = [1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577]
DIST_EXTRA = [0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13]

def litlen_extra(s):
    if s < 256: return 0
    if 257 <= s <= 285: return LEN_EXTRA[s - 257]
    raise RuntimeError('bad sym %d' % s)

def dist_extra(s):
    if 0 <= s <= 29: return DIST_EXTRA[s]
    raise RuntimeError('bad dsym %d' % s)

def cl_extra(s):
    return {16: 2, 17: 3, 18: 7}.get(s, -1)

bfinal = bit(); p[0] += 1
btype = take(2)
print('bfinal=%d btype=%d' % (bfinal, btype))
HLIT = take(5) + 257
HDIST = take(5) + 1
HCLEN = take(4) + 4
print('HLIT=%d HDIST=%d HCLEN=%d bitpos=%d' % (HLIT, HDIST, HCLEN, p[0]))
order19 = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15]
cl = {s: 0 for s in range(19)}
for k in range(HCLEN):
    cl[order19[k]] = take(3)
print('cl:', sorted(cl.items()))
cldt, _ = build(cl, 19)
total = HLIT + HDIST
lengths = []
while len(lengths) < total:
    sym, ex = decode(cldt, cl_extra, 'RLE')
    if sym < 16:
        lengths.append(sym)
    elif sym == 16:
        lengths.extend([lengths[-1]] * (3 + ex))
    elif sym == 17:
        lengths.extend([0] * (3 + ex))
    elif sym == 18:
        lengths.extend([0] * (11 + ex))
    if len(lengths) > total:
        print('RLE OVERFLOW at', len(lengths))
        break
print('RLE done, lengths:', len(lengths))
litLen = (lengths[:HLIT] + [0] * 288)[:288]
dist = (lengths[HLIT:] + [0] * 32)[:32]
print('litLen nonzero:', [(i, l) for i, l in enumerate(litLen) if l])
print('dist nonzero:', [(i, l) for i, l in enumerate(dist) if l])
lt, ltcodes = build(litLen, 288)
dt, dtcodes = build(dist, 32)

out = bytearray()
diverged = False
while True:
    sym, ex = decode(lt, litlen_extra, 'L/L')
    if sym < 256:
        out.append(sym)
        if bytes(out) != payload[:len(out)]:
            print('DIVERGED after literal %d at outlen %d' % (sym, len(out)))
            diverged = True
            break
    elif sym == 256:
        print('end of block, outlen=%d' % len(out))
        break
    else:
        ln = LEN_BASE[sym - 257] + ex
        dsym, dex = decode(dt, dist_extra, 'DIST')
        d = DIST_BASE[dsym] + dex
        print('match len=%d dist=%d outlen=%d' % (ln, d, len(out)))
        if d > len(out):
            print('*** BAD DISTANCE ***')
            diverged = True
            break
        for i in range(ln):
            out.append(out[-d])
        if bytes(out) != payload[:len(out)]:
            print('DIVERGED after match at outlen %d' % len(out))
            diverged = True
            break
    if len(out) > 200:
        break

if diverged:
    print('--- last 20 log entries ---')
    for line in log[-20:]:
        print(line)
    print('out tail:', list(out[-16:]))
    print('ref tail:', list(payload[max(0, len(out) - 16):len(out)]))