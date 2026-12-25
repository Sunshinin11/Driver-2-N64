#!/usr/bin/env python3
"""Textos PT-BR e ingles para qualquer disco (assets/lang): python3 tools/build_lang.py <estagio do DragonFS>/DRIVER2

Grava LANG/{BR,EN}_MSG.BIN (mensagens das missoes), LANG/{BR,EN}_FE.BIN (menus), LANG/BR_*.LTXT (textos do motor) e desenha nas duas
fontes do disco as letras que faltam ao portugues. Se o disco tiver outra estrutura, a parte diferente fica com o texto do proprio disco."""
import os, struct, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'lang')
D = sys.argv[1]; L = os.path.join(D, 'LANG'); os.makedirs(L, exist_ok=True)

def save(path, data):       # o estagio usa links para filesystem_d2: troca o arquivo, nunca escreve por cima
    if os.path.exists(path): os.remove(path)
    with open(path, 'wb') as f: f.write(data)
def load(path):
    with open(path, 'rb') as f: return f.read()

for n in ('GAME', 'MISSION'): save(os.path.join(L, 'BR_%s.LTXT' % n), load(os.path.join(ROOT, 'BR_%s.LTXT' % n)))

# ---- mensagens das missoes: indice (512 x offset/4, tamanho), depois por missao: quantidade, (posicao no disco, posicao no bloco), textos
T, M = {}, []
for l in open(os.path.join(ROOT, 'missions.txt'), encoding='utf8'):
    l = l.rstrip('\n')
    if l.startswith('T '): k, a, b = l[2:].split('|'); T[int(k)] = (a, b)
    elif l.startswith('M '): p = l.split(' '); M.append((int(p[1]), tuple(map(int, p[2].split(','))), [tuple(map(int, e.split('='))) for e in p[3:]]))
blk = load(os.path.join(D, 'MISSIONS', 'MISSIONS.BLK')); ok = 0
def signature(i):
    v = struct.unpack_from('<I', blk, i * 4)[0]; off, size = v & 0x7ffff, v >> 19
    if not v or off + size > len(blk): return None
    hs = struct.unpack_from('<i', blk, off + 4)[0]
    if hs < 72 or hs > 256: return None
    t = struct.unpack_from('<18i', blk, off + hs - 72)
    return (t[0], t[1], t[2], t[5], t[16], t[17])
good = [m for m in M if signature(m[0]) == m[1]]
for lang, code in enumerate(('BR', 'EN')):
    idx = bytearray(512 * 4); body = b''
    for i, sig, ent in good:
        n = len(ent); tab = b''; txt = b''; pos = {}
        for o, k in ent:
            if k not in pos: pos[k] = 2 + 4 * n + len(txt); txt += T[k][lang].encode('latin1') + b'\0'
            tab += struct.pack('>HH', o, pos[k])
        b = struct.pack('>H', n) + tab + txt
        if len(b) > 1536: sys.exit('build_lang: missao %d passa do buffer (%d bytes)' % (i, len(b)))
        b += b'\0' * (-len(b) % 4)
        struct.pack_into('>HH', idx, i * 4, (2048 + len(body)) // 4, len(b)); body += b
    save(os.path.join(L, code + '_MSG.BIN'), bytes(idx) + body)

# ---- menus: 39 telas x 8 botoes x 32 bytes; vazio = texto do disco
S = {}
for l in open(os.path.join(ROOT, 'menus.txt'), encoding='utf8'):
    if l[0] != '#': k, a, b = l.rstrip('\n').split('|'); s, j = map(int, k.split()); S[s, j] = (a, b)
scr = load(os.path.join(D, 'DATA', 'SCRS.BIN')); count = {}; p = 20
for s in range(scr[16]): count[s] = scr[p]; p += 2 + 60 * scr[p]
fe = scr[16] == 39
for lang, code in enumerate(('BR', 'EN')):
    b = bytearray(39 * 8 * 32)
    for (s, j), t in S.items():
        if fe and count[s] == sum(1 for q in S if q[0] == s): e = t[lang].encode('latin1'); b[(s * 8 + j) * 32:(s * 8 + j) * 32 + len(e)] = e
    save(os.path.join(L, code + '_FE.BIN'), bytes(b))

# ---- fontes: 4 bits por ponto, ponto par no meio byte baixo
class Img:
    def __init__(s, data, off, w): s.d, s.o, s.w = data, off, w
    def get(s, x, y): v = s.d[s.o + y * s.w // 2 + x // 2]; return v >> 4 if x & 1 else v & 15
    def put(s, x, y, c):
        i = s.o + y * s.w // 2 + x // 2; s.d[i] = (s.d[i] & 15) | c << 4 if x & 1 else (s.d[i] & 0xF0) | c

# menus (GFX.RAW, pagina de 256x256 em 0x30000; FEFONT.BNK = quantidade + 256 x (u, v, w, h)): espaco livre na ultima linha
gfx = bytearray(load(os.path.join(D, 'DATA', 'GFX.RAW'))); fnt = bytearray(load(os.path.join(D, 'DATA', 'FEFONT.BNK'))); im = Img(gfx, 0x30000, 256)
ch = lambda c: struct.unpack_from('4B', fnt, 4 + 4 * c)
bg = im.get(255, 215); x = max([u + w for u, v, w, h in map(ch, range(256)) if w and v == 216] or [0]) + 2; ink = 14; sh = 1
TIL = ['.##...#.', '#######.', '#.####..']; CIRC = ['...##...', '..####..', '.##..##.']
for code, base, mark in ((0xE3, 'a', TIL), (0xF5, 'o', TIL), (0xF4, 'o', CIRC)):
    u, v, w, h = ch(ord(base)); W = max(w, 14)
    if x + W > 256 or any(im.get(x + i, 216 + j) != bg for i in range(W) for j in range(h)): print('build_lang: sem espaco na fonte dos menus para', chr(code)); continue
    for j in range(h):
        for i in range(w): im.put(x + i, 216 + j, im.get(u + i, v + j))
    top = next(j for j in range(h) if any(im.get(u + i, v + j) == ink for i in range(w))) - 5
    for pas, dx, dy, c in ((0, 1, 1, sh), (1, 0, 0, ink)):
        for j, r in enumerate(mark):
            for i, q in enumerate(r):
                if q == '#': im.put(x + (w - 8) // 2 + i + dx, 216 + top + j + dy, c)
    struct.pack_into('4B', fnt, 4 + 4 * code, x, 216, w, h); x += W + 2
save(os.path.join(D, 'DATA', 'GFX.RAW'), gfx); save(os.path.join(D, 'DATA', 'FEFONT.BNK'), fnt)

# jogo (FONT2.FNT: quantidade, 8 bytes por letra, 256 indices, paleta, 256x46): a e o com trema nao existem em PT nem EN e cedem o lugar
f2 = bytearray(load(os.path.join(D, 'GFX', 'FONT2.FNT'))); n = struct.unpack_from('<I', f2)[0]; asc = 4 + 8 * n; im = Img(f2, asc + 256 + 32, 256)
gl = lambda i: struct.unpack_from('<BBbbBB', f2, 4 + 8 * i)
for code, base, cell in ((0xE3, 'a', 0xE4), (0xF5, 'o', 0xF6)):
    a, c = f2[asc + ord(base)], f2[asc + cell]
    if a == 255 or c == 255: print('build_lang: fonte do jogo sem', chr(code)); continue
    if f2[asc + code] != 255: continue
    u, v, ox, oy, w, h = gl(a); cu, cv, cox, coy, cw, chh = gl(c); up = min(3, chh - h)
    if cw < w or up < 2: print('build_lang: letra pequena demais na fonte do jogo', chr(code), (w, h), (cw, chh)); continue
    px = [im.get(u + i, v + j) for j in range(h) for i in range(w)]; ink = max(set(q for q in px if q), key=px.count)
    for j in range(chh):
        for i in range(cw): im.put(cu + i, cv + j, 0)
    for j in range(h):
        for i in range(w): im.put(cu + i, cv + j + up, px[j * w + i])
    for j, r in enumerate(('.##..#', '#..##.')):
        for i, q in enumerate(r):
            if q == '#' and i < w: im.put(cu + 1 + i, cv + j, ink)
    struct.pack_into('<BBbbBB', f2, 4 + 8 * c, cu, cv, ox, oy - up, w, h + up); f2[asc + code] = c
save(os.path.join(D, 'GFX', 'FONT2.FNT'), f2)
print('build_lang: %d de %d missoes, menus %s' % (len(good), len(M), 'ok' if fe else 'do disco'))
