# gera o hot.ld a partir de uma lista do icsim.  uso: mkld.py BASE BASE.best > hot.ld
import sys
names = [l.rstrip('\n') for l in open(sys.argv[1] + '.names')]
idx = [int(x) for x in open(sys.argv[2]).read().split()]
print('.text : {')
print('  /* ordem achada por tools/icache_layout (simulador do cache de instrucoes sobre um traco do ares-64): %d secoes */' % len(idx))
for i in idx: print('  *(%s)' % names[i])
print('}')
print('.data : {\n  *(.data.d2_dc_anchor)\n}\n.bss : {\n  *(.bss.d2_dc_anchor)\n}')
