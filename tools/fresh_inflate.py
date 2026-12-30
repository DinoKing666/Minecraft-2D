"""fresh_inflate.py - 全新独立 inflate 实现（严格按 RFC 1951），不参考 myinflate"""
import sys

def inflate(stream):
    # 跳过 zlib 头（2 字节），校验
    cmf, flg = stream[0], stream[1]
    assert cmf & 0x0F == 8
    pos = 2  # 字节位置（deflate 数据起点）
    bitbuf = 0
    bitcnt = 0
    _BRIDGE.append(lambda: bits(1))

    def bits(n):
        """取 n 位，LSB 先行（跨字节）。返回整数值。"""
        nonlocal pos, bitbuf, bitcnt
        v = 0
        for i in range(n):
            if bitcnt == 0:
                if pos >= len(stream):
                    raise RuntimeError('out of data')
                bitbuf = stream[pos]
                pos += 1
                bitcnt = 8
            v |= (bitbuf & 1) << i
            bitbuf >>= 1
            bitcnt -= 1
        return v

    def bits_msb(n):
        """取 n 位组成 MSB 先行的码字值。"""
        v = 0
        for i in range(n):
            v = (v << 1) | bits(1)
        return v

    out = bytearray()
    while True:
        bfinal = bits(1)
        btype = bits(2)
        if btype == 0:
            # stored：丢弃当前字节内剩余位
            bitbuf = 0
            bitcnt = 0
            ln = stream[pos] | (stream[pos + 1] << 8)
            pos += 4
            out.extend(stream[pos:pos + ln])
            pos += ln
        elif btype == 1 or btype == 2:
            # 构建树
            if btype == 1:
                ll = [8] * 144 + [9] * 112 + [7] * 24 + [8] * 8 + [0] * 8
                dd = [5] * 30 + [0] * 2
            else:
                hlit = bits(5) + 257
                hdist = bits(5) + 1
                hclen = bits(4) + 4
                order = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15]
                cl = [0] * 19
                for i in range(hclen):
                    cl[order[i]] = bits(3)
                # cl 树
                cltree = canon(cl, 19)
                lens = []
                while len(lens) < hlit + hdist:
                    s = dec(cltree)
                    if s < 16:
                        lens.append(s)
                    elif s == 16:
                        prev = lens[-1]
                        n = 3 + bits(2)
                        lens.extend([prev] * n)
                    elif s == 17:
                        lens.extend([0] * (3 + bits(3)))
                    else:
                        lens.extend([0] * (11 + bits(7)))
                ll = (lens[:hlit] + [0] * 288)[:288]
                dd = (lens[hlit:] + [0] * 32)[:32]
            lltree = canon(ll, 288)
            ddtree = canon(dd, 32)
            while True:
                s = dec(lltree)
                if s < 256:
                    out.append(s)
                elif s == 256:
                    break
                else:
                    # 长度
                    LB = [3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258]
                    LE = [0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0]
                    ln = LB[s - 257] + bits(LE[s - 257])
                    ds = dec(ddtree)
                    DB = [1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577]
                    DE = [0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13]
                    d = DB[ds] + bits(DE[ds])
                    if d > len(out):
                        raise RuntimeError('bad dist %d at %d' % (d, len(out)))
                    for i in range(ln):
                        out.append(out[-d])
        else:
            raise RuntimeError('bad btype')
        if bfinal:
            break
    return bytes(out)


def canon(lengths, nsym):
    """返回 {(码长, 码值): 符号} 字典。码值按 canonical 规则分配。"""
    counts = {}
    for l in lengths[:nsym]:
        if l:
            counts[l] = counts.get(l, 0) + 1
    code = [0] * 17
    for l in range(1, 16):
        code[l + 1] = (code[l] + counts.get(l, 0)) << 1
    tree = {}
    for s in sorted(range(nsym), key=lambda i: (lengths[i], i)):
        if lengths[s]:
            l = lengths[s]
            tree[(l, code[l])] = s
            code[l] += 1
    return tree


def dec(tree):
    """逐位解码（MSB 先行），返回符号。"""
    c = 0
    for l in range(1, 16):
        c = (c << 1) | _bit1()
        if (l, c) in tree:
            return tree[(l, c)]
    raise RuntimeError('decode fail')

# dec 需要访问 inflate 的位读取器——用全局桥接
_BRIDGE = []

def _bit1():
    return _BRIDGE[0]()


if __name__ == '__main__':
    data = open(sys.argv[1], 'rb').read() if len(sys.argv) > 1 else None
    print(len(inflate(data)) if data else 'need file')
