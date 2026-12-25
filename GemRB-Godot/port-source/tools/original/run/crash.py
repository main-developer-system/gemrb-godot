import json,sys,glob,os
for n in sys.argv[1:]:
    c=glob.glob(os.path.expanduser(f'~/Library/Logs/DiagnosticReports/{n}*'))
    if not c: print(n,'no report'); continue
    f=max(c,key=os.path.getmtime)
    s=open(f).read(); d=json.loads(s[s.index('\n')+1:]); print(f,d['exception'].get('type'),d['exception'].get('subtype'),d.get('asi'))
    t=d['threads'][d['faultingThread']]
    for x in t['frames'][:16]: print('  ',x.get('symbol'),x.get('sourceFile'),x.get('sourceLine'))
