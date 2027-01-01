# Gerador de ROM do Driver 2 64 para Windows. Os discos da pessoa entram, a ROM do N64 sai.
from romkit import *
SAIDA = 'Driver 2 64.z64'
SHA = {1: '0e2a9bb0c6f16b21501a4b04d2c251d9fa884bbb', 2: '60906335a3f0501d6e0adb799724a842b187dffb'}
def raiz(p):                                # nomes da pasta principal do disco (.bin com setores de 2352 bytes)
    try:
        if os.path.getsize(p) < 200 << 20 or os.path.getsize(p) % 2352: return None
        with open(p, 'rb') as f:
            def sec(n): f.seek(n * 2352 + 24); return f.read(2048)
            v = sec(16)
            if v[1:6] != b'CD001': return None
            lba, n = int.from_bytes(v[158:162], 'little'), int.from_bytes(v[166:170], 'little'); d = b''.join(sec(lba + i) for i in range(min(8, (n + 2047) // 2048))); o, r = 0, set()
            while o < len(d) and d[o]: r.add(d[o + 33:o + 33 + d[o + 32]].decode('latin1').split(';')[0].upper()); o += d[o]
            return r
    except OSError: return None
def discos():
    ach = {}; outro = ''
    def ve(p):
        nonlocal outro
        r = raiz(p)
        if not r: return
        n = 1 if 'SLUS_011.61' in r else 2 if 'SLUS_013.18' in r else 0
        if n: ach.setdefault(n, p)
        elif 'DRIVER2' in r: outro = p
    ext = ('.bin', '.img', '.iso')
    for p in arquivos(lambda p: p.lower().endswith(ext)):
        ve(p)
        if len(ach) == 2: break
    if 1 not in ach:
        print('Driver 2 disc 1 was not found in this folder. Pick its .bin file in the window that opened.')
        p = janela('Driver 2 (USA) - disc 1', '*.bin;*.img;*.cue')
        if p.lower().endswith('.cue'):
            for q in arquivos(lambda x: x.lower().endswith(ext), os.path.dirname(p), 1): ve(q)
        elif p: ve(p); [ve(q) for q in arquivos(lambda x: x.lower().endswith(ext), os.path.dirname(p), 1) if 2 not in ach]
    if 1 not in ach: raise Erro(('The disc you have is another version of Driver 2; the American one is needed.\n' if outro else '') + 'Put the .bin and .cue files of YOUR American Driver 2 discs (SLUS-01161 and SLUS-01318)\nin the same folder as BUILD ROM.bat and try again. If they are in a .zip, .7z or .chd, extract them first.')
    for n in sorted(ach):
        sys.stdout.write('Checking disc %d... ' % n); sys.stdout.flush(); print('ok' if sha1(ach[n]) == SHA[n] else 'not the dump this was tested with, but it will be tried.')
    if 2 not in ach: print('Disc 2 not found: the ROM will have 19 of the 33 videos.')
    return ach
def tem_audio(p):                           # no lugar do ffprobe: ha setor de audio no filme?
    with open(p, 'rb') as f:
        for _ in range(400):
            s = f.read(2352)
            if len(s) < 2352: return False
            if s[18] & 4: return True
    return False
def chama(cmd, **k):                        # os scripts do projeto pedem ffmpeg, ffprobe e audioconv64 pelo nome
    k.pop('cwd', None); cmd = [str(c).replace('\\', '/') if str(c).startswith('bin') else str(c) for c in cmd]   # o audioconv64 so entende /
    if cmd[0] == 'ffprobe': return subprocess.CompletedProcess(cmd, 0, b'0\n' if tem_audio(cmd[-1]) else b'', b'')
    if cmd[0] == 'ffmpeg': cmd[0] = ferramenta('ffmpeg')
    return comum(cmd, **{**k, 'stdout': subprocess.PIPE, 'stderr': subprocess.PIPE, 'capture_output': False} if not k.get('capture_output') else k)
def script(nome, *args):
    velho = sys.argv; sys.argv = [nome, *args]; p = os.path.join(AQUI, nome); g = {'__name__': '__main__', '__file__': p}
    try: exec(compile(le(p), nome, 'exec'), g)
    except SystemExit as e:
        if e.code not in (None, 0): raise Erro('%s: %s' % (nome, e.code))
    finally: sys.argv = velho
    return g
def faz():
    global comum
    cd = discos(); print('\nYou can leave it working: the videos take a while.\n')
    comum = subprocess.run; subprocess.run = chama; os.environ['AUDIOCONV64'] = ferramenta('audioconv64'); fs = W + '/fs'; d2 = fs + '/DRIVER2'
    sys.stdout = open(W + '/log2.txt', 'w', encoding='utf8', errors='replace')
    try:
        with Etapa(1, 6, 'Reading the disc'): g = script('extract_cd.py', '--cd1', cd[1], '--out', fs, '--cities', 'CHICAGO,HAVANA,VEGAS,RIO', '--lang-from', 'bin/assets/ltxt')
        lista = {1: g['files']}
        if 2 in cd: g['f'] = open(cd[2], 'rb'); g['SS'], g['OFF'] = 2352, 24; lista[2] = g['scan_index']()
        with Etapa(2, 6, 'Sound effects and instruments', SONS): script('convert_sfx_wav64.py', '--blk', d2 + '/SOUND/VOICES2.BLK', '--out', fs + '/SFX64'); script('convert_music_wav64.py', '--bin', d2 + '/SOUND/MUSIC.BIN', '--out', fs + '/MUS64')
        import convert_xa_wav64 as xa, convert_fmv_n64 as fmv
        def voz(b):
            with open(cd[1], 'rb') as f: xa.convert_xa(f, 2352, [b], fs)
        with Etapa(3, 6, 'Voices', VOZES): todos(voz, [b for b in lista[1] if xa.BANK.fullmatch(b[0])])
        filmes = {}
        for n in sorted(lista):
            for q in lista[n]:
                m = fmv.MOVIE.fullmatch(q[0])
                if m: filmes.setdefault(int(m[1]), (n, q))
        def filme(x):
            n, q = x
            with open(cd[n], 'rb') as f: fmv.convert_fmv(f, 2352, [q], fs, None)
        with Etapa(4, 6, 'Videos (the longest step)', 3 * len(filmes)): todos(filme, sorted(filmes.values(), key=lambda x: -x[1][2]))
        with Etapa(5, 6, 'Languages, cities and missions'): script('build_lang.py', d2); script('pack_levels.py', d2, d2 + '/LEVPACK.BIN', '--remove')
    except subprocess.CalledProcessError as e: raise Erro('One step of the conversion failed: %s (code %d)\n%s' % (os.path.basename(e.cmd[0]), e.returncode, (e.stderr or b'')[-400:].decode('utf8', 'replace') if isinstance(e.stderr, bytes) else ''))
    finally: sys.stdout.close(); sys.stdout = sys.__stdout__; subprocess.run = comum
    with Etapa(6, 6, 'Building the ROM', 3): monta('d2_n64', SAIDA, 'DRIVER 2 N64', ['--controller1', 'n64,pak=controller'], 'N')
SONS, VOZES = 539, 64
if __name__ == '__main__': principal('Driver 2', SAIDA, 2, faz, 'It needs the Expansion Pak. Saves go to the Controller Pak.')
