import re,sys
for s in ('gemrb','ours'):
    n=b=0; cur=set(); t=None
    for l in open('runs/books/%s.log'%s,errors='replace'):
        m=re.match(r'window (\S+)',l)
        if m: cur.add(m.group(1))
        if re.match(r'step \d+ describe',l):
            if 'GUIMG:2' in cur:
                n+=1
                if 'GUIW10:3' in cur or 'GUIW10:12' in cur: b+=1; print(s,'bars visible at',l.split()[1])
            cur=set()
    print(s,'book open',n,'with bars',b,'talk lines',open('runs/books/%s.log'%s,errors='replace').read().count('retrieve Anarg'))
