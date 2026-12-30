# diag_shot2.py - ASCII render the user's screenshot to see layout
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from conv_textures import load_png

p = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'user_shot.png')
W, H, px = load_png(p)

# downsample to ~120 cols
cols = 120
rows = 60
chars = ' .:-=+*#%@'
for ry in range(rows):
    line = ''
    for rx in range(cols):
        x = rx * W // cols + W // (2 * cols)
        y = ry * H // rows + H // (2 * rows)
        r, g, b, a = px[y][x]
        lum = (r * 299 + g * 587 + b * 114) // 1000
        # mark colored (non-gray) pixels distinctly
        mx, mn = max(r, g, b), min(r, g, b)
        if mx - mn > 40:
            line += 'C'  # colored
        else:
            line += chars[min(9, lum * 10 // 256)]
    print(line)

# Also: find the player (should be a distinct colored sprite near center) and hotbar items
print()
print('=== colored-pixel clusters (possible items/player) ===')
from collections import defaultdict
seen = []
step = 8
for y in range(0, H, step):
    for x in range(0, W, step):
        r, g, b, a = px[y][x]
        mx, mn = max(r, g, b), min(r, g, b)
        if mx - mn > 60 and mx > 90:
            seen.append((x, y, (r, g, b)))
# report bounding regions
if seen:
    xs = [s[0] for s in seen]; ys = [s[1] for s in seen]
    print('colored px count(sampled):', len(seen))
    print('x range', min(xs), max(xs), ' y range', min(ys), max(ys))
    # show a few
    for s in seen[:40]:
        print('  ', s)
else:
    print('  (none)')