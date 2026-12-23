#!/usr/bin/env python3
"""Prova de camada de PS1: cruza o ELF (nm) com perfis por funcao do ares-64 (ares-test prof.js / idleprof.js).
Para cada arquivo do PsyCross que ainda compila, diz quantas funcoes entraram no ELF e quantas EXECUTARAM nas janelas de perfil.
Uso: audit_ps1_layer.py d2_n64.elf perfil1.json [perfil2.json ...]   (N64_INST/bin no PATH para o nm)"""
import json, re, subprocess, sys
elf, profs = sys.argv[1], sys.argv[2:]
base = 'port/redriver2/src_rebuild/PsyCross/src/psx/'
nm = subprocess.run(['mips64-elf-nm', '-C', elf], capture_output=True, text=True).stdout
funcs = set()
for l in nm.splitlines():
    p = l.split(None, 2)
    if len(p) == 3 and p[1] in 'TtWw': funcs.add(re.sub(r'\(.*', '', p[2]).strip())
calls = {}
for f in profs:
    for r in json.load(open(f)):
        n = re.sub(r'\(.*', '', r['name']).strip(); calls[n] = calls.get(n, 0) + r['calls']
for fn in ['ABS.C', 'LIBGTE.C', 'LIBAPI.C', 'LIBGPU.C', 'LIBSN.C', 'LIBMCRD.C', 'LIBSPU.C']:
    src = open(base + fn, errors='ignore').read()
    src = re.sub(r'/\*.*?\*/', '', src, flags=re.S)   # trechos comentados (ex.: open/close do LIBAPI) nao contam
    names = set(re.findall(r'^[A-Za-z_][A-Za-z0-9_\* ]*?[\s\*]([A-Za-z_][A-Za-z0-9_]*)\(', src, re.M)) - {'if', 'while', 'for', 'switch', 'return', 'sizeof'}
    inelf = sorted(n for n in names if n in funcs)
    live = sorted(n for n in inelf if calls.get(n, 0) > 0)
    print('%-10s definidas %3d | no ELF %3d | executaram %3d | %s' % (fn, len(names), len(inelf), len(live), ', '.join(live)))
