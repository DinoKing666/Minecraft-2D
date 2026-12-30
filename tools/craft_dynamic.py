"""craft_dynamic.py - 手工构造动态 Huffman 块流（完整树），验证 RLE/树/解码管线
payload = b'0123456789' + match(len=12, dist=10) = b'0123456789012345678901' (22 字节)

litLen (286): sym 48-51 -> 3位(码0-3); sym 52-57,256,265 -> 4位(码8-15)  [Kraft=1]
dist (30):    sym 6 -> 1位(码0); sym 7 -> 1位(码1)  [Kraft=1]
cl:  0:2, 1:2, 2:3, 3:3, 4:3, 17:4, 18:4  [Kraft=1]
     码: 0->00, 1->01, 2->100, 3->101, 4->110, 17->10010, 18->10011
HLIT=286(存29), HDIST=30(存29), HCLEN=18(存14)
"""
import zlib, sys
sys.path.insert(0, 'tools')
from myinflate import inflate

def lsb(v, n):
    return [(v >> i) & 1 for i in range(n)]

def msb(v, n):
    return [(v >> (n - 1 - i)) & 1 for i in range(n)]

bits = []
# --- 块头 ---
bits += [1]            # bfinal
bits += lsb(2, 2)      # btype = 2 (动态)
bits += lsb(29, 5)     # HLIT = 286
bits += lsb(29, 5)     # HDIST = 30
bits += lsb(14, 4)     # HCLEN = 18
# --- cl 码长（order19 顺序，共 18 个）---
order19 = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15]
cl_len = {16:0, 17:4, 18:4, 0:2, 8:0, 7:0, 9:0, 6:0, 10:0, 5:0, 11:0, 4:3, 12:0, 3:3, 13:0, 2:3, 14:0, 1:2}
for k in range(18):
    bits += lsb(cl_len[order19[k]], 3)
# --- RLE 符号（cl 码 MSB 先行 + extra LSB 先行）---
CL_CODE = {0: (0, 2), 1: (1, 2), 2: (4, 3), 3: (5, 3), 4: (6, 3), 17: (14, 4), 18: (15, 4)}

def emit_rle(sym, ex=0, exbits=0):
    code = CL_CODE[sym]
    bits.extend(msb(code[0], code[1]))
    if exbits:
        bits.extend(lsb(ex, exbits))

emit_rle(18, 37, 7)          # 48 个 0   (litLen 0-47)
for _ in range(4): emit_rle(3)   # 4 个 3 (litLen 48-51)
for _ in range(6): emit_rle(4)   # 6 个 4 (litLen 52-57)
emit_rle(18, 127, 7)         # 138 个 0  (litLen 58-199)
emit_rle(18, 49, 7)          # 60 个 0   (litLen 196-255)
emit_rle(4)                  # sym 256 = 4
emit_rle(17, 5, 3)           # 8 个 0    (litLen 257-264)
emit_rle(4)                  # sym 265 = 4
emit_rle(18, 9, 7)           # 20 个 0   (litLen 266-285) -> 共 286
emit_rle(17, 3, 3)           # 6 个 0    (dist 0-5)
for _ in range(2): emit_rle(1)   # 两个 1 (dist 6,7)
emit_rle(18, 11, 7)          # 22 个 0   (dist 8-29) -> 共 30
# --- 数据 ---
# '0'-'3' -> 3位码 0-3; '4'-'9' -> 4位码 8-13
for ch in b'0123':
    bits += msb(ch - 48, 3)
for ch in b'456789':
    bits += msb(ch - 48 + 4, 4)   # 52->8, 53->9, ..., 57->13
bits += msb(15, 4)            # sym 265 -> 码 15 (1111)
bits += [1]                   # len extra = 1 (len = 11+1 = 12)
bits += msb(0, 1)             # dist sym 6 -> 码 0 (1位)
bits += lsb(1, 2)             # dist extra = 1 (2位 LSB先行: 1,0) -> dist = 9+1 = 10
bits += msb(14, 4)            # EOB 256 -> 码 14 (1110)
while len(bits) % 8:
    bits.append(0)
data = bytearray()
for i in range(0, len(bits), 8):
    v = 0
    for k in range(8):
        v |= bits[i + k] << k
    data.append(v)

payload = b'0123456789' + b'012345678901'
stream = bytes([0x78, 0x9C]) + bytes(data) + zlib.adler32(payload).to_bytes(4, 'big')
print('crafted dynamic stream:', stream.hex(' '))

# 1. zlib 验证
d = zlib.decompressobj()
try:
    out = d.decompress(stream) + d.flush()
    print('zlib:', 'MATCH' if out == payload else 'MISMATCH %r' % out)
except Exception as e:
    print('zlib REJECTED:', e)
    sys.exit(1)

# 2. 我的 inflate 验证
try:
    got = inflate(stream)
    print('myinflate:', 'MATCH' if got == payload else 'MISMATCH %r' % got)
except Exception as e:
    print('myinflate FAIL:', e)
