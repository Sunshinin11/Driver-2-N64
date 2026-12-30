#!/usr/bin/env python3
"""Mapa em tela cheia (Start > Mostrar mapa) no motor copiado. Roda no fim do patch_engine.sh. Idempotente.

No PS1 o mapa e desenhado direto na tela (DrawPrim), por cima do quadro que ja estava pronto. Aqui essas chamadas entram no quadro novo antes da
lista de desenho da cidade, e a cidade cobria o mapa inteiro. Com o mapa aberto a lista da cidade nao vai para a tela e o fundo fica preto, como no PS1."""
import os, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'port', 'redriver2', 'src_rebuild')

def P(path, old, new, mark):
    p = os.path.join(ROOT, path); s = open(p, encoding='latin-1', newline='').read()
    crlf = '\r\n' in s
    if mark in s: return
    if crlf: s = s.replace('\r\n', '\n')
    if s.count(old) != 1: print('patch_map: trecho nao encontrado (%d) em %s: %s' % (s.count(old), path, mark)); sys.exit(1)
    s = s.replace(old, new)
    open(p, 'w', encoding='latin-1', newline='').write(s.replace('\n', '\r\n') if crlf else s)

P('Game/C/system.c', "void SwapDrawBuffers(void)\n{\n\tDrawSync(0);\n\n\tPutDispEnv(&current->disp);\n\tPutDrawEnv(&current->draw);\n\tDrawOTag((u_long*)(current->ot + OTSIZE-1));\n",
  "extern int gShowMap;	/*d2map0*/\nvoid SwapDrawBuffers(void)\n{\n\tDrawSync(0);\n\n\tPutDispEnv(&current->disp);\n\tPutDrawEnv(&current->draw);\n\tif (!gShowMap)\t// o mapa ja esta no quadro; a cidade o cobriria\n\t\tDrawOTag((u_long*)(current->ot + OTSIZE-1));\n", 'd2map0')
F = 'Game/C/overmap.c'
P(F, "\ttw = tile_size - 1;\n\tth = tile_size - 1;\n\n#ifndef PSX\n\t/* It will look funny when enabled\n",
  "\ttw = tile_size - 1;\n\tth = tile_size - 1;\n\n\tpolys = (TILE*)current->primptr;	/*d2map1*/	// fundo preto\n\tsetTile(polys);\n\tpolys->r0 = polys->g0 = polys->b0 = 0;\n\tpolys->x0 = 0; polys->y0 = 0; polys->w = 320; polys->h = 256;\n\tDrawPrim(polys);\n\n#ifndef PSX\n\t/* It will look funny when enabled\n", 'd2map1')
# pedacos que sobram quando a ultima coluna do mapa esta fora da tela: ficavam sem desenhar
P(F, "\t\t\tntiles++;\n#endif\n\t\t}\n\t}\n\n\ttarget.vx = 160;\n",
  "\t\t\tntiles++;\n#endif\n\t\t}\n\t}\n\n\tif (prevback)	/*d2map2*/\n\t\twhile (prevback <= back)\n\t\t\tDrawPrim(prevback++);\n\td2_gpu_wait();\n\n\ttarget.vx = 160;\n", 'd2map2')
# cada leva usa os mesmos 16 pedacos de textura: o RDP tem de terminar uma leva antes de a proxima ser carregada (no PS1 e o DrawSync)
P(F, "\t\t\t\t\tDrawPrim(prevback++);\n\n\t\t\t\tDrawSync(0);\n\t\t\t}\n\t\t\tntiles++;\n",
  "\t\t\t\t\tDrawPrim(prevback++);\n\n\t\t\t\td2_gpu_wait();\t/*d2map3*/\n\t\t\t}\n\t\t\tntiles++;\n", 'd2map3')
P(F, "void DrawFullscreenMap(void)\n{\n", "extern \"C\" void d2_gpu_wait(void);\t/*d2map4*/\nvoid DrawFullscreenMap(void)\n{\n", 'd2map4')
# som: cada pedaco custa descompactacao; sem alimentar o mixer aqui o audio falha (chiado) com o mapa aberto
P(F, "\t\t\tLoadMapTile(ntiles & 15, x, y);\n\n\t\t\tback = (POLY_FT4 *)current->primptr;\n",
  "\t\t\tLoadMapTile(ntiles & 15, x, y);\n\t\t\td2_audio_mix();\t/*d2map5*/\n\n\t\t\tback = (POLY_FT4 *)current->primptr;\n", 'd2map5')
P(F, "extern \"C\" void d2_gpu_wait(void);\t/*d2map4*/\n", "extern \"C\" void d2_gpu_wait(void);\t/*d2map4*/\nextern \"C\" void d2_audio_mix(void);\t/*d2map6*/\n", 'd2map6')
# com o mapa aberto (jogo pausado) a cidade nao aparece: nao gastar o quadro montando ela
P('Game/C/main.c', "\tCurrentPlayerView = view;\n\tInitCamera(&player[view]);\n",
  "\tCurrentPlayerView = view;\n\tInitCamera(&player[view]);\n\n\textern int gShowMap;\t/*d2map7*/\n\tif (gShowMap)\n\t{\n\t\tif (gLoadedOverlay)\n\t\t\tDisplayOverlays();\n\t\treturn;\n\t}\n", 'd2map7')
print('patch_map ok')
