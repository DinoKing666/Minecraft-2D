# diag_shot.py - analyze the user's screenshot pixel content
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from conv_textures import load_png

p = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'user_shot.png')
W, H, px = load_png(p)
print('image', W, 'x', H)

# Region layout guess: HUD hearts top-left, hotbar bottom-center.
# World = everything except a thin top strip and bottom strip.
def region_stats(y0, y1, label):
    from collections import Counter
    c = Counter()
    total = 0
    blackish = 0
    for y in range(max(0, y0), min(H, y1)):
        for x in range(W):
            r, g, b, a = px[y][x]
            total += 1
            lum = (r * 299 + g * 587 + b * 114) // 1000
            if lum < 16:
                blackish += 1
            # bucket color coarsely
            c[(r // 32 * 32, g // 32 * 32, b // 32 * 32)] += 1
    print('--- %s  (y %d..%d, %d px) ---' % (label, y0, y1, total))
    print('  near-black(<16 lum): %d  (%.1f%%)' % (blackish, 100.0 * blackish / total))
    print('  top colors:')
    for col, n in c.most_common(12):
        print('    RGB~%s  x%d' % (col, n))

# full world excluding top 8% (HUD) and bottom 10% (hotbar)
region_stats(0, int(H * 0.08), 'TOP HUD strip')
region_stats(int(H * 0.08), int(H * 0.90), 'WORLD body')
region_stats(int(H * 0.90), H, 'BOTTOM hotbar strip')

# Sample a grid of points across the world body to see block colors
print()
print('=== world-body sample grid (every 40px) ===')
for y in range(int(H * 0.12), int(H * 0.85), 40):
    row = []
    for x in range(20, W - 20, 40):
        r, g, b, a = px[y][x]
        row.append('%02x%02x%02x' % (r, g, b))
    print(' '.join(row))