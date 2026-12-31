"""conv_textures.py - 把原版素材降采样为游戏用 16x16/32x32 RGBA PNG。
用法: python conv_textures.py [blocks|items|icons|mobs|all]
  blocks -> Game/textures/block/  (16x16)
  items  -> Game/textures/item/   (16x16)
  icons  -> Game/textures/icon/   (16x16 HUD)
  mobs   -> Game/textures/mob/    (32x32, 需要 Pillow 解 webp)
"""
import os, sys, zlib, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from myinflate import inflate

ROOT = r'D:\Code\AnnoyingVillagers\Game\assets'
OUT = r'D:\Code\AnnoyingVillagers\Game\textures'
TEX = os.path.join(ROOT, '原版贴图-2151张')
ITEM = os.path.join(ROOT, '物品')
ICON = os.path.join(ROOT, '图标')
UI = os.path.join(ROOT, '界面UI')
MOB = os.path.join(ROOT, '生物')

# ---------- PNG 解码 ----------
def load_png(path):
    data = open(path, 'rb').read()
    if data[0:8] != b'\x89PNG\r\n\x1a\n':
        raise ValueError('not png: ' + path)
    pos = 8
    W = H = depth = ctype = interlace = 0
    idat = b''
    plte = None
    trns = None
    while pos + 8 <= len(data):
        ln = struct.unpack('>I', data[pos:pos + 4])[0]
        typ = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + ln]
        if typ == b'IHDR':
            W, H, depth, ctype, comp, filt, interlace = struct.unpack('>IIBBBBB', body)
        elif typ == b'PLTE':
            plte = body
        elif typ == b'tRNS':
            trns = body
        elif typ == b'IDAT':
            idat += body
        elif typ == b'IEND':
            break
        pos += 12 + ln
    if interlace != 0:
        raise ValueError('interlaced: ' + path)
    raw = inflate(idat)
    ch = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    bpp = max(1, (depth * ch + 7) // 8)
    rowBytes = (W * depth * ch + 7) // 8
    if len(raw) < H * (rowBytes + 1):
        raise ValueError('short raw: %s %d < %d' % (path, len(raw), H * (rowBytes + 1)))
    # 解过滤
    px = []  # list of rows of (r,g,b,a) 0-255
    prev = bytearray(rowBytes)
    for y in range(H):
        off = y * (rowBytes + 1)
        f = raw[off]
        cur = bytearray(raw[off + 1:off + 1 + rowBytes])
        for x in range(rowBytes):
            a = cur[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            v = cur[x]
            if f == 0:
                pass
            elif f == 1:
                cur[x] = (v + a) & 255
            elif f == 2:
                cur[x] = (v + b) & 255
            elif f == 3:
                cur[x] = (v + ((a + b) >> 1)) & 255
            else:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                cur[x] = (v + pr) & 255
        prev = cur
        row = []
        if ctype == 6:  # RGBA8
            for x in range(W):
                row.append((cur[x * 4], cur[x * 4 + 1], cur[x * 4 + 2], cur[x * 4 + 3]))
        elif ctype == 2:  # RGB8
            for x in range(W):
                row.append((cur[x * 3], cur[x * 3 + 1], cur[x * 3 + 2], 255))
        elif ctype == 3:  # palette
            for x in range(W):
                # 位展开 MSB 先行：depth 4 -> 字节 x>>1 的高/低半字节；depth 2 -> 2 位；depth 1 -> 1 位
                if depth == 8:
                    idx = cur[x]
                elif depth == 4:
                    idx = (cur[x >> 1] >> (4 * (1 - (x & 1)))) & 15
                elif depth == 2:
                    idx = (cur[x >> 2] >> (6 - 2 * (x & 3))) & 3
                else:
                    idx = (cur[x >> 3] >> (7 - (x & 7))) & 1
                r, g, b = plte[idx * 3], plte[idx * 3 + 1], plte[idx * 3 + 2]
                a = 255
                if trns and idx < len(trns):
                    a = trns[idx]
                row.append((r, g, b, a))
        elif ctype == 0:  # gray
            for x in range(W):
                g8 = cur[x] if depth == 8 else 0
                row.append((g8, g8, g8, 255))
        else:
            raise ValueError('unsupported ctype %d' % ctype)
        px.append(row)
    return W, H, px

# ---------- 降采样 ----------
def downsample(px, W, H, tw, th):
    """alpha 加权区域平均到 tw x th（与 C++ png_downsample_box 一致）。
    RGB 按 alpha 加权（预乘平均），避免透明像素污染边缘颜色。"""
    cw, chh = W // tw, H // th
    out = []
    for ty in range(th):
        row = []
        for tx in range(tw):
            sr = sg = sb = sa = 0
            n = 0
            for y in range(ty * chh, (ty + 1) * chh):
                src = px[y]
                for x in range(tx * cw, (tx + 1) * cw):
                    r, g, b, a = src[x]
                    sr += r * a; sg += g * a; sb += b * a; sa += a; n += 1
            if sa:
                row.append((sr // sa, sg // sa, sb // sa, sa // n))
            else:
                row.append((0, 0, 0, 0))
        out.append(row)
    return out

def save_png(path, rows, tw, th):
    raw = bytearray()
    for row in rows:
        raw.append(0)  # filter none
        for (r, g, b, a) in row:
            raw += bytes((r, g, b, a))
    def chunk(typ, body):
        c = struct.pack('>I', len(body)) + typ + body
        c += struct.pack('>I', zlib.crc32(typ + body) & 0xFFFFFFFF)
        return c
    ihdr = struct.pack('>IIBBBBB', tw, th, 8, 6, 0, 0, 0)
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', ihdr)
    comp = zlib.compress(bytes(raw), 9)
    png += chunk(b'IDAT', comp) + chunk(b'IEND', b'')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, 'wb').write(png)

def convert(src, dst, tw=16, th=16, tint=None):
    W, H, px = load_png(src)
    rows = downsample(px, W, H, tw, th)
    if tint:
        # 灰度遮罩染色：RGB 各通道乘系数，保留明暗层次与 alpha
        tr, tg, tb = tint
        rows = [[(min(255, int(r * tr + 0.5)), min(255, int(g * tg + 0.5)),
                  min(255, int(b * tb + 0.5)), a) for (r, g, b, a) in row] for row in rows]
    save_png(dst, rows, tw, th)
    # 透明度统计
    na = sum(1 for row in rows for p in row if p[3] < 250)
    print('  %s -> %s  %dx%d  alpha_px=%d%s' % (os.path.basename(src), os.path.basename(dst), tw, th, na,
          ('  tint=%s' % (tint,)) if tint else ''))

BLOCKS = [
    ('dirt.png', 'dirt'), ('grass_block_side.png', 'grass'), ('stone.png', 'stone'),
    ('cobblestone.png', 'cobble'), ('sand.png', 'sand'), ('sandstone_top.png', 'sandstone'),
    ('oak_log.png', 'log'), ('oak_leaves.png', 'leaves'), ('oak_planks.png', 'planks'),
    ('water_still.png', 'water'), ('lava_still.png', 'lava'),
    ('coal_ore.png', 'coal_ore'), ('iron_ore.png', 'iron_ore'), ('gold_ore.png', 'gold_ore'),
    ('diamond_ore.png', 'diamond_ore'), ('bedrock.png', 'bedrock'),
    ('tnt_side.png', 'tnt'), ('crafting_table_front.png', 'craft'),
    ('furnace_front.png', 'furnace'), ('furnace_front_on.png', 'furnace_on'),
    ('glass.png', 'glass'), ('bricks.png', 'brick'), ('mossy_cobblestone.png', 'mossy'),
    ('snow.png', 'snow'), ('ice.png', 'ice'), ('cactus_side.png', 'cactus'),
    ('spawner.png', 'spawner'), ('poppy.png', 'flower_r'), ('dandelion.png', 'flower_y'),
    ('gravel.png', 'gravel'),
    # ---- 下界 ----
    ('netherrack.png', 'netherrack'), ('nether_bricks.png', 'nether_bricks'),
    ('glowstone.png', 'glowstone'), ('soul_sand.png', 'soul_sand'), ('magma.png', 'magma'),
    ('nether_quartz_ore.png', 'nether_quartz_ore'), ('nether_gold_ore.png', 'nether_gold_ore'),
    ('obsidian.png', 'obsidian'), ('quartz_block_side.png', 'quartz_block'),
    ('nether_portal.png', 'nether_portal'), ('nether_wart_stage2.png', 'nether_wart'),
]

# 灰度遮罩图染色表：这些源图是 Bedrock 风格「灰度亮度图 + 透明通道」，本应由引擎染色。
# 系数 = 目标色 / 满亮度(255)，乘性染色可保留遮罩原有的明暗层次。
# 仅对真正需要颜色的遮罩图启用；石头/圆石/煤矿/雪等「本来就是灰的」不在此列。
TINTS = {
    'leaves': (0.51, 0.81, 0.35),  # 橡树叶 -> 绿
    'water':  (0.25, 0.47, 0.84),  # 水     -> 蓝
}
ITEMS = [
    ('Stick.png', 'stick'), ('Coal.png', 'coal'), ('Iron_Ingot.png', 'iron_ingot'),
    ('Gold_Ingot.png', 'gold_ingot'), ('Diamond.png', 'diamond'), ('Gunpowder.png', 'gunpowder'),
    ('Flint.png', 'flint'), ('Flint_And_Steel.png', 'flint_steel'), ('Apple.png', 'apple'),
    ('Beef.png', 'raw_beef'), ('Cooked_Beef.png', 'cooked_beef'), ('Rotten_Flesh.png', 'rotten_flesh'),
    ('Wooden_Pickaxe.png', 'w_pick'), ('Wooden_Axe.png', 'w_axe'), ('Wooden_Shovel.png', 'w_shovel'), ('Wooden_Sword.png', 'w_sword'),
    ('Stone_Pickaxe.png', 's_pick'), ('Stone_Axe.png', 's_axe'), ('Stone_Shovel.png', 's_shovel'), ('Stone_Sword.png', 's_sword'),
    ('Iron_Pickaxe.png', 'i_pick'), ('Iron_Axe.png', 'i_axe'), ('Iron_Shovel.png', 'i_shovel'), ('Iron_Sword.png', 'i_sword'),
    ('Diamond_Pickaxe.png', 'd_pick'), ('Diamond_Axe.png', 'd_axe'), ('Diamond_Shovel.png', 'd_shovel'), ('Diamond_Sword.png', 'd_sword'),
    # ---- 下界物品 ----
    ('Quartz.png', 'quartz'), ('Glowstone_Dust.png', 'glowstone_dust'),
    ('Blaze_Rod.png', 'blaze_rod'), ('Ghast_Tear.png', 'ghast_tear'),
]
ICONS = [
    ('Heart_Full.png', 'heart_full'), ('Heart_Half.png', 'heart_half'),
    ('Food_Full.png', 'food_full'), ('Food_Half.png', 'food_half'),
]
MOBS = [
    ('Zombie_Adult.webp', 'zombie'), ('Creeper.webp', 'creeper'), ('Spider.webp', 'spider'),
    ('Slime.webp', 'slime'), ('Pig_Adult.webp', 'pig'), ('Cow_Adult.webp', 'cow'),
]

def do_blocks():
    print('[blocks]')
    miss = 0
    for src, name in BLOCKS:
        p = os.path.join(TEX, src)
        if not os.path.exists(p):
            print('  MISSING:', src); miss += 1; continue
        convert(p, os.path.join(OUT, 'block', name + '.png'), tint=TINTS.get(name))
    # 箱子贴图来自界面UI
    p = os.path.join(UI, 'Chest.png')
    if os.path.exists(p):
        convert(p, os.path.join(OUT, 'block', 'chest.png'))
    else:
        print('  MISSING: 界面UI/Chest.png'); miss += 1
    return miss

def do_items():
    print('[items]')
    miss = 0
    for src, name in ITEMS:
        p = os.path.join(ITEM, src)
        if not os.path.exists(p):
            print('  MISSING:', src); miss += 1; continue
        convert(p, os.path.join(OUT, 'item', name + '.png'))
    return miss

def do_icons():
    print('[icons]')
    miss = 0
    for src, name in ICONS:
        p = os.path.join(ICON, src)
        if not os.path.exists(p):
            print('  MISSING:', src); miss += 1; continue
        convert(p, os.path.join(OUT, 'icon', name + '.png'))
    return miss

def do_mobs():
    print('[mobs] (webp -> 32x32, 需 Pillow)')
    try:
        from PIL import Image
    except ImportError:
        print('  Pillow 未安装，跳过 mobs')
        return 1
    miss = 0
    for src, name in MOBS:
        p = os.path.join(MOB, src)
        if not os.path.exists(p):
            print('  MISSING:', src); miss += 1; continue
        im = Image.open(p).convert('RGBA')
        # 裁到 alpha 包围盒
        bbox = im.getbbox()
        if bbox is None:
            print('  EMPTY:', src); miss += 1; continue
        im = im.crop(bbox)
        w, h = im.size
        # 缩放到 32 内（保持比例），底部对齐放到 32x32 画布
        scale = min(32.0 / w, 32.0 / h)
        nw, nh = max(1, int(w * scale + 0.5)), max(1, int(h * scale + 0.5))
        im = im.resize((nw, nh), Image.LANCZOS)
        canvas = Image.new('RGBA', (32, 32), (0, 0, 0, 0))
        canvas.paste(im, ((32 - nw) // 2, 32 - nh), im)
        rows = [[canvas.getpixel((x, y)) for x in range(32)] for y in range(32)]
        save_png(os.path.join(OUT, 'mob', name + '.png'), rows, 32, 32)
        print('  %s -> mob/%s.png (src %dx%d)' % (src, name, w, h))
    # 村民用界面UI 的 png
    p = os.path.join(UI, 'villager.png')
    if os.path.exists(p):
        im = Image.open(p).convert('RGBA')
        bbox = im.getbbox()
        im = im.crop(bbox)
        w, h = im.size
        scale = min(32.0 / w, 32.0 / h)
        nw, nh = max(1, int(w * scale + 0.5)), max(1, int(h * scale + 0.5))
        im = im.resize((nw, nh), Image.LANCZOS)
        canvas = Image.new('RGBA', (32, 32), (0, 0, 0, 0))
        canvas.paste(im, ((32 - nw) // 2, 32 - nh), im)
        rows = [[canvas.getpixel((x, y)) for x in range(32)] for y in range(32)]
        save_png(os.path.join(OUT, 'mob', 'villager.png'), rows, 32, 32)
        print('  villager.png -> mob/villager.png')
    return miss

if __name__ == '__main__':
    mode = sys.argv[1] if len(sys.argv) > 1 else 'all'
    miss = 0
    if mode in ('blocks', 'all'): miss += do_blocks()
    if mode in ('items', 'all'): miss += do_items()
    if mode in ('icons', 'all'): miss += do_icons()
    if mode in ('mobs', 'all'): miss += do_mobs()
    print('missing total:', miss)