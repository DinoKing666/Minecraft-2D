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
            s = tree[(l, c)]
            ex = extra(s) if callable(extra) else 0
            v = 0
            for k in range(ex):
                v |= bit() << k
                p[0] += 1
            return s, v
    raise RuntimeError('decode fail at bitpos %d' % p[0])

LEN_BASE = [3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,75,83,91,99,107,115,123,258]
LEN_EXTRA = [0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,3,3,3,3,3,3,3,3,0]
DIST_BASE = [1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577]
DIST_EXTRA = [0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13]

def litlen_extra(s):
    if s < 256: return 0
    if 257 <= s <= 285: return LEN_EXTRA[s - 257]
    return -1

def dist_extra(s):
    if 0 <= s <= 29: return DIST_EXTRA[s]
    return -1

bfinal = bit(); p[0] += 1
btype = take(2)
print('bfinal=%d btype=%d' % (bfinal, btype))

out = bytearray()
HLIT = take(5) + 257
HDIST = take(5) + 1
HCLEN = take(4) + 4
order19 = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15]
cl = {s: 0 for s in range(19)}
for k in range(HCLEN):
    cl[order19[k]] = take(3)

def cl_extra(s):
    return {16: 2, 17: 3, 18: 7}.get(s, -1)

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

litLen = (lengths[:HLIT] + [0] * (288 - HLIT))[:288]
dist = (lengths[HLIT:] + [0] * (32 - HDIST))[:32]
lt = build(litLen, 288)
dt = build(dist, 32)

step = 0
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
        step += 1
        if step <= 30 or (step % 200 == 0):
            ok = 'OK' if d <= len(out) else 'BAD-DIST'
            print('match#%d len=%d dist=%d outlen=%d %s bitpos=%d' % (step, ln, d, len(out), ok, p[0]))
        if d > len(out):
            # 找到分歧点：对比已解码输出与参考
            for i in range(len(out)):
                if out[i] != ref[i]:
                    print('FIRST DIVERGENCE at byte %d: mine=%02X ref=%02X' % (i, out[i], ref[i]))
                    break
            print('context mine:', bytes(out[max(0,len(out)-8):len(out)]).hex(' '))
            print('context ref :', bytes(ref[max(0,len(out)-8):len(out)]).hex(' '))
            sys.exit(1)
        for i in range(ln):
            out.append(out[-d])
    # 每步校验与参考一致
    if bytes(out) != ref[:len(out)]:
        for i in range(len(out)):
            if out[i] != ref[i]:
                print('DIVERGED at byte %d after sym=%d: mine=%02X ref=%02X (bitpos=%d)' % (i, sym, out[i], ref[i], p[0]))
                sys.exit(1)

print('DONE match=%d outlen=%d reflen=%d equal=%s' % (step, len(out), len(ref), bytes(out) == ref))