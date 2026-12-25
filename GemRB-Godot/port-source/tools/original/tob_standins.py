"""Small stand-ins for the Throne of Bhaal files the demo lacks, so the upgrade can be run in both
games: tob_standins.py OVERRIDE_FOLDER... Use it on clones of the test games, never on the games."""
import os, struct, sys
sys.dont_write_bytecode = True
TO = [os.path.abspath(d) for d in sys.argv[1:]]
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../build/original')); sys.path.insert(0, '.')
from bcs import get
CHU, ITM, SPL, BCS, WMP, TDA = 0x3ea, 0x3ed, 0x3ee, 0x3ef, 0x3f7, 0x3f4
out = {}
out['worldm25.wmp'] = get('WORLDMAP', WMP)
out['loadh25.2da'] = get('LOADHINT', TDA)
out['startold.mos'] = get('START', 0x3ec)
out['baldur25.bcs'] = get('BALDUR', BCS)
for new, old in (('amul27', 'AMUL01'), ('bag19', 'BAG01'), ('bag19a', 'BAG01')): out[new + '.itm'] = get(old, ITM)
for new, old in (('spin200', 'SPIN101'), ('spin201', 'SPIN102'), ('spin202', 'SPIN104'), ('spin203', 'SPIN105'), ('spin661', 'SPIN101'), ('spin678', 'SPIN102')): out[new + '.spl'] = get(old, SPL)
u32 = lambda b, o: struct.unpack_from('<I', b, o)[0]
def tda(cols, rows, default='*'): return ('2DA V1.0\n%s\n%s\n' % (default, ' '.join(cols)) + ''.join(' '.join(map(str, r)) + '\n' for r in rows)).encode()
# the companions' table, with the two Throne of Bhaal columns
pd = [l.split() for l in get('PDIALOG', TDA).decode('latin1').splitlines()[2:] if l.split()]
out['pdialog.2da'] = tda(pd[0] + ['25JOIN_DIALOG_FILE', '25OVERRIDE_SCRIPT_FILE'], [(r + ['*'] * 4)[:4] + [r[0][:6] + '25J', 'DPLAYER2'] for r in pd[1:]])
# starting equipment: every kind of slot, a stack, the table's own LEATH14 slip, two items that exclude each other
kinds = 'ARMOR SHIELD HELM BAG RING1 RING2 CLOAK BOOTS AMULET GLOVES BELT AMMO1 AMMO2 AMMO3 ITEM1 ITEM2 ITEM3 WEAPON1 WEAPON2 WEAPON3'.split()
gear = 'LEATH14 SHLD01 HELM01 BAG01 RING06 RING02 CLCK01 BOOT01 AMUL01 BRAC01 BELT01 AROW01,20 * * POTN08,3 * * SW1H01 BOW01 SW1H04'.split()
who = ['FIGHTER', 'MAGE', 'THIEF', 'CLERIC']
out['25stweap.2da'] = tda(who, [[k] + [g] * len(who) for k, g in zip(kinds, gear)])
out['itemexcl.2da'] = tda(['VALUE'], [['RING06', 1], ['CLCK01', 1]], '0')
# one new area with a way out and a way in
out['xnewarea.2da'] = tda('AREA SCRIPT FLAGS ICON X Y LABEL NAME LINKS N E S W LINKS_TO'.split(), [[0, 'AR9999', 'AR9999', 7, 3, 300, 200, 7175, 7175, 'XL9999', 1, 0, 1, 0, 1]])
out['xl9999.2da'] = tda('AREA FLAGS ENTRY DISTANCE ENCPROB E1 E2 E3 E4 E5 LINKTO_DIR'.split(), [[0, 'AR0700', 1, 'Exit1', 2, 10, 'AR0041', '*', '*', '*', '*', 0], [1, 'AR0400', 2, 'Exit2', 3, 20, '*', '*', '*', '*', '*', 2], [2, 'AR0300', 4, 'Exit3', 4, 30, '*', '*', '*', '*', '*', '*']])
# three script actions the demo's list leaves out, with a wish table and another world map for them
out['action.ids'] = get('ACTION', 0x3f0).rstrip() + b'\r\n321 SetupWish(I:Column*,I:Count*)\r\n322 ExportParty(S:Path*)\r\n323 SetWorldmap(S:WorldMap*)\r\n324 QuitGame(I:A*,I:B*,I:C*)\r\n'
out['wish.2da'] = tda(['LOW', 'HIGH'], [[1, 7, 11], [2, 23, 12], [3, '*', 13]])
alt = bytearray(get('WORLDMAP', WMP)); first, = struct.unpack_from('<I', alt, u32(alt, 12) + 0x24)
struct.pack_into('<II', alt, first + 0x30, 0, 5); out['altmap.wmp'] = bytes(alt)
# seen movies, one of them playable, for the Movies menu (GemRB takes its variables from defaults.ini)
out['movidesc.2da'] = tda(['DESCRIPTION'], [['BHAAL', 19661], ['RESTINN', 19675], ['WYVERN', 19676], ['CAMP', 19662]], '-1')
ini = open('../../../ENGINE SOURCE/gemrb/unhardcoded/shared/defaults.ini').read()
out['defaults.ini'] = ini.replace('[Game Options]', '[Game Options]\nRESTINN = 1\nWYVERN = 1\nCAMP = 0', 1).encode()
# START's window 7, the choice between the two games: two texts and three buttons
d = bytearray(get('START', CHU)); wn, ct, wo = struct.unpack_from('<III', d, 8)
wins = [bytes(d[wo + i * 28:wo + i * 28 + 28]) for i in range(wn)]
def controls(w): n, = struct.unpack_from('<H', w, 14); f, = struct.unpack_from('<H', w, 24); return [bytes(d[o:o + l]) for o, l in (struct.unpack_from('<II', d, ct + (f + i) * 8) for i in range(n))]
allc = [controls(w) for w in wins]
text = next(c for w in allc for c in w if c[12] == 5); button = next(c for c in allc[0] if c[12] == 0)
place = lambda c, i, x, y: struct.pack('<IHH', i, x, y) + c[8:]
allc.append([place(text, 0, 20, 40), place(text, 1, 20, 160), place(button, 2, 360, 60), place(button, 3, 360, 180), place(button, 4, 360, 300)])
wins.append(struct.pack('<H', 7) + wins[0][2:])
base = len(d); nw = base; nc = nw + 28 * len(wins); data = nc + 8 * sum(map(len, allc)); W = b''; C = b''; D = b''; first = 0
for w, cs in zip(wins, allc):
    W += w[:14] + struct.pack('<H', len(cs)) + w[16:24] + struct.pack('<H', first) + w[26:]; first += len(cs)
    for c in cs: C += struct.pack('<II', data + len(D), len(c)); D += c
struct.pack_into('<III', d, 8, len(wins), nc, nw); out['start.chu'] = bytes(d) + W + C + D
for folder in TO:
    have = {f.lower(): f for f in os.listdir(folder)}
    for n, b in out.items(): open(os.path.join(folder, have.get(n, n)), 'wb').write(b)
print({n: len(b) for n, b in out.items()})
