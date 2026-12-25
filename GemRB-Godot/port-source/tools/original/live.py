"""Plays the original GemRB and ours at the same time, a few steps at a go, looking in between.

live.py start            starts both (stop them first), in the background
live.py do TAG "steps"   sends steps (separated by ;) to both, waits, then takes a picture and a
                         description of each: runs/live/TAG.png (original left, ours right)
live.py stop             quits both
Add --only ours|gemrb to `do`. New log lines (messages, errors) are printed, and the creatures."""
import os, re, subprocess, sys, time, signal
sys.dont_write_bytecode = True
O = '/Users/main/Custom/AI-Projects/GemRB/GemRB-Godot/port-source/build/original'
DEV = '/Users/main/Custom/AI-Projects/GemRB/GemRB-Godot/port-source/build/dev/godot'
GODOT = '/Applications/Godot_mono.app/Contents/MacOS/Godot'
R = f'{O}/runs/live'
SIDES = ('gemrb', 'ours')

def start():
    os.makedirs(R, exist_ok=True)
    for f in os.listdir(R): os.remove(f'{R}/{f}')
    pids = []
    for s in SIDES:
        open(f'{R}/{s}.txt', 'w').close(); open(f'{R}/{s}.seen', 'w').write('0')
        log = open(f'{R}/{s}.log', 'w')
        if s == 'gemrb': p = subprocess.Popen([f'{O}/b/gemrb/gemrb.app/Contents/MacOS/gemrb-plain', '-c', f'{O}/run.cfg'], cwd=O, env=dict(os.environ, GEMRB_STEPS=f'{R}/{s}.txt', SDL_MAC_BACKGROUND_APP='1'), stdout=log, stderr=log, start_new_session=True)
        else: p = subprocess.Popen([GODOT, '--path', '.', '--audio-driver', 'Dummy', 'tools/area_walk.tscn', '--', 'menu=1', 'recorder=1', f'steps={R}/{s}.txt'], cwd=DEV, stdout=log, stderr=log, start_new_session=True)
        pids.append(f'{s} {p.pid}')
    open(f'{R}/pids', 'w').write('\n'.join(pids)); print(pids)

def alive(s):
    pid = int(dict(l.split() for l in open(f'{R}/pids').read().splitlines())[s])
    try: os.kill(pid, 0); return True
    except OSError: return False

def do(tag, steps, sides):
    for s in sides:
        pic = f'{R}/{tag}_{s}.bmp'
        for f in (pic, pic[:-3] + 'png'):
            if os.path.exists(f): os.remove(f)
        with open(f'{R}/{s}.txt', 'a') as f: f.write(''.join(l.strip() + '\n' for l in steps.split(';') if l.strip()) + f'describe\nshot {pic}\nwait 1\n')
    end = time.time() + 80
    todo = set(sides)
    while todo and time.time() < end:
        time.sleep(0.2)
        for s in list(todo):
            if any(os.path.exists(f'{R}/{tag}_{s}.{x}') for x in ('bmp', 'png')) or not alive(s): todo.discard(s)
    time.sleep(0.4)
    from PIL import Image
    ims = []
    for s in sides:
        f = next((f'{R}/{tag}_{s}.{x}' for x in ('png', 'bmp') if os.path.exists(f'{R}/{tag}_{s}.{x}')), None)
        if f: ims.append(Image.open(f).convert('RGB').resize((1280, 800)))
        data = open(f'{R}/{s}.log', errors='replace').read().replace('\0', '')
        seen = int(open(f'{R}/{s}.seen').read()); open(f'{R}/{s}.seen', 'w').write(str(len(data)))
        print(f'## {s}', '' if f else 'NO PICTURE', '' if alive(s) else 'NOT RUNNING')
        text = ''
        for l in data[seen:].splitlines():
            if re.match(r'(step |area frames|Couldn|\s+at:|\s+GDScript|\s+\[\d)|\[(GUI|ResourceM|AREImp|MUSImp)', l) or not l.strip() or re.match(r'  (label )?\d+ @', l) and not re.search(r"  1 @208|MSGWIN", l): continue
            if l.startswith(' actor') and ' party 0 ' in l and '--all' not in sys.argv: continue
            print('  ', l[:100] + ('...' + l[-160:] if len(l) > 260 else l[100:260]))
    if ims:
        w = Image.new('RGB', (1280 * len(ims), 800))
        for i, im in enumerate(ims): w.paste(im, (1280 * i, 0))
        w.save(f'{R}/{tag}.png')

if sys.argv[1] == 'start': start()
elif sys.argv[1] == 'do': do(sys.argv[2], sys.argv[3], [sys.argv[sys.argv.index('--only') + 1]] if '--only' in sys.argv else SIDES)
elif sys.argv[1] != 'stop': sys.exit(__doc__)
else:
    for l in open(f'{R}/pids').read().splitlines():
        s, pid = l.split()
        if alive(s): os.kill(int(pid), signal.SIGKILL if s == 'gemrb' else signal.SIGTERM) # GemRB ignores SIGTERM
