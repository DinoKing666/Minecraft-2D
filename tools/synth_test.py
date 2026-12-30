import zlib, random, sys

# 生成多样化数据迫使 zlib 使用动态 Huffman 块
random.seed(42)
payload = bytearray()
# 文本片段
texts = [b'Hello world, this is a test of dynamic huffman blocks. ',
         b'ABC123 xyz 999! @#$%^&*() ',
         b'0123456789' * 20]
for i in range(300):
    payload += texts[i % 3]
    payload += bytes([random.randint(0, 255)])
# 重复模式（触发 match）
payload += b'abcdefghij' * 100
payload += bytes(random.randint(0, 255) for _ in range(500))
payload = bytes(payload)

# level 9 更可能用动态块
for level in (1, 6, 9):
    co = zlib.compressobj(level, zlib.DEFLATED, 15)
    stream = co.compress(payload) + co.flush()
    print('level', level, 'stream len', len(stream), 'roundtrip', zlib.decompress(stream) == payload)
    # 解析块头看类型
    bits = []
    for b in stream[2:]:
        for i in range(8):
            bits.append((b >> i) & 1)
    p = 0
    bfinal = bits[0]; p = 1
    btype = bits[p] | (bits[p+1] << 1); p += 2
    print('   bfinal=%d btype=%d' % (bfinal, btype))