"""Runs the original GemRB and ours together on the same steps and compares them.

duo.py NAME STEPFILE [--limit SECONDS] [--only ours|gemrb]
A line "check TAG" in the step file is a picture and a description from both. Results go to
engine/build/original/runs/NAME: TAG_gemrb.png, TAG_ours.png, TAG_both.png (side by side, and the
difference), and the text differences are printed."""
import os, re, subprocess, sys, time, difflib
sys.dont_write_bytecode = True
O = '/Users/main/Custom/AI-Projects/GemRB/GemRB-Godot/port-source/build/original'
DEV = '/Users/main/Custom/AI-Projects/GemRB/GemRB-Godot/port-source/build/dev/godot'
GODOT = '/Applications/Godot_mono.app/Contents/MacOS/Godot'

def main():
    name, stepfile = sys.argv[1:3]
    limit = int(sys.argv[sys.argv.index('--limit') + 1]) if '--limit' in sys.argv else 60
    only = sys.argv[sys.argv.index('--only') + 1] if '--only' in sys.argv else ''
    run = f'{O}/runs/{name}'
    os.makedirs(run, exist_ok=True)
    tags = []
    procs = {}
    for side in ('gemrb', 'ours'):
        if only and side != only: continue
        out = []
        for line in open(stepfile):
            line = line.strip()
            if line.startswith('check '):
                tag = line[6:]
                if tag not in tags: tags.append(tag)
                out += ['describe', f'shot {run}/{tag}_{side}.bmp']
            elif line and not line.startswith('#'): out.append(line)
        if '--again' in sys.argv: procs[side] = None; continue
        steps = f'{run}/steps_{side}.txt'
        open(steps, 'w').write('\n'.join(out + ['quit']) + '\n')
        log = open(f'{run}/{side}.log', 'w')
        if side == 'gemrb':
            procs[side] = subprocess.Popen([f'{O}/b/gemrb/gemrb.app/Contents/MacOS/gemrb-plain', '-c', f'{O}/run.cfg'],
                cwd=O, env=dict(os.environ, GEMRB_STEPS=steps, SDL_MAC_BACKGROUND_APP='1'), stdout=log, stderr=log)
        else:
            procs[side] = subprocess.Popen([GODOT, '--path', '.', '--audio-driver', 'Dummy', 'tools/area_walk.tscn', '--', 'menu=1', f'steps={steps}'],
                cwd=DEV, stdout=log, stderr=log)
    end = time.time() + limit
    for side, p in procs.items():
        if p is None: continue
        try: code = p.wait(max(0.1, end - time.time()))
        except subprocess.TimeoutExpired: p.kill(); code = 'STOPPED at the time limit'
        print(side, 'exit', code)
    texts = {}
    for side in procs:
        data = open(f'{run}/{side}.log', errors='replace').read().replace('\0', '')
        print(side, 'missing controls:', re.findall(r'NO SUCH CONTROL step \d+ (.*)', data)[:5])
        got, block = [], []
        for line in data.splitlines(True):
            if re.match(r'step \d+ describe', line): got.append(''.join(block)); block = []
            elif re.match(r'window |area \w+ (?:time|\d)| actor |  (label )?\d+ @', line): block.append(line)
        texts[side] = dict(zip(tags, got))
    if only: return
    from PIL import Image, ImageChops
    for tag in tags:
        try:
            a = Image.open(f'{run}/{tag}_gemrb.bmp').convert('RGB'); b = Image.open(f'{run}/{tag}_ours.png').convert('RGB')
        except OSError as e: print('==', tag, 'NO PICTURE', e); continue
        a.save(f'{run}/{tag}_gemrb.png'); os.remove(f'{run}/{tag}_gemrb.bmp')
        if a.size != b.size: print('sizes', a.size, b.size); b = b.resize(a.size)
        d = ImageChops.difference(a, b).convert('L')
        m = d.point(lambda v: 255 if v > 24 else 0)
        n = m.histogram()[255]
        both = Image.new('RGB', (a.width * 2, a.height * 2)); both.paste(a, (0, 0)); both.paste(b, (a.width, 0)); both.paste(m.convert('RGB'), (0, a.height)); both.save(f'{run}/{tag}_both.png')
        print(f'== {tag}: {100 * n / (a.width * a.height):.2f}% of the picture differs, within {m.getbbox()}')
        x, y = (texts[s].get(tag, '').splitlines() for s in ('gemrb', 'ours'))
        for l in list(difflib.unified_diff(x, y, lineterm='', n=0))[2:60]:
            if not l.startswith('@@'): print('  ', l[:260])

main()
