import struct, sys, zlib

path = sys.argv[1] if len(sys.argv) > 1 else r'D:\Code\AnnoyingVillagers\原版贴图-2151张\dirt.png'
data = open(path, 'rb').read()
pos = 8
idat = b''
ihdr = None
while pos + 8 <= len(data):
    ln = struct.unpack('>I', data[pos:pos+4])[0]
    typ = data[pos+4:pos+8]
    chunk = data[pos+8:pos+8+ln]
    if typ == b'IHDR':
        ihdr = struct.unpack('>IIBBBBB', chunk)
    elif typ == b'IDAT':
        idat += chunk
    elif typ == b'IEND':
        break
    pos += 12 + ln

print('IHDR:', ihdr)
raw = zlib.decompress(idat)
print('decompressed size:', len(raw))
print('first 16 raw bytes:', raw[:16].hex(' '))

# 逐位解析（对照基准）：deflate 位序 = 字节内 LSB 先行
bits = []
for b in idat[2:]:
    for i in range(8):
        bits.append((b >> i) & 1)

i = 0
def take_lsb(n):
    """n 位字段，先读到的位为 LSB（非 Huffman 数据字段的规范读法）"""
    global i
    v = 0
    for k in range(n):
        v |= bits[i + k] << k
    i += n
    return v

bfinal = bits[0]; i = 1
btype = take_lsb(2)
print(f'block: bfinal={bfinal} btype={btype}')
if btype == 2:
    HLIT = take_lsb(5) + 257
    HDIST = take_lsb(5) + 1
    HCLEN = take_lsb(5) + 4
    print(f'HLIT={HLIT} HDIST={HDIST} HCLEN={HCLEN}')
    order = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15]
    cl = {}
    for k in range(HCLEN):
        v = take_lsb(3)
        cl[order[k]] = v
    print('code lengths (symbol:len):', sorted(cl.items()))
    # 验证 Kraft
    counts = {}
    for v in cl.values():
        counts[v] = counts.get(v, 0) + 1
    kraft = sum(c * (1.0 / (2 ** l)) for l, c in counts.items())
    print('kraft sum:', kraft)
print('first 32 decompressed bytes:', raw[:32].hex(' '))
print('row filter bytes (first 8 rows):', [raw[r * (ihdr[2] * ihdr[0] // 8 + 1) if False else 0] for r in range(0)])