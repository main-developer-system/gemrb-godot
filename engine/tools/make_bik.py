# SPDX-License-Identifier: GPL-2.0-or-later
"""Writes a small BIK movie (BIKi) that uses every kind of block, to test the decoder without a game that
has one. usage: make_bik.py OUT.bik [width height frames rdft|dct|none [stereo]]
The choices are random (fixed seed), the values are kept in range, so any right decoder shows the same."""
import random, struct, sys, os, re

out = sys.argv[1]
W, H, N = (int(a) for a in (sys.argv[2:5] or (320, 176, 30)))
AUDIO = sys.argv[5] if len(sys.argv) > 5 else "rdft"
STEREO = len(sys.argv) > 6
RATE, FPS = 22050, 15
rnd = random.Random(7)
here = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(here, "../src/core/bik/binkdata.h")).read()
def table(name):
    body = src[src.index(name):]; body = body[body.index("=") + 1:body.index(";")]
    return [int(x, 0) for x in re.findall(r"0x[0-9A-Fa-f]+|\d+", body)]
BITS, LENS = table("bink_tree_bits"), table("bink_tree_lens")

class Writer:
    def __init__(s): s.v = 0; s.n = 0
    def put(s, value, bits):
        assert 0 <= value < (1 << bits), (value, bits)
        s.v |= value << s.n; s.n += bits
    def align(s): s.n = (s.n + 31) & ~31
    def bytes(s): s.align(); return s.v.to_bytes(s.n // 8, "little")

class Tree:
    def __init__(s, w):
        s.num = rnd.randrange(16); w.put(s.num, 4)
        s.syms = list(range(16))
        if not s.num: return
        if rnd.random() < .5:                       # some symbols first, the rest in order
            first = rnd.sample(range(16), rnd.randint(1, 8))
            w.put(1, 1); w.put(len(first) - 1, 3)
            for f in first: w.put(f, 4)
            s.syms = first + [i for i in range(16) if i not in first]
        else:                                       # merges
            w.put(0, 1); depth = rnd.randrange(4); w.put(depth, 2)
            cur = list(range(16))
            for i in range(depth + 1):
                size = 1 << i; new = []
                for t in range(0, 16, size * 2):
                    a, b = cur[t:t + size], cur[t + size:t + 2 * size]
                    while a and b:
                        bit = rnd.randrange(2); w.put(bit, 1); new.append((b if bit else a).pop(0))
                    new += a + b
                cur = new
            s.syms = cur
    def put(s, w, v):
        i = s.syms.index(v); w.put(BITS[s.num * 16 + i], LENS[s.num * 16 + i])

SKIP, SCALED, MOTION, RUN, RESIDUE, INTRA, FILL, INTER, PATTERN, RAW = range(10)
TYPES, SUBS, COLORS, PATTERNS, XOFF, YOFF, INTRADC, INTERDC, RUNS = range(9)
log2 = lambda v: v.bit_length() - 1

def coeffs(w):                                      # read_dct_coeffs, with the decoder's own lists
    bits = rnd.choice((0, 1, 2, 3, 4)); w.put(bits, 4); bits -= 1
    lst = [None] * 64 + [(4, 0), (24, 0), (44, 0), (1, 3), (2, 3), (3, 3)]; start = 64
    def value():
        if bits: w.put(rnd.randrange(1 << bits), bits)
        w.put(rnd.randrange(2), 1)
    while bits >= 0:
        pos = start
        while pos < len(lst):
            if lst[pos] is None: pos += 1; continue
            go = rnd.random() < .3; w.put(int(go), 1)
            if not go: pos += 1; continue
            c, mode = lst[pos]
            if mode in (0, 2):
                if mode == 0: lst[pos] = (c + 4, 1)
                else: lst[pos] = None; pos += 1
                for i in range(4):
                    later = rnd.random() < .5; w.put(int(later), 1)
                    if later: start -= 1; lst[start] = (c + i, 3)
                    else: value()
            elif mode == 1:
                lst[pos] = (c, 2); lst += [(c + 4 * k, 2) for k in (1, 2, 3)]
            else: value(); lst[pos] = None; pos += 1
        bits -= 1
    w.put(rnd.randrange(6), 4)                      # quantizer

def residue(w):
    left = rnd.randrange(20); w.put(left, 7)
    top = rnd.randrange(4); w.put(top, 3); mask = 1 << top
    lst = [None] * 64 + [(4, 0), (24, 0), (44, 0), (0, 2)]; start = 64; nz = 0
    while mask:
        for i in range(nz):
            b = rnd.randrange(2); w.put(b, 1)
            if b:
                left -= 1
                if left < 0: return
        pos = start
        while pos < len(lst):
            if lst[pos] is None: pos += 1; continue
            go = rnd.random() < .5; w.put(int(go), 1)
            if not go: pos += 1; continue
            c, mode = lst[pos]
            if mode in (0, 2):
                if mode == 0: lst[pos] = (c + 4, 1)
                else: lst[pos] = None; pos += 1
                for i in range(4):
                    later = rnd.random() < .5; w.put(int(later), 1)
                    if later: start -= 1; lst[start] = (c + i, 3)
                    else:
                        w.put(rnd.randrange(2), 1); nz += 1; left -= 1
                        if left < 0: return
            elif mode == 1:
                lst[pos] = (c, 2); lst += [(c + 4 * k, 2) for k in (1, 2, 3)]
            else:
                w.put(rnd.randrange(2), 1); nz += 1; lst[pos] = None; pos += 1; left -= 1
                if left < 0: return
        mask >>= 1

def plane(w, p, first):
    width = W >> 1 if p else W
    bw, bh = ((W + 15) >> 4, (H + 15) >> 4) if p else ((W + 7) >> 3, (H + 7) >> 3)
    w8 = width >> 3
    lens = [0] * 9
    lens[TYPES] = log2(w8 + 511) + 1; lens[SUBS] = log2((width >> 4) + 511) + 1
    lens[COLORS] = log2(w8 * 64 + 511) + 1
    for i in (INTRADC, INTERDC, XOFF, YOFF): lens[i] = log2(w8 + 511) + 1
    lens[PATTERNS] = log2((bw << 3) + 511) + 1; lens[RUNS] = log2(w8 * 48 + 511) + 1
    trees = {}
    for i in range(9):
        if i == COLORS: high = [Tree(w) for _ in range(16)]
        if i not in (INTRADC, INTERDC): trees[i] = Tree(w)
    base = rnd.randrange(60, 180)
    color = lambda: min(255, max(0, base + rnd.randint(-40, 40)))
    above = [None] * bw                            # scaled blocks reach into the odd row below
    for by in range(bh):
        q = [[] for _ in range(9)]; tail = []      # what this row takes from each bundle; the bits after them
        def runs(w2, fill):
            w2.append(("bits", rnd.randrange(16), 4)); i = 0
            while i < 63:
                r = min(rnd.randint(1, 16), 64 - i)
                q[RUNS].append(r - 1); same = rnd.randrange(2); w2.append(("bits", same, 1))
                q[COLORS] += [color() for _ in range(1 if same else r)]; i += r
            if i == 63: q[COLORS].append(color())
        bx = 0
        while bx < bw:
            if by & 1 and above[bx] == SCALED:
                q[TYPES].append(SCALED); bx += 2; continue
            kinds = [FILL, INTRA, PATTERN, RAW, RUN]
            if not first: kinds += [SKIP] * 3 + [MOTION, MOTION, RESIDUE, INTER]
            if not by & 1 and by + 1 < bh and bx + 1 < bw and bx % 2 == 0: kinds += [SCALED] * 4
            k = rnd.choice(kinds); q[TYPES].append(k)
            if not by & 1: above[bx] = k
            step = 1
            if k == SCALED:
                above[bx] = SCALED; above[bx + 1] = None; step = 2
                k = rnd.choice((RUN, INTRA, FILL, PATTERN, RAW)); q[SUBS].append(k)
            if k in (MOTION, RESIDUE, INTER):
                q[XOFF].append(rnd.randint(max(-7, -bx * 8), min(7, (bw - 1 - bx) * 8)))
                q[YOFF].append(rnd.randint(max(-7, -by * 8), min(7, (bh - 1 - by) * 8)))
            if k == RUN: runs(tail, step == 2)
            elif k == RESIDUE: tail.append(("residue",))
            elif k == INTRA: q[INTRADC].append(rnd.randint(500, 1500)); tail.append(("dct",))
            elif k == INTER: q[INTERDC].append(rnd.randint(-60, 60)); tail.append(("dct",))
            elif k == FILL: q[COLORS].append(color())
            elif k == PATTERN: q[COLORS] += [color(), color()]; q[PATTERNS] += [rnd.randrange(256) for _ in range(8)]
            elif k == RAW: q[COLORS] += [color() for _ in range(64)]
            bx += step
        for i in range(9): rows[i].append(q[i])
        tails.append(tail)
    return lens, trees, high

# Bundles are filled a row at a time, but a decoder only asks for more when all is used, and a length
# of 0 ends a bundle for the whole plane. So rows are planned first, then written: a row that needs
# nothing is given the next rows' values in advance (or the end mark, when no row needs any).
def write_plane(w, p, first):
    global rows, tails
    rows = [[] for _ in range(9)]; tails = []
    lens, trees, high = plane(w, p, first)
    last = 0
    ended = [False] * 9; waiting = [0] * 9
    for by, tail in enumerate(tails):
        for i in range(9):
            if ended[i]: continue
            if waiting[i] == 0:                    # all used: the decoder reads a length here
                j = by
                while j < len(rows[i]) and not rows[i][j]: j += 1
                if j == len(rows[i]): w.put(0, lens[i]); ended[i] = True; continue
                v = rows[i][j]; waiting[i] = len(v); w.put(len(v), lens[i])
                if i in (TYPES, SUBS):
                    if len(set(v)) == 1: w.put(1, 1); w.put(v[0], 4)
                    else:
                        w.put(0, 1); n = 0; prev = 0
                        while n < len(v):
                            run = next((r for r in (32, 12, 8, 4) if v[n:n + r] == [prev] * r), 0)
                            if run: trees[i].put(w, {4: 12, 8: 13, 12: 14, 32: 15}[run]); n += run
                            else: trees[i].put(w, v[n]); prev = v[n]; n += 1
                elif i == COLORS:
                    same = len(set(v)) == 1; w.put(int(same), 1)
                    for c in v[:1] if same else v:
                        high[last].put(w, c >> 4); last = c >> 4; trees[i].put(w, c & 15)
                elif i == PATTERNS:
                    for c in v: trees[i].put(w, c & 15); trees[i].put(w, c >> 4)
                elif i in (XOFF, YOFF):
                    same = len(set(v)) == 1; w.put(int(same), 1)
                    for c in v[:1] if same else v:
                        w.put(abs(c), 4) if same else trees[i].put(w, abs(c))
                        if c: w.put(int(c < 0), 1)
                elif i in (INTRADC, INTERDC):
                    if i == INTRADC: w.put(v[0], 11)
                    else:
                        w.put(abs(v[0]), 10)
                        if v[0]: w.put(int(v[0] < 0), 1)
                    for n in range(1, len(v), 8):
                        d = [v[m] - v[m - 1] for m in range(n, min(n + 8, len(v)))]
                        size = max(abs(x) for x in d).bit_length(); w.put(size, 4)
                        if size:
                            for x in d:
                                w.put(abs(x), size)
                                if x: w.put(int(x < 0), 1)
                else:
                    same = len(set(v)) == 1; w.put(int(same), 1)
                    for c in v[:1] if same else v: w.put(c, 4) if same else trees[i].put(w, c)
            waiting[i] -= len(rows[i][by])
        for t in tail:
            if t[0] == "bits": w.put(t[1], t[2])
            elif t[0] == "dct": coeffs(w)
            else: residue(w)
    w.align()

def audio(blocks):
    ch = 2 if STEREO else 1
    frame = 1 << (10 if RATE >= 22050 else 9)
    parts = ch if AUDIO == "dct" else 1
    if AUDIO != "dct": frame *= ch
    half = (RATE * (1 if AUDIO == "dct" else ch) + 1) // 2
    crit = [100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500, 24500]
    bands = 1
    while bands < 25 and half > crit[bands - 1]: bands += 1
    w = Writer(); w.put(blocks * (frame - frame // 16) * parts * 2, 32)
    for b in range(blocks):
        if AUDIO == "dct": w.put(0, 2)
        for c in range(parts):
            for k in range(2): w.put(rnd.randint(0, 9), 5); w.put(rnd.randrange(1 << 23), 23); w.put(rnd.randrange(2), 1)
            for k in range(bands): w.put(rnd.randint(20, 40), 8)
            i = 2
            while i < frame:
                if rnd.randrange(2): r = rnd.randrange(16); w.put(1, 1); w.put(r, 4); j = i + [2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 32, 64][r] * 8
                else: w.put(0, 1); j = i + 8
                j = min(j, frame); width = rnd.choice((0, 0, 1, 2, 3)); w.put(width, 4)
                for _ in range(i, j) if width else ():
                    v = rnd.randrange(1 << width); w.put(v, width)
                    if v: w.put(rnd.randrange(2), 1)
                i = j
        w.align()
    return w.bytes()

per = (1 << 10) * 15 // 16; sent = 0; frames = []
for f in range(N):
    a = b""
    if AUDIO != "none":
        need = (f + 1) * RATE // FPS + 4 * per; n = -(-(need - sent) // per); a = audio(n) if n > 0 else b""; sent += max(n, 0) * per
    w = Writer(); w.put(0, 32)
    for p in range(3): write_plane(w, p, f == 0)
    v = w.bytes()
    frames.append((struct.pack("<I", len(a)) if AUDIO != "none" else b"") + a + v)
tracks = int(AUDIO != "none")
flags = 0x4000 | (0x2000 if STEREO else 0) | (0x1000 if AUDIO == "dct" else 0)
head = struct.pack("<IIIIIII", W, H, FPS, 1, 0, tracks, 0)[:24]
extra = struct.pack("<IHHI", 0x10000, RATE, flags, 0) if tracks else b""
start = 20 + len(head) + len(extra) + 4 * (N + 1)
pos = [start]
for x in frames: pos.append(pos[-1] + len(x))
size = pos[-1]
with open(out, "wb") as o:
    o.write(b"BIKi" + struct.pack("<IIII", size - 8, N, max(map(len, frames)), N) + head + extra)
    o.write(struct.pack("<%dI" % (N + 1), *[p | int(i == 0) for i, p in enumerate(pos)]))
    for x in frames: o.write(x)
print(out, size, "bytes")
