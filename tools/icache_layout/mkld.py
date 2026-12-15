# gera o hot.ld a partir de uma lista do icsim.  uso: mkld.py BASE BASE.best tools/icache_layout/data_sections.ld > hot.ld
import sys
names = [l.rstrip('\n') for l in open(sys.argv[1] + '.names')]
idx = [int(x) for x in open(sys.argv[2]).read().split()]
print('.text : {')
print('  /* ordem achada por tools/icache_layout (simulador do cache de instrucoes sobre um traco do ares-64): %d secoes */' % len(idx))
for i in idx: print('  *(%s)' % names[i])
print('}')
# dados (fora do escopo do simulador, mas parte do mesmo arquivo de ordem): ancoras do cache de dados e posicoes fixas medidas
DATA = open(sys.argv[3]).read() if len(sys.argv) > 3 else ''
print(DATA, end='')
