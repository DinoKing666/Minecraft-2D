"""rle_trace.py - 完整记录 RLE 阶段 + Kraft 校验"""
import zlib, random, sys
sys.path.insert(0, 'tools')

random.seed(42)
texts = [b'Hello world, this is a test. ', b'ABC123 xyz 999! ', b'0123456789' * 20]
payload = bytearray()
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
    for s in order:
        l = lengths[s]
        tree[(l, code[l])] = s
        code[l] += 1
    return tree

def kraft(lengths, nsym):
    counts = {}
    for i in range(nsym):
        l = lengths[i]
        if l:
            counts[l] = counts.get(l, 0) + 1
    s = sum(c * (1 << (15 - l)) for l, c in counts.items())
    return s

def decode(tree, extra, name, log):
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
            log.append('%s sym=%-3d ex=%-2d bits[%d:%d]' % (name, s, v, start, p[0]))
            return s, v
    raise RuntimeError('decode fail at %d' % p[0])

bfinal = bit(); p[0] += 1
btype = take(2)
HLIT = take(5) + 257
HDIST = take(5) + 1
HCLEN = take(4) + 4
print('HLIT=%d HDIST=%d HCLEN=%d' % (HLIT, HDIST, HCLEN))
order19 = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15]
cl = {s: 0 for s in range(19)}
for k in range(HCLEN):
    cl[order19[k]] = take(3)
print('cl kraft =', kraft(cl, 19), '(32768 = 完整树)')
cldt = build(cl, 19)

def cl_extra(s):
    return {16: 2, 17: 3, 18: 7}.get(s, -1) if s >= 16 else 0

log = []
total = HLIT + HDIST
lengths = []
while len(lengths) < total:
    sym, ex = decode(cldt, cl_extra, 'RLE', log)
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

print('RLE 符号序列 (%d 个):' % len(log))
for line in log:
    print(' ', line)
print()
print('最终 lengths 数:', len(lengths), '/', total)
litLen = (lengths[:HLIT] + [0] * 288)[:288]
dist = (lengths[HLIT:] + [0] * 32)[:32]
print('litLen kraft =', kraft(litLen, 288), ' nonzero =', sum(1 for l in litLen if l))
print('dist kraft =', kraft(dist, 32), ' nonzero =', sum(1 for l in dist if l))
print('dist lengths[0:29]:', lengths[HLIT:HLIT + HDIST])
print('litLen 边界附近 lengths[280:286]:', lengths[280:286])