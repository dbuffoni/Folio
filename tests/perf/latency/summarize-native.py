import json,sys,statistics as st
from collections import defaultdict
for f in sys.argv[1:]:
    d=json.load(open(f)); print('==',f)
    by=defaultdict(list)
    for k in d['keys']: by[k['phase']].append(k['paint'])
    for p,v in by.items(): print(f"  keys {p:22s} n={len(v):2d} median={st.median(v):5.0f} max={max(v):5.0f}")
    for c in d['clicks']: print(f"  click {c['phase']:21s} paint={c['paint']} queue={c['queue']}")
    g=defaultdict(list)
    for x in d['gaps']: g[x['phase']].append(x['gap'])
    for p,v in g.items(): print(f"  gaps>50ms {p:18s} n={len(v)} max={max(v)} sum={sum(v)}")
