# sim_atlas2.py - verify the FIXED buildTex layout round-trips through the render sampling
def run(write_fn, label):
    strip = [None] * (16 * 32 * 32)
    for lvl in range(16):
        for py in range(32):
            for px in range(32):
                strip[write_fn(lvl, px, py)] = (lvl, px, py)
    def dib(x, y):
        i = y * 512 + x
        return strip[i] if 0 <= i < len(strip) else None
    mismatch = 0
    for lvl in range(16):
        for py in range(32):
            for px in range(32):
                if dib(lvl * 32 + px, py) != (lvl, px, py):
                    mismatch += 1
    total = 16 * 32 * 32
    print('%-28s mismatch=%d/%d' % (label, mismatch, total))

# current (buggy): lvl*1024 + py*32 + px
run(lambda l, x, y: l * 1024 + y * 32 + x, 'CURRENT  lvl*1024+py*32+px')
# fixed: py*512 + lvl*32 + px  (horizontal column layout)
run(lambda l, x, y: y * 512 + l * 32 + x, 'FIXED    py*512+lvl*32+px')