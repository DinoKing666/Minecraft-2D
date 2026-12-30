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

raw = zlib.decompress(idat)

bits = []
for b in idat[2:]:
    for i in range(8):
        bits.append((b >> i) & 1)
p = [0]

def take(n, lsb=True):
    v = 0
    for k in range(n):
        bit = bits[p[0] + k] if p[0] + k < len(bits) else 0
        v |= bit << (k if lsb else (n - 1 - k))
    p[0] += n
    return v

# ---- 规范 Huffman 树构建（与 C++ htBuild 同逻辑）----
def build_tree(lengths):
    counts = {}
    for l in lengths:
        if l:
            counts[l] = counts.get(l, 0) + 1
    code = {1: 0}
    for l in range(2, 16):
        code[l] = (code[l - 1] + counts.get(l - 1, 0)) << 1
    order = sorted([i for i, l in enumerate(lengths) if l], key=lambda i: (lengths[i], i))
    tree = {}  # (len, code) -> symbol
    for s in order:
        l = lengths[s]
        c = code[l]
        code[l] += 1
        tree[(l, c)] = s
    return tree

def decode_sym(tree, nextra):
    # 逐位走规范码
    c = 0
    for l in range(1, 16):
        c = (c << 1) | (bits[p[0]] if p[0] < len(bits) else 0)
        p[0] += 1
        if (l, c) in tree:
            ex = 0
            if nextra:
                for k in range(nextra):
                    ex |= (bits[p[0]] if p[0] < len(bits) else 0) << k
                p[0] += nextra
            return tree[(l, c)], ex
    raise RuntimeError('bad huffman')

# 头部
bfinal = bits[0]; p[0] = 1
btype = take(2)
HLIT = take(5) + 257
HDIST = take(5) + 1
HCLEN = take(4) + 4
order19 = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15]
cl = [0] * 19
for k in range(HCLEN):
    cl[order19[k]] = take(3)

cl_extra = {16: 2, 17: 3, 18: 7}
cl_tree = build_tree(cl)

# 附加位依赖解码出的符号
def decode_cl():
    c = 0
    for l in range(1, 16):
        c = (c << 1) | (bits[p[0]] if p[0] < len(bits) else 0)
        p[0] += 1
        if (l, c) in cl_tree:
            sym = cl_tree[(l, c)]
            exn = cl_extra.get(sym, 0)
            ex = 0
            for k in range(exn):
                ex |= (bits[p[0]] if p[0] < len(bits) else 0) << k
            p[0] += exn
            return sym, ex
    raise RuntimeError('bad cl huffman')

total = HLIT + HDIST
lengths = []
seq = []
while len(lengths) < total:
    sym, ex = decode_cl()
    seq.append((sym, ex, len(lengths)))
    if sym < 16:
        lengths.append(sym)
    elif sym == 16:
        rep = 3 + ex
        prev = lengths[-1]
        lengths.extend([prev] * rep)
    elif sym == 17:
        lengths.extend([0] * (3 + ex))
    elif sym == 18:
        lengths.extend([0] * (11 + ex))
    if len(lengths) > total:
        print('OVERFLOW at', len(lengths))
        break

print('first 60 (sym,ex,filled):', seq[:60])
print('total lengths:', len(lengths), '/', total)
litLens = lengths[:HLIT]
distLens = lengths[HLIT:]
print('litLen counts nonzero:', sum(1 for l in litLens if l))
print('distLens:', distLens)