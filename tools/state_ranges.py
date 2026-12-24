#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Faixas de memoria do estado do jogo (as variaveis estaticas de Game/C: .data/.bss/.sdata/.sbss, menos g_allocatedMem) lidas do .map do
ligador, para a verificacao de estado das ROMs de medicao (-DD2_STATE_HASH). Grava triplas big-endian (inicio, tamanho, arquivo) e os nomes em SAIDA.txt.

    python3 tools/state_ranges.py build_d2/d2_n64.map SAIDA.bin"""
import re
import struct
import sys

mapfile, out = sys.argv[1], sys.argv[2]
lines = open(mapfile, encoding="latin-1").read().splitlines()
# Motor de som (a posicao da musica, a fila de falas, os canais) e as variaveis de som guardadas nos arquivos da logica:
# seguem o tempo real do audio (quando uma voz termina), nao a logica, e divergem entre dois builds de velocidades diferentes
SOM = ("/gamesnd.o", "/sound.o", "/mc_snd.o", "/xmplay.o")
# Campos de som dentro de PLAYER (116 bytes; deslocamentos medidos compilando offsetof com o mesmo compilador e opcoes
# do jogo): car_is_sounding (byte 75, palavra 72-75) e snd_cam_ang, skidding, wheelnoise, horn, car_sound_timer (88-103)
PLAYER_SIZE, PLAYER_SOM = 116, ((72, 76), (88, 104))
RELOGIO = ("_ZL7d2_ovTr", "_ZL8d2_ovMat", "gRandomChase", "gChaseNumber", "gLastChase", "horncarflag", "hornchanflag", "lastStepVbl", "FilterFrameTimevE5frame", ".vblcounter", ".aa", "song_pt", ".bss.channels", ".texture_pages", ".texture_cluts", ".tpageloaded")
ranges = []
pending = None
for line in lines:
    m = re.match(r"^ (\.(?:s?data|s?bss)(?:\.\S+)?)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)", line)
    if not m and pending:
        m2 = re.match(r"^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)", line)
        if m2:
            m = (pending, m2.group(1), m2.group(2), m2.group(3))
        pending = None
    elif not m:
        m3 = re.match(r"^ (\.(?:s?data|s?bss)(?:\.\S+)?)\s*$", line)
        pending = m3.group(1) if m3 else None
        continue
    if m:
        if not isinstance(m, tuple):
            m = (m.group(1), m.group(2), m.group(3), m.group(4))
        name, addr, size, obj = m[0], int(m[1], 16), int(m[2], 16), m[3]
        # (g_allocatedMem, o "malloc" de nivel do PS1 com 1,25 MB de dados do mapa, fica de fora: com ele o hash custava
        #  ~190 ms por passo e a rota nao chegava ao fim; uma divergencia de logica aparece em poucos passos em car_data,
        #  player e o resto do estado)
        # (e o que anda pelo vblank/tempo, nao pela logica: os contadores do ritmo de quadro e do som, a posicao da musica
        #  (song_pt), os canais de efeito sonoro (channels), o tocador XM e as tabelas de paginas de textura carregadas
        #  (dependem de quando o carregamento assincrono do cenario termina); medido, sao as unicas variaveis que divergem
        #  entre dois builds com o mesmo codigo e layouts diferentes)
        if any(name.endswith(t) for t in RELOGIO) or any(obj.endswith(o) for o in SOM):
            continue  # (o motor de som anda pelo tempo do audio, nao pela logica)
        if size and "/Game/C/" in obj and addr >= 0x80000000 and not name.endswith("g_allocatedMem"):
            o = obj.rsplit("/", 1)[-1]
            if name.endswith(".player"):
                assert size % PLAYER_SIZE == 0, "PLAYER mudou de tamanho: refazer os deslocamentos dos campos de som"
                for i in range(size // PLAYER_SIZE):
                    base, at = addr + i * PLAYER_SIZE, 0
                    for a0, a1 in PLAYER_SOM:
                        ranges.append((base + at, a0 - at, "%s[%d]+%d" % (name, i, at), o))
                        at = a1
                    ranges.append((base + at, PLAYER_SIZE - at, "%s[%d]+%d" % (name, i, at), o))
                continue
            ranges.append((addr, size, name, o))
ranges.sort()
# (uma faixa por variavel, na ordem dos enderecos; os nomes vao para SAIDA.txt, para achar qual variavel divergiu)
objs = sorted(set(r[3] for r in ranges))
merged = [(a, n, objs.index(o)) for a, n, _, o in ranges]
with open(out.rsplit(".", 1)[0] + ".txt", "w") as f:
    for i, (a, n, name, o) in enumerate(ranges):
        f.write("%d %08x %d %s %d %s\n" % (i, a, n, name, objs.index(o), o))
with open(out, "wb") as f:
    for a, n, o in merged:
        f.write(struct.pack(">III", a, n, o))
print("estado do jogo: %d faixas, %d KB" % (len(merged), sum(n for _, n, _ in merged) // 1024), file=sys.stderr)
