#!/usr/bin/env python3
"""Otimizacoes no motor copiado (roda por ultimo no patch_engine.sh). Idempotente: cada troca so acontece se o trecho antigo existir."""
import os, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'port', 'redriver2', 'src_rebuild')

def P(path, old, new, mark):
    p = os.path.join(ROOT, path); s = open(p, encoding='latin-1', newline='').read()
    if mark in s: return
    if s.count(old) != 1: print('patch_perf: trecho nao encontrado (%d) em %s: %s' % (s.count(old), path, mark)); sys.exit(1)
    open(p, 'w', encoding='latin-1', newline='').write(s.replace(old, new))

# ---- motores ja preparados: ate esta versao, a segunda execucao dos patches repetia o pedido de projecao dos predios no RSP
#      (o segundo d2_vp_begin apagava os pedidos dos carros). Remove a copia.
_f = os.path.join(ROOT, 'Game/C/draw.c'); _s = open(_f, encoding='latin-1', newline='').read()
_b = ("#ifdef D2_RSP_PROJ\n\td2_vp_begin();\n#ifndef D2_DIAG_NO_BUILDINGS\n\tif (drawData.other_models_found)\n\t\tD2VpPrepass((CELL_OBJECT**)model_object_ptrs, drawData.other_models_found);\n#endif\n\td2_vp_kick();\n#endif\n")
if '\r\n' in _s: _b = _b.replace('\n', '\r\n')
if 'd2perf-carvp2' in _s and _b in _s: open(_f, 'w', encoding='latin-1', newline='').write(_s.replace(_b, ''))

# ---- marcas de pneu: profundidade primeiro (atras da camera nada e desenhado, igual ao original, sem projetar os 4 pontos) e
#      segmentos inteiros fora da tela nao viram primitiva (as pontas ficam guardadas para o segmento seguinte)
S = 'Game/C/shadow.c'
P(S, "\tconst u_short tyre_clut = gTyreTexture.clutid;\n",
     "\tconst u_short tyre_clut = gTyreTexture.clutid;\n\tu_int lx2 = 0, lx3 = 0;\t/*d2perf-tyre0*/\n"
     "#define D2_TY_NEAR(vx, vy, vz) ((int)(cam.tz >> 12) + ((cam.r31 * (vx) + cam.r32 * (vy) + cam.r33 * (vz)) >> 12) <= 50)\n", 'd2perf-tyre0')
P(S, "\t\t\t\t\t\tconst int vy2 = (short)(-camera_position.vy - tt_p->p3.vy);\n\t\t\t\t\t\td2x_proj(&cam, vx2, vy2, vz2, &sx, &sy, &sz, &h, &a1, &a2, &a3);\n\t\t\t\t\t\tpoly->x2 = (short)sx;\n\t\t\t\t\t\tpoly->y2 = (short)sy;\n\t\t\t\t\t\tz = (int)sz;\n\n\t\t\t\t\t\tconst int vx3 = (short)(tt_p->p4.vx - camera_position.vx);\n\t\t\t\t\t\tconst int vy3 = (short)(-camera_position.vy - tt_p->p4.vy);\n\t\t\t\t\t\tconst int vz3 = (short)(tt_p->p4.vz - camera_position.vz);\n\t\t\t\t\t\td2x_proj(&cam, vx3, vy3, vz3, &sx, &sy, &sz, &h, &a1, &a2, &a3);\n\t\t\t\t\t\tpoly->x3 = (short)sx;\n\t\t\t\t\t\tpoly->y3 = (short)sy;\n\n\t\t\t\t\t\t*(u_int*)&poly->x0 = *(u_int*)&lasttyre->x2;\n\t\t\t\t\t\t*(u_int*)&poly->x1 = *(u_int*)&lasttyre->x3;\n",
     "\t\t\t\t\t\tconst int vy2 = (short)(-camera_position.vy - tt_p->p3.vy);\n\t\t\t\t\t\tif (D2_TY_NEAR(vx2, vy2, vz2)) continue;\t/*d2perf-tyre1*/\n\t\t\t\t\t\td2x_proj(&cam, vx2, vy2, vz2, &sx, &sy, &sz, &h, &a1, &a2, &a3);\n\t\t\t\t\t\tpoly->x2 = (short)sx;\n\t\t\t\t\t\tpoly->y2 = (short)sy;\n\t\t\t\t\t\tz = (int)sz;\n\n\t\t\t\t\t\tconst int vx3 = (short)(tt_p->p4.vx - camera_position.vx);\n\t\t\t\t\t\tconst int vy3 = (short)(-camera_position.vy - tt_p->p4.vy);\n\t\t\t\t\t\tconst int vz3 = (short)(tt_p->p4.vz - camera_position.vz);\n\t\t\t\t\t\td2x_proj(&cam, vx3, vy3, vz3, &sx, &sy, &sz, &h, &a1, &a2, &a3);\n\t\t\t\t\t\tpoly->x3 = (short)sx;\n\t\t\t\t\t\tpoly->y3 = (short)sy;\n\n\t\t\t\t\t\t*(u_int*)&poly->x0 = lx2;\n\t\t\t\t\t\t*(u_int*)&poly->x1 = lx3;\n", 'd2perf-tyre1')
P(S, "\t\t\t\t\t\tconst int vy0 = (short)(-camera_position.vy - tt_p->p1.vy);\n\t\t\t\t\t\td2x_proj(",
     "\t\t\t\t\t\t{\t/*d2perf-tyre2*/\n\t\t\t\t\t\t\tconst int nx = (short)(tt_p->p3.vx - camera_position.vx), ny = (short)(-camera_position.vy - tt_p->p3.vy), nz = (short)(tt_p->p3.vz - camera_position.vz);\n\t\t\t\t\t\t\tif (D2_TY_NEAR(nx, ny, nz)) continue;\n\t\t\t\t\t\t}\n\t\t\t\t\t\tconst int vy0 = (short)(-camera_position.vy - tt_p->p1.vy);\n\t\t\t\t\t\td2x_proj(", 'd2perf-tyre2')
P(S, "\t\t\t\tif (z > 50)\n\t\t\t\t{\n\t\t\t\t\tsetPolyFT4(poly);\n",
     "\t\t\t\tif (z > 50)\n\t\t\t\t{\n\t\t\t\t\tlx2 = *(u_int*)&poly->x2; lx3 = *(u_int*)&poly->x3;\t/*d2perf-tyre3*/\n\t\t\t\t\tif ((poly->x0 < 0 && poly->x1 < 0 && poly->x2 < 0 && poly->x3 < 0) || (poly->x0 > 320 && poly->x1 > 320 && poly->x2 > 320 && poly->x3 > 320) ||\n\t\t\t\t\t\t(poly->y0 < 0 && poly->y1 < 0 && poly->y2 < 0 && poly->y3 < 0) || (poly->y0 > 256 && poly->y1 > 256 && poly->y2 > 256 && poly->y3 > 256))\n\t\t\t\t\t{ lasttyre = poly; last_duff = 0; continue; }\n\t\t\t\t\tsetPolyFT4(poly);\n", 'd2perf-tyre3')
# ---- vertices dos carros projetados no RSP: pedido feito junto com o dos predios (mesmas contas de DrawCar/DrawCarObject; se a camera
#      ou a matriz nao baterem na hora de desenhar, d2_vc_car_begin projeta na CPU como antes)
P('Game/C/cars.c', "// [D] [T] [A]\nvoid DrawCar(CAR_DATA* cp, int view)\n", '''/*d2perf-carvp*/
extern "C" { void d2_vp_add(const void *verts, int n, const void *mtx, const int *tr); void d2_vp_cars_begin(void); }
void D2VpCars(void)
{
	d2_vp_cars_begin();
	if (ActiveCheats.cheat13 != 0) return;
	SetFrustrumMatrix();
	for (CAR_DATA* cp = &car_data[MAX_CARS - 1]; cp >= car_data; cp--)
	{
		if (cp->controlType == CONTROL_TYPE_NONE || !PositionVisible((VECTOR*)cp->hd.where.t)) continue;
		const int dx = ABS(camera_position.vx - cp->hd.where.t[0]), dz = ABS(camera_position.vz - cp->hd.where.t[2]);
		if ((dx < dz ? dz + dx / 2 : dx + dz / 2) >= VIEW_DRAW_DISTANCE) continue;
		VECTOR pos, loc;
		pos.vx = cp->hd.where.t[0]; pos.vz = cp->hd.where.t[2]; pos.vy = -cp->hd.where.t[1];
		if (FrustrumCheck(&pos, 800) == -1) continue;
		pos.vx -= camera_position.vx; pos.vy -= camera_position.vy; pos.vz -= camera_position.vz;
		Apply_Inv_CameraMatrix(&pos);
		const bool hd = pos.vz <= CAR_LOD_SWITCH_DISTANCE || cp->controlType == CONTROL_TYPE_PLAYER;
		MODEL* m = hd ? gCarCleanModelPtr[cp->ap.model] : gCarLowModelPtr[cp->ap.model];
		if (!m) continue;
		MATRIX w;
		MulMatrix0(&inv_camera_matrix, &cp->hd.drawCarMat, &w);
		SVECTOR cog = cp->ap.carCos->cog;
		d2x_rtv_pos(&w, &pos, &cog, &loc);
		d2_vp_add(hd ? gTempCarVertDump[cp->id] : NewLowCarModel[cp->ap.model].vlist, m->num_vertices, &w, (const int*)&loc);
	}
}

// [D] [T] [A]
void DrawCar(CAR_DATA* cp, int view)
''', 'd2perf-carvp')
P('Game/C/draw.c', "	d2_vp_kick();\n#endif\n", "	d2_vp_kick();\n	{ extern void D2VpCars(void); D2VpCars(); }	/*d2perf-carvp2*/\n	d2_vp_kick();\n#endif\n", 'd2perf-carvp2')
# ---- matriz da peca do cenario: matrixtable[] e rotacao pura em Y (4 zeros e um 4096): 12 produtos em vez de 27, mesmo arredondamento
P('Game/C/draw.c', "									MulMatrix0(&inv_camera_matrix, (MATRIX*)&matrixtable[yang], (MATRIX*)cmat);\n",
  '''								{	/*d2perf-roty*/
									const MATRIX* a = &inv_camera_matrix; d2x_SetRotMatrix(a); const MATRIX* b = (const MATRIX*)&matrixtable[yang]; MATRIX* o = (MATRIX*)cmat;
									const int c00 = b->m[0][0], c02 = b->m[0][2], c20 = b->m[2][0], c22 = b->m[2][2];
									for (int k = 0; k < 3; k++)
									{
										const int a0 = a->m[k][0], a1 = a->m[k][1], a2 = a->m[k][2];
										o->m[k][0] = (short)((a0 * c00 + a2 * c20) >> 12); o->m[k][1] = (short)a1; o->m[k][2] = (short)((a0 * c02 + a2 * c22) >> 12);
									}
								}
''', 'd2perf-roty')
# ---- nevoa do modo N64: cor e horizonte de cada quadro, e os pedacos do ceu marcados (d2w_sky, psyx_rdp.cpp). No modo PS1 o ceu nao muda
P('Game/C/sky.c', "\tcalc_sky_brightness(&skycolor);\n\n\tskyOfs.vy", "\tcalc_sky_brightness(&skycolor);\n\n\t{\t/*d2fog0*/\n\t  d2_fog_sky(GameLevel, gTimeOfDay, gWeather, skycolor.r, skycolor.g, skycolor.b, &inv_camera_matrix.m[0][0]); }\n\tskyOfs.vy", 'd2fog0')
P('Game/C/sky.c', "\tshort tpage = skytpage[skytexnum];\n", "\tshort tpage = skytpage[skytexnum] | (d2_zmode ? 0x6000 : 0);\t/*d2fog1*/\n", 'd2fog1')
P('Game/C/sky.c', "// [D] [T]\nvoid PlotSkyPoly(", "extern \"C\" { extern int d2_zmode; void d2_fog_sky(int, int, int, int, int, int, const short*); }\t/*d2fog2*/\n// [D] [T]\nvoid PlotSkyPoly(", 'd2fog2')
# ---- modo N64: a nevoa fecha em d2_fog_far, entao chao e predios param ali (por celula, com meia celula de folga). No modo PS1 nada muda
P('Game/C/draw.c', "                        int limit = 13000;\n", "                        int limit = d2_zmode ? d2_fog_far + 512 : 13000;\t/*d2fog3*/\n", 'd2fog3')
P('Game/C/draw.c', "                            if (ABS(cdx) > D2_DIST_BUILDING || ABS(cdz) > D2_DIST_BUILDING) continue;\n",
  "                            const int bfar = d2_zmode ? d2_fog_far + 1024 : D2_DIST_BUILDING;\t/*d2fog4*/\n                            if (ABS(cdx) > bfar || ABS(cdz) > bfar) continue;\n", 'd2fog4')
P('Game/C/draw.c', "// [D] [T]\nvoid DrawMapPSX(", "extern \"C\" { extern int d2_zmode, d2_fog_far; }\t/*d2fog5*/\n// [D] [T]\nvoid DrawMapPSX(", 'd2fog5')
print('patch_perf ok')
