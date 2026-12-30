import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from conv_textures import load_png

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEX = os.path.join(ROOT, 'textures')

print('=== grayscale mask scan ===')
gray = []
total = 0
for sub in ['block', 'item', 'icon']:
    d = os.path.join(TEX, sub)
    for fn in sorted(os.listdir(d)):
        if not fn.endswith('.png'):
            continue
        total += 1
        W, H, px = load_png(os.path.join(d, fn))
        color = grayc = 0
        for row in px:
            for (r, g, b, a) in row:
                if a < 8:
                    continue
                if max(r, g, b) - min(r, g, b) > 20:
                    color += 1
                else:
                    grayc += 1
        tot = color + grayc
        if tot > 0 and grayc / tot > 0.9:
            gray.append((sub, fn, color, grayc))

if gray:
    print('grayscale mask textures (need tinting):')
    for sub, fn, c, g in gray:
        print('  %s/%s  color_px=%d gray_px=%d' % (sub, fn, c, g))
else:
    print('  (none fully grayscale)')
print('scanned:', total)