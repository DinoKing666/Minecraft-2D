# diag_stone.py - ASCII render key block textures to compare with screenshot
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from conv_textures import load_png
B = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'textures', 'block')
chars = ' .:-=+*#%@'
for fn in ['stone.png', 'dirt.png', 'grass.png', 'cobble.png', 'craft.png']:
    p = os.path.join(B, fn)
    if not os.path.exists(p):
        print('=== %s : MISSING ===' % fn); continue
    W, H, px = load_png(p)
    print('=== %s  %dx%d ===' % (fn, W, H))
    # color vs gray stats
    color = gray = trans = 0
    for row in px:
        for (r, g, b, a) in row:
            if a < 40: trans += 1
            elif max(r, g, b) - min(r, g, b) > 30: color += 1
            else: gray += 1
    print('   color=%d gray=%d transparent=%d' % (color, gray, trans))
    for sy in range(16):
        line = ''
        for sx in range(16):
            x = sx * W // 16 + W // 32
            y = sy * H // 16 + H // 32
            r, g, b, a = px[y][x]
            if a < 40: line += ' '
            else:
                lum = (r * 299 + g * 587 + b * 114) // 1000
                line += chars[min(9, lum * 10 // 256)]
        print('   ' + line)