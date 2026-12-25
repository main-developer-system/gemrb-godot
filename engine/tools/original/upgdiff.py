"""What an upgraded save holds: upgdiff.py FOLDER... prints one line for each fact, to compare with diff."""
import os, struct, sys
u = lambda b, o: struct.unpack_from('<I', b, o)[0]; h = lambda b, o: struct.unpack_from('<H', b, o)[0]
z = lambda b: b.split(b'\0')[0].decode('latin1').lower() # names ignore case
for d in sys.argv[1:]:
    f = {n.lower(): open(os.path.join(d, n), 'rb').read() for n in os.listdir(d)}
    b = f['baldur.gam']; print('reputation', u(b, 0x54), 'expansion', u(b, 0x64), 'area', z(b[0x58:0x60]))
    o, n = u(b, 0x38), u(b, 0x3c)
    for k, v in sorted((z(b[o + i * 84:o + i * 84 + 32]).upper(), u(b, o + i * 84 + 40)) for i in range(n)): print('var', k, v)
    for i in range(u(b, 0x24)):
        e = b[u(b, 0x20) + i * 0x160:][:0x160]; c = b[u(e, 4):u(e, 4) + u(e, 8)]; w = 'pc%d ' % i + z(c[0x280:0x2a0])
        print(w, 'selected', h(e, 0), 'xp', u(c, 0x18), 'dialog', z(c[0x2cc:0x2d4]), 'scripts', [z(c[x:x + 8]) for x in range(0x248, 0x270, 8)])
        so, io = u(c, 0x2b8), u(c, 0x2bc); items = [c[io + k * 20:io + k * 20 + 20] for k in range(u(c, 0x2c0))]
        for s in range((len(c[so:]) - 4) // 2 if so > io else 38):
            k = h(c, so + s * 2)
            if k != 0xffff and k < len(items): t = items[k]; print(w, 'slot', s, z(t[:8]), 'count', h(t, 10), h(t, 12), h(t, 14), 'flags', hex(u(t, 16)))
        ko = u(c, 0x2a0); print(w, 'known', sorted((z(c[ko + k * 12:ko + k * 12 + 8]), h(c, ko + k * 12 + 8), h(c, ko + k * 12 + 10)) for k in range(u(c, 0x2a4))))
        mo = u(c, 0x2b0); print(w, 'memorized', sorted((z(c[mo + k * 12:mo + k * 12 + 8]), u(c, mo + k * 12 + 8)) for k in range(u(c, 0x2b4))))
    for m in sorted(n for n in f if n.endswith('.wmp')):
        w = f[m]; e = u(w, 12); ac, ao, lo, lc = struct.unpack_from('<IIII', w, e + 0x20); print(m, len(w), 'areas', ac, 'links', lc)
        for i in range(ac): a = w[ao + i * 0xf0:][:0xf0]; print(m, i, a[:0xf0].rstrip(b'\0').hex())
        for i in range(lc): print(m, 'link', i, w[lo + i * 0xd8:][:0xd8].rstrip(b'\0').hex())
