"""extra_bit_order.py - 手工构造含 extra bits 的固定树流，用 zlib 验证 extra bits 位序"""
import zlib

# 固定 Huffman 树码（RFC 1951 3.2.6）:
#   字面量 0-143: 8 位, 码 0x30..0xBF
#   长度/距离 256-279: 7 位, 码 0x00..0x17
#   距离 0-31: 5 位, 码 0x00..0x1F
# payload: '01234567890' (11 字面量) + 匹配 len=11 dist=11
#   len 11 = sym 265 (LEN_BASE[8]=11, LEN_EXTRA[8]=1) -> ex=1 (1 位)
#   dist 11 = sym 6 (DIST_BASE[6]=9, DIST_EXTRA[6]=2) -> ex=2 (2 位, 值 2=0b10)
# EOB 256: 7 位码 0000000

def msb_bits(value, n):
    return [(value >> (n - 1 - i)) & 1 for i in range(n)]

def lsb_bits(value, n):
    return [(value >> i) & 1 for i in range(n)]

def craft(extra_lsb):
    bits = [1, 1, 0]  # bfinal=1, btype=01 (LSB 先行: 1,0)
    # 11 个字面量: '0'(48)..'9'(57),'0'(48) -> 码 0x30+val, 8 位 MSB 先行
    for ch in b'01234567890':
        code = 0x30 + ch
        bits += msb_bits(code, 8)
    # 长度 sym 265: 7 位码 = 265-256 = 9 = 0b0001001
    bits += msb_bits(9, 7)
    # 长度 extra bits: ex=1, 1 位
    bits += (lsb_bits(1, 1) if extra_lsb else msb_bits(1, 1))
    # 距离 sym 6: 5 位码 = 6 = 0b00110
    bits += msb_bits(6, 5)
    # 距离 extra bits: ex=2 (0b10), 2 位
    bits += (lsb_bits(2, 2) if extra_lsb else msb_bits(2, 2))
    # EOB 256: 7 位 0000000
    bits += [0] * 7
    while len(bits) % 8:
        bits.append(0)
    data = bytearray()
    for i in range(0, len(bits), 8):
        v = 0
        for k in range(8):
            v |= bits[i + k] << k
        data.append(v)
    payload = b'01234567890' * 2  # 11 字面量 + len=11 dist=11 匹配
    # adler32
    a, b = 1, 0
    for byte in payload:
        a = (a + byte) % 65521
        b = (b + a) % 65521
    adler = (b << 16) | a
    return bytes([0x78, 0x9C]) + bytes(data) + adler.to_bytes(4, 'big'), payload

for extra_lsb in (True, False):
    stream, payload = craft(extra_lsb)
    tag = 'extra=LSB先行' if extra_lsb else 'extra=MSB先行'
    try:
        r = zlib.decompress(stream)
        print(tag, '-> zlib 接受, 结果:', r, 'MATCH' if r == payload else 'MISMATCH')
    except Exception as e:
        print(tag, '-> zlib 拒绝:', e)