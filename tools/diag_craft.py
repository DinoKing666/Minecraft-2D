# diag_craft.py - diagnose crafting table texture pipeline
import sys, os, struct
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'tools'))
from conv_textures import load_png

ROOT = r'D:\Code\AnnoyingVillagers'

print('=== top-level of project root ===')
for e in sorted(os.listdir(ROOT)):
    p = os.path.join(ROOT, e)
    print(('  [D] ' if os.path.isdir(p) else '  [F] ') + e)

src = os.path.join(ROOT, 'Game', 'assets', '原版贴图-2151张', 'crafting_table_front.png')
print()
print('=== source crafting_table_front.png (from Game\\assets backup) ===')
print('exists:', os.path.exists(src))
if os.path.exists(src):
    data = open(src, 'rb').read()
    pos = 8
    while pos + 8 <= len(data):
        ln = struct.unpack('>I', data[pos:pos + 4])[0]
        typ = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + ln]
        if typ == b'IHDR':
            W, H, d, ct = struct.unpack('>IIBB', body[:10])
            print('IHDR: W=%d H=%d depth=%d ctype=%d' % (W, H, d, ct))
        if typ == b'PLTE':
            n = len(body) // 3
            print('PLTE(%d):' % n, [tuple(body[i * 3:i * 3 + 3]) for i in range(min(n, 24))])
        pos += 12 + ln
    W, H, px = load_png(src)
    chars = ' .:-=+*#%@'
    print('--- source center-sampled to 16x16 ---')
    for sy in range(16):
        line = ''
        for sx in range(16):
            x = sx * W // 16 + W // 32
            y = sy * H // 16 + H // 32
            r, g, b, a = px[y][x]
            if a < 40:
                line += ' '
            else:
                lum = (r * 299 + g * 587 + b * 114) // 1000
                line += chars[min(9, lum * 10 // 256)]
        print(line)
    # colorfulness check
    color = gray = 0
    for row in px:
        for (r, g, b, a) in row:
            if a < 8:
                continue
            if max(r, g, b) - min(r, g, b) > 20:
                color += 1
            else:
                gray += 1
    print('source color px=%d gray px=%d' % (color, gray))

print()
print('=== converted Game\\textures\\block\\craft.png RGB samples ===')
W2, H2, px2 = load_png(os.path.join(ROOT, 'Game', 'textures', 'block', 'craft.png'))
samples = [(r, g, b, a) for row in px2 for (r, g, b, a) in row if a > 8][:10]
print(samples)