/* Matematica nativa de transformacao (substitui o uso do GTE nos calculos de fisica/colisao/camera).
 * Sem registradores virtuais: a matriz e o vetor entram por parametro e o resultado sai por parametro.
 * Semantica identica ao GTE (sf=1): resultado = (soma 64 bits) >> 12, aritmetico. */
#ifndef D2_XFORM_H
#define D2_XFORM_H

/* saida = (M * v) >> 12 + T   (equivale a: SetRotMatrix; SetTransMatrix; ldv0; rtv0tr; stlvnl) */
static inline void d2x_rtv_tr(const MATRIX *M, const SVECTOR *v, VECTOR *o)
{
	const long long vx = v->vx, vy = v->vy, vz = v->vz;
	o->vx = (int)((((long long)M->t[0] << 12) + M->m[0][0] * vx + M->m[0][1] * vy + M->m[0][2] * vz) >> 12);
	o->vy = (int)((((long long)M->t[1] << 12) + M->m[1][0] * vx + M->m[1][1] * vy + M->m[1][2] * vz) >> 12);
	o->vz = (int)((((long long)M->t[2] << 12) + M->m[2][0] * vx + M->m[2][1] * vy + M->m[2][2] * vz) >> 12);
}

/* idem, saida em array de 3 inteiros (LONGVECTOR/pointPos/basePos) */
static inline void d2x_rtv_tr3(const MATRIX *M, const SVECTOR *v, int *o)
{
	VECTOR r;
	d2x_rtv_tr(M, v, &r);
	o[0] = r.vx; o[1] = r.vy; o[2] = r.vz;
}

static inline short d2x_sat16(long long x) { return x > 32767 ? 32767 : (x < -32768 ? -32768 : (short)x); }

/* saida = sat16((M * v) >> 12), sem translacao   (equivale a: ldsv; rtir; stsv) */
static inline void d2x_rt_sv(const MATRIX *M, const SVECTOR *v, SVECTOR *o)
{
	const long long vx = v->vx, vy = v->vy, vz = v->vz;
	o->vx = d2x_sat16((M->m[0][0] * vx + M->m[0][1] * vy + M->m[0][2] * vz) >> 12);
	o->vy = d2x_sat16((M->m[1][0] * vx + M->m[1][1] * vy + M->m[1][2] * vz) >> 12);
	o->vz = d2x_sat16((M->m[2][0] * vx + M->m[2][1] * vy + M->m[2][2] * vz) >> 12);
}

/* m2 = m0 * m1 (PsyQ MulMatrix0): cada coluna de m1 passa pela matriz m0, soma de 64 bits >> 12, saturada em 16 bits.
 * Aceita m2 == m0 ou m2 == m1. Deixa o estado do modelo de operacoes como a sequencia SetRotMatrix(m0), LDV0/RTV0/STSV por coluna deixava.
 * (so escalares: vetores locais ganham preenchimento de padrao da libdragon nos arquivos que nao sao quentes) */
#define D2X_MM_MAC(a0, a1, a2, b0, b1, b2) ((int)((((long long)((a0) * (b0))) + (a1) * (b1) + (a2) * (b2)) >> 12))
#define D2X_MM_SAT(v) ((short)((v) < -0x8000 ? -0x8000 : (v) > 0x7fff ? 0x7fff : (v)))
static inline void d2x_mulmat0(const MATRIX *m0, const MATRIX *m1, MATRIX *m2)
{
	d2x_SetRotMatrix(m0);
	const int a00 = m0->m[0][0], a01 = m0->m[0][1], a02 = m0->m[0][2];
	const int a10 = m0->m[1][0], a11 = m0->m[1][1], a12 = m0->m[1][2];
	const int a20 = m0->m[2][0], a21 = m0->m[2][1], a22 = m0->m[2][2];
	const int b00 = m1->m[0][0], b01 = m1->m[0][1], b02 = m1->m[0][2];
	const int b10 = m1->m[1][0], b11 = m1->m[1][1], b12 = m1->m[1][2];
	const int b20 = m1->m[2][0], b21 = m1->m[2][1], b22 = m1->m[2][2];
	const int c00 = D2X_MM_MAC(a00, a01, a02, b00, b10, b20), c10 = D2X_MM_MAC(a10, a11, a12, b00, b10, b20), c20 = D2X_MM_MAC(a20, a21, a22, b00, b10, b20);
	const int c01 = D2X_MM_MAC(a00, a01, a02, b01, b11, b21), c11 = D2X_MM_MAC(a10, a11, a12, b01, b11, b21), c21 = D2X_MM_MAC(a20, a21, a22, b01, b11, b21);
	const int c02 = D2X_MM_MAC(a00, a01, a02, b02, b12, b22), c12 = D2X_MM_MAC(a10, a11, a12, b02, b12, b22), c22 = D2X_MM_MAC(a20, a21, a22, b02, b12, b22);
	d2xf.v[0][0] = (short)b02; d2xf.v[0][1] = (short)b12; d2xf.v[0][2] = (short)b22;
	d2xf.mac[1] = c02; d2xf.mac[2] = c12; d2xf.mac[3] = c22;
	d2xf.ir[1] = D2X_MM_SAT(c02); d2xf.ir[2] = D2X_MM_SAT(c12); d2xf.ir[3] = D2X_MM_SAT(c22);
	m2->m[0][0] = D2X_MM_SAT(c00); m2->m[0][1] = D2X_MM_SAT(c01); m2->m[0][2] = D2X_MM_SAT(c02);
	m2->m[1][0] = D2X_MM_SAT(c10); m2->m[1][1] = D2X_MM_SAT(c11); m2->m[1][2] = D2X_MM_SAT(c12);
	m2->m[2][0] = D2X_MM_SAT(c20); m2->m[2][1] = D2X_MM_SAT(c21); m2->m[2][2] = D2X_MM_SAT(c22);
}

/* saida = (matriz de luz x v) >> 12 sem saturar (LDSV; LLIR; STLVNL). Deixa V/IR/MAC como a sequencia do modelo deixava. */
static inline void d2x_ll_sv(const SVECTOR *v, int *o)
{
	const int x = v->vx, y = v->vy, z = v->vz;
	const int l00 = d2xf.light[0][0], l01 = d2xf.light[0][1], l02 = d2xf.light[0][2];
	const int l10 = d2xf.light[1][0], l11 = d2xf.light[1][1], l12 = d2xf.light[1][2];
	const int l20 = d2xf.light[2][0], l21 = d2xf.light[2][1], l22 = d2xf.light[2][2];
	const int a1 = (int)((((long long)(l00 * x)) + l01 * y + l02 * z) >> 12);
	const int a2 = (int)((((long long)(l10 * x)) + l11 * y + l12 * z) >> 12);
	const int a3 = (int)((((long long)(l20 * x)) + l21 * y + l22 * z) >> 12);
	d2xf.mac[1] = a1; d2xf.mac[2] = a2; d2xf.mac[3] = a3;
	d2xf.ir[1] = D2X_MM_SAT(a1); d2xf.ir[2] = D2X_MM_SAT(a2); d2xf.ir[3] = D2X_MM_SAT(a3);
	o[0] = a1; o[1] = a2; o[2] = a3;
}

/* Projecao direta de um vertice com a camera atual (D2XCam lida uma vez por funcao com d2x_cam): sx/sy de tela (-1024..1023) e sz
 * (0..65535), a mesma conta e a mesma divisao do RTPS, sem escrever nada no modelo de registradores. */
/* camera local de uma funcao: rotacao e translacao proprias (ofx/ofy/h do estado de geometria), sem carregar nada em d2xf */
static inline void d2x_cam_mv(D2XCam *c, const MATRIX *m, const VECTOR *t)
{
	d2x_cam(c);
	c->r11 = m->m[0][0]; c->r12 = m->m[0][1]; c->r13 = m->m[0][2];
	c->r21 = m->m[1][0]; c->r22 = m->m[1][1]; c->r23 = m->m[1][2];
	c->r31 = m->m[2][0]; c->r32 = m->m[2][1]; c->r33 = m->m[2][2];
	c->tx = (long long)t->vx << 12; c->ty = (long long)t->vy << 12; c->tz = (long long)t->vz << 12;
}
/* camera explicita dos desenhos de predios/chao/modelos: o site que monta a camera aponta d2_drawcam para uma D2XCam local enquanto o
 * desenho dura (nullptr = ainda le o estado antigo d2xf). */
#ifdef __cplusplus
extern "C" { extern const D2XCam *d2_drawcam; }
#else
extern const D2XCam *d2_drawcam;
#endif
static inline void d2x_cam_set_rot(D2XCam *c, const void *m)
{
	const short *s = (const short *)m;
	c->r11 = s[0]; c->r12 = s[1]; c->r13 = s[2]; c->r21 = s[3]; c->r22 = s[4]; c->r23 = s[5]; c->r31 = s[6]; c->r32 = s[7]; c->r33 = s[8];
}
static inline void d2x_cam_set_tr(D2XCam *c, const VECTOR *t) { c->tx = (long long)t->vx << 12; c->ty = (long long)t->vy << 12; c->tz = (long long)t->vz << 12; }
static inline void d2x_cam_rt(D2XCam *c, const void *m, const int *t)
{
	d2x_cam_set_rot(c, m);
	c->tx = (long long)t[0] << 12; c->ty = (long long)t[1] << 12; c->tz = (long long)t[2] << 12;
	c->ofx = d2xvp.ofx; c->ofy = d2xvp.ofy; c->h = d2xvp.h;
}
/* camera local so com o viewport (H, offset de tela): a rotacao e a translacao entram depois (Apply_InvCamera, RenderModel etc.) */
static inline void d2x_cam_vp(D2XCam *c)
{
	c->r11 = c->r12 = c->r13 = c->r21 = c->r22 = c->r23 = c->r31 = c->r32 = c->r33 = 0; c->tx = c->ty = c->tz = 0;
	c->ofx = d2xvp.ofx; c->ofy = d2xvp.ofy; c->h = d2xvp.h;
}
/* camera atual do desenho: a explicita (d2_drawcam) quando ha, senao o estado antigo */
static inline void d2x_cam_get(D2XCam *c) { if (d2_drawcam) *c = *d2_drawcam; else d2x_cam(c); }
#define D2X_PV(cam, v, sx, sy, sz) do { unsigned int d2x_h_; int d2x_a1_, d2x_a2_, d2x_a3_; \
	d2x_proj(&(cam), (v)->vx, (v)->vy, (v)->vz, &(sx), &(sy), &(sz), &d2x_h_, &d2x_a1_, &d2x_a2_, &d2x_a3_); } while (0)
/* vertice no espaco da camera (IR1..IR3 do RTPS, saturados em 16 bits), para as luzes dinamicas: so a conta, sem registrador */
#define D2X_PVL(cam, v, out) do { unsigned int d2x_h_, d2x_z_; int d2x_sx_, d2x_sy_, d2x_a1_, d2x_a2_, d2x_a3_; \
	d2x_proj(&(cam), (v)->vx, (v)->vy, (v)->vz, &d2x_sx_, &d2x_sy_, &d2x_z_, &d2x_h_, &d2x_a1_, &d2x_a2_, &d2x_a3_); \
	(out).vx = (short)d2x_clamp(d2x_a1_, -0x8000, 0x7fff); (out).vy = (short)d2x_clamp(d2x_a2_, -0x8000, 0x7fff); (out).vz = (short)d2x_clamp(d2x_a3_, -0x8000, 0x7fff); } while (0)
/* iluminacao com cor de uma normal (a conta do NCCS/NCCT, sf=1, lm=1) direto das matrizes de luz e de cor, do fundo (ja em <<4: 16*r) e do
 * rgbc: sem registrador. o = r,g,b (0..255) e o byte de codigo (rgbc >> 24). */
static inline void d2x_light_nat(const MATRIX *L, const MATRIX *C, int bk0, int bk1, int bk2, unsigned int rgbc, const SVECTOR *n, unsigned char *o)
{
	const int vx = n->vx, vy = n->vy, vz = n->vz;
	int a1 = d2x_sh((long long)(L->m[0][0] * vx) + (L->m[0][1] * vy) + (L->m[0][2] * vz), 1);
	int a2 = d2x_sh((long long)(L->m[1][0] * vx) + (L->m[1][1] * vy) + (L->m[1][2] * vz), 1);
	int a3 = d2x_sh((long long)(L->m[2][0] * vx) + (L->m[2][1] * vy) + (L->m[2][2] * vz), 1);
	int i1 = d2x_lm(a1, 1), i2 = d2x_lm(a2, 1), i3 = d2x_lm(a3, 1);
	a1 = d2x_sh(((long long)bk0 << 12) + (C->m[0][0] * i1) + (C->m[0][1] * i2) + (C->m[0][2] * i3), 1);
	a2 = d2x_sh(((long long)bk1 << 12) + (C->m[1][0] * i1) + (C->m[1][1] * i2) + (C->m[1][2] * i3), 1);
	a3 = d2x_sh(((long long)bk2 << 12) + (C->m[2][0] * i1) + (C->m[2][1] * i2) + (C->m[2][2] * i3), 1);
	i1 = d2x_lm(a1, 1); i2 = d2x_lm(a2, 1); i3 = d2x_lm(a3, 1);
	a1 = d2x_sh((long long)(((int)(rgbc & 0xff)) << 4) * i1, 1);
	a2 = d2x_sh((long long)(((int)((rgbc >> 8) & 0xff)) << 4) * i2, 1);
	a3 = d2x_sh((long long)(((int)((rgbc >> 16) & 0xff)) << 4) * i3, 1);
	o[0] = (unsigned char)d2x_lc(a1 >> 4); o[1] = (unsigned char)d2x_lc(a2 >> 4); o[2] = (unsigned char)d2x_lc(a3 >> 4); o[3] = (unsigned char)(rgbc >> 24);
}
/* NCLIP e OTZ (AVSZ3/AVSZ4) a partir de valores ja projetados */
static inline int d2x_nclip_xy(int x0, int y0, int x1, int y1, int x2, int y2) { return (x0 * y1) + (x1 * y2) + (x2 * y0) - (x0 * y2) - (x1 * y0) - (x2 * y1); }
static inline int d2x_otz3(unsigned int z1, unsigned int z2, unsigned int z3)
{ const long long m = (long long)d2xf.zsf3 * (int)(z1 + z2 + z3); return d2x_clamp((int)(m >> 12), 0, 0xffff); }
static inline int d2x_otz4(unsigned int z0, unsigned int z1, unsigned int z2, unsigned int z3)
{ const long long m = (long long)d2xf.zsf4 * (int)(z0 + z1 + z2 + z3); return d2x_clamp((int)(m >> 12), 0, 0xffff); }
/* ApplyRotMatrixLV com a matriz explicita (a conta do PsyQ em partes alta/baixa de 15 bits), sem o modelo de registradores */
static inline void d2x_rot_lv(const MATRIX *M, const VECTOR *v0, VECTOR *v1)
{
	const int in[3] = { v0->vx, v0->vy, v0->vz };
	int lo[3], hi[3], r;
	for (r = 0; r < 3; r++)
	{
		if (in[r] < 0) { lo[r] = -(-in[r] >> 0xf); hi[r] = -(-in[r] & 0x7fff); }
		else { lo[r] = in[r] >> 0xf; hi[r] = in[r] & 0x7fff; }
	}
	const int l0 = (short)lo[0], l1 = (short)lo[1], l2 = (short)lo[2], h0 = (short)hi[0], h1 = (short)hi[1], h2 = (short)hi[2];
	int o[3];
	for (r = 0; r < 3; r++)
	{
		const int a = (int)((long long)(M->m[r][0] * l0) + (M->m[r][1] * l1) + (M->m[r][2] * l2));
		const int b = (int)(((long long)(M->m[r][0] * h0) + (M->m[r][1] * h1) + (M->m[r][2] * h2)) >> 12);
		o[r] = b + a * 8;
	}
	v1->vx = o[0]; v1->vy = o[1]; v1->vz = o[2];
}

/* saida = (M * v) >> 12 + pos   (equivale a SetRotMatrix(M); SetTransVector(pos); LDV0; RTV0TR; STLVNL; o vetor pos entra como translacao) */
static inline void d2x_rtv_pos(const MATRIX *M, const VECTOR *pos, const SVECTOR *v, VECTOR *o)
{
	const long long vx = v->vx, vy = v->vy, vz = v->vz;
	o->vx = (int)((((long long)pos->vx << 12) + M->m[0][0] * vx + M->m[0][1] * vy + M->m[0][2] * vz) >> 12);
	o->vy = (int)((((long long)pos->vy << 12) + M->m[1][0] * vx + M->m[1][1] * vy + M->m[1][2] * vz) >> 12);
	o->vz = (int)((((long long)pos->vz << 12) + M->m[2][0] * vx + M->m[2][1] * vy + M->m[2][2] * vz) >> 12);
}

#endif
