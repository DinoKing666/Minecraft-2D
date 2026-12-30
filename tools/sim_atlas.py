# sim_atlas.py - simulate buildTex atlas layout vs the render sampling to detect a mismatch
# buildTex writes:  strip[lvl*1024 + py*32 + px]
# makeDIB(512,32):  DIB pixel(x,y) = buffer[y*512 + x], buffer[i]=strip[i]
# render samples:   BitBlt from (lvl*32, 0) size 32x32  => reads DIB(lvl*32+px, py)

def build():
    N = 16 * 32 * 32
    strip = [None] * N
    for lvl in range(16):
        for py in range(32):
            for px in range(32):
                strip[lvl * 1024 + py * 32 + px] = (lvl, px, py)
    return strip

strip = build()

def dib(x, y):
    # buffer[i] = strip[i]; pixel(x,y) = buffer[y*512 + x]
    i = y * 512 + x
    if i < 0 or i >= len(strip):
        return None
    return strip[i]

# What the renderer actually shows for light level lvl, screen-pixel (px,py):
#   reads DIB(lvl*32 + px, py)
mismatch = 0
examples = []
for lvl in range(16):
    for py in range(32):
        for px in range(32):
            got = dib(lvl * 32 + px, py)
            want = (lvl, px, py)
            if got != want:
                mismatch += 1
                if len(examples) < 6:
                    examples.append((lvl, px, py, got))

total = 16 * 32 * 32
print('atlas pixels:', total)
print('MISMATCH:', mismatch, '(%.1f%%)' % (100.0 * mismatch / total))
print('examples (lvl,px,py) -> got (lvl,px,py):')
for e in examples:
    print('   want', e[0], e[1], e[2], ' got', e[3])

# Also check: is the layout maybe consistent if we interpret differently?
# i.e., does render reading DIB(lvl*32+px, py) ever equal a "valid" block?
# Check row 0 only:
ok_row0 = all(dib(l * 32 + p, 0) == (l, p, 0) for l in range(16) for p in range(32))
print('row0 (py=0) correct for all levels:', ok_row0)
# Check column-contiguity: for lvl=0, what does each rendered row show?
print()
print('For lvl=0, rendered row py shows source pixel row (which light level, which row):')
for py in range(0, 32, 4):
    got = dib(0 * 32 + 0, py)   # px=0
    print('   rendered row %2d -> source %s' % (py, got))