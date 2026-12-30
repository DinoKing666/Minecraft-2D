import zlib, struct

# 用 zlib 生成一个已知的 deflate 流，然后用我的解析逻辑去读它
payload = bytes([0, 1, 2, 3, 4, 5, 6, 7, 8, 9] * 50)  # 500 字节，有重复模式
co = zlib.compressobj(6, zlib.DEFLATED, 15)
stream = co.compress(payload) + co.flush()
print('my stream:', stream.hex(' '))
print('zlib roundtrip ok:', zlib.decompress(stream) == payload)

# 现在用"规范"逻辑解析这个流
bits = []
for b in stream[2:]:
    for i in range(8):
        bits.append((b >> i) & 1)

pos = [0]
def take(n, lsb=True):
    v = 0
    for k in range(n):
        bit = bits[pos[0] + k]
        v |= bit << (k if lsb else (n - 1 - k))
    pos[0] += n
    return v

bfinal = bits[0]; pos[0] = 1
btype = take(2)
print(f'bfinal={bfinal} btype={btype}')
if btype == 2:
    HLIT = take(5) + 257
    HDIST = take(5) + 1
    HCLEN = take(5) + 4
    print(f'HLIT={HLIT} HDIST={HDIST} HCLEN={HCLEN}')
    order = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15]
    cl = {}
    for k in range(HCLEN):
        cl[order[k]] = take(3)
    print('cl:', sorted(cl.items()))
    counts = {}
    for v in cl.values():
        if v: counts[v] = counts.get(v, 0) + 1
    kraft = sum(c * (2.0 ** (15 - l)) for l, c in counts.items())
    print('kraft:', kraft, 'valid:', kraft <= 32768)
elif btype == 1:
    print('fixed huffman block')
elif btype == 0:
    print('stored block')