# traco do ares-64 + secoes do .map -> arquivos binarios para o simulador de cache de instrucoes (icsim.c)
#   prep.py PADRAO.secs.json (link sem hot.ld) REAL.secs.json (build do traco) REAL_hot.ld TRACO SAIDA
# Os indices seguem a ordem padrao do linker (sem lista quente): e onde cada secao fora da lista vai parar.
import json, struct, sys, bisect, re
from collections import Counter
dflt_json, real_json, hot_ld, trace, outp = sys.argv[1:6]
D = json.load(open(dflt_json)); R = json.load(open(real_json))
hot = [re.match(r'\s*\*\((\S+)\)', l).group(1) for l in open(hot_ld) if re.match(r'\s*\*\(\.text\.', l)]
key = lambda s: (s['name'], s['file'])
di = {key(s): i for i, s in enumerate(D)}
assert len(di) == len(D)
names = Counter(s['name'] for s in D)
boot = len(D)   # pseudo-secao .boot (entrypoint.o): logo depois da lista quente
S = D + [dict(name='.boot', addr=0, size=0x80, align=16, file='boot')]
real_addr = [0] * len(S)
for s in R: real_addr[di[key(s)]] = s['addr']
order = sorted(range(len(R)), key=lambda i: R[i]['addr'])
oa = [R[i]['addr'] for i in order]
runs = []; fixed = 0; nrec = 0
data = open(trace, 'rb').read()
assert data[:8] == b'P64XTRC1'
for k in range(2080, len(data) - 11, 12):
    a, b, tc = struct.unpack_from('<III', data, k)
    if tc >> 28 != 0: continue
    nrec += 1
    while a < b:
        j = bisect.bisect_right(oa, a) - 1
        s = R[order[j]] if j >= 0 else None
        if s is None or a >= s['addr'] + s['size']:   # fora do .text (vetor de excecao em 0x80000180): endereco fixo
            nxt = oa[j + 1] if j + 1 < len(oa) else 0xffffffff
            end = min(b, nxt); runs.append((0xffffffff, a, end)); fixed += 1; a = end; continue
        end = min(b, s['addr'] + s['size'])
        runs.append((di[key(s)], a - s['addr'], end - s['addr'])); a = end
movable = [1 if (s['name'].startswith('.text.') and names[s['name']] == 1 and s['size'] > 0) else 0 for s in S]
with open(outp + '.secs', 'wb') as o:
    o.write(struct.pack('<I', len(S)))
    for s, mv, ra in zip(S, movable, real_addr): o.write(struct.pack('<IIIB', s['size'], s['align'], ra, mv))
with open(outp + '.runs', 'wb') as o:
    o.write(struct.pack('<I', len(runs)))
    for r in runs: o.write(struct.pack('<III', *r))
nidx = {s['name']: i for i, s in enumerate(S) if names.get(s['name']) == 1}
with open(outp + '.hot', 'w') as o:
    o.write(' '.join(str(nidx[h]) for h in hot if h in nidx) + '\n')
with open(outp + '.names', 'w') as o:
    for s in S: o.write(s['name'] + '\n')
print('fixos', fixed, 'secoes', len(S), 'quentes', len(hot), 'faixas', nrec, 'trechos', len(runs), 'executadas', len(set(r[0] for r in runs)))
