# diag_craft2.py - tRNS check + full RGB dump of craft.png
import sys, os, struct
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'tools'))
from conv_textures import load_png

ROOT = r'D:\Code\AnnoyingVillagers'

print('=== original root folder still exists? ===')
for name in ['原版贴图-2151张', '物品', '图标', '生物', '界面UI']:
    print('  %s: %s' % (name, os.path.exists(os.path.join(ROOT, name))))

src = os.path.join(ROOT, 'Game', 'assets', '原版贴图-2151张', 'crafting_table_front.png')
data = open(src, 'rb').read()
pos = 8
print()
print('=== source chunks ===')
while pos + 8 <= len(data):
    ln = struct.unpack('>I', data[pos:pos + 4])[0]
    typ = data[pos + 4:pos + 8]
    body = data[pos + 8:pos + 8 + ln]
    print('  %s len=%d' % (typ.decode('latin1'), ln))
    if typ == b'tRNS':
        print('    tRNS bytes:', list(body))
    pos += 12 + ln

print()
print('=== craft.png 16x16 RGB hex dump ===')
W, H, px = load_png(os.path.join(ROOT, 'Game', 'textures', 'block', 'craft.png'))
for y in range(H):
    row = []
    for x in range(W):
        r, g, b, a = px[y][x]
        row.append('%02x%02x%02x' % (r, g, b) + ('' if a == 255 else '/%02x' % a))
    print(' '.join(row))