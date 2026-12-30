# diag_stone2.py - compare user's reference stone vs game's stone
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from conv_textures import load_png
D = os.path.dirname(os.path.abspath(__file__))
B = os.path.join(D, '..', 'textures', 'block')
chars = ' .:-=+*#%@'

def dump(label, path):
    W, H, px = load_png(path)
    print('=== %s  %dx%d ===' % (label, W, H))
    color = gray = trans = 0
    lums = []
    for row in px:
        for (r, g, b, a) in row:
            if a < 40: trans += 1
            elif max(r, g, b) - min(r, g, b) > 30: color += 1
            else:
                gray += 1
                lums.append((r*299+g*587+b*114)//1000)
    print('  color=%d gray=%d trans=%d' % (color, gray, trans))
    if lums:
        lums.sort()
        print('  gray lum: min=%d max=%d spread=%d' % (lums[0], lums[-1], lums[-1]-lums[0]))
    for sy in range(min(16, H)):
        line = ''
        for sx in range(min(16, W)):
            x = sx * W // 16 + W // 32
            y = sy * H // 16 + H // 32
            r, g, b, a = px[y][x]
            if a < 40: line += ' '
            else:
                lum = (r*299+g*587+b*114)//1000
                line += chars[min(9, lum*10//256)]
        print('  ' + line)
    # raw RGB hex of first row for precision
    print('  row0 RGB:', ['%02x%02x%02x' % px[0][x][:3] for x in range(min(16, W))])

dump('USER REFERENCE stone.png', os.path.join(D, 'ref_stone.png'))
print()
dump('GAME current stone.png', os.path.join(B, 'stone.png'))