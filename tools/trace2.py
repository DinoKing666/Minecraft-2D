import struct, sys, zlib

path = sys.argv[1] if len(sys.argv) > 1 else r'D:\Code\AnnoyingVillagers\原版贴图-2151张\dirt.png'
data = open(path, 'rb').read()
pos = 8
idat = b''
while pos + 8 <= len(data):
    ln = struct.unpack('>I', data[pos:pos+4])[0]
    typ = data[pos+4:pos+8]
    chunk = data[pos+8:pos+8+ln]
    if typ == b'IDAT':
        idat += chunk
    elif typ == b'IEND':
        break
    pos += 12 + ln

print('idat first 12 bytes:', idat[:12].hex(' '))
print('zlib header:', hex(idat[0]), hex(idat[1]))

def bitseq(msb_first):
    """返回位序列：msb_first=False 表示字节内 LSB 先行（deflate 规范）"""
    bits = []
    for b in idat[2:]:
        rng = range(7, -1, -1) if msb_first else range(8)
        for i in rng:
            bits.append((b >> i) & 1)
    return bits

def kraft_ok(lengths):
    counts = {}
    for l in lengths:
        if l:
            counts[l] = counts.get(l, 0) + 1
    s = sum(c * (2.0 ** (15 - l)) for l, c in counts.items())
    return s <= 32768, s

order = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15]

for msb_first in (False, True):
    bits = bitseq(msb_first)
    for field_lsb in (True, False):
        pos = [0]
        def take(n):
            v = 0
            for k in range(n):
                bit = bits[pos[0] + k]
                v |= bit << (k if field_lsb else (n - 1 - k))
            pos[0] += n
            return v
        pos[0] = 0
        bfinal = bits[0]; pos[0] = 1
        btype = take(2)
        if btype != 2:
            print(f'byteMSB={msb_first} fieldLSB={field_lsb}: btype={btype} (skip)')
            continue
        HLIT = take(5) + 257
        HDIST = take(5) + 1
        HCLEN = take(5) + 4
        clvals = [take(3) for _ in range(HCLEN)]
        cl = {order[k]: v for k, v in enumerate(clvals)}
        ok, s = kraft_ok(cl.values())
        print(f'byteMSB={msb_first} fieldLSB={field_lsb}: HLIT={HLIT} HDIST={HDIST} HCLEN={HCLEN} kraft={s} valid={ok}')
        print('   cl:', sorted(cl.items()))