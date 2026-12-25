// Driver 2 N64 - Fase 1.1: cada vertice de um modelo e transformado UMA vez (D2_VTXCACHE).
// No original (PS1), Tile1x1/PlotBuildingModel/drawMesh transformam os 4 vertices de cada poligono; numa malha cada vertice e
// compartilhado por ate 4 poligonos, entao a mesma conta era repetida 3 a 4 vezes. Aqui a projecao de cada vertice e guardada
// num cache por modelo (preenchido sob demanda, na primeira vez que um poligono usa o vertice) e os poligonos so leem o cache.
// A conta e a mesma da projecao nativa (d2x_proj em port/compat/d2_xf.h): mesmos SXY/SZ/OTZ que o RTPT/RTPS dariam.
// As versoes originais continuam no motor com o sufixo _orig (macro D2_VC_ORIG em d2_n64_compat.h) e sao descartadas no link.
#include "driver2.h"
extern "C" { extern int d2_zmode; }   // 1 = modo grafico N64 (perspectiva e z-buffer), 0 = PS1; so muda no menu
#if defined(D2_ZBUFFER) && !defined(D2_WORLD_PERSP)
#define D2_WORLD_PERSP 1   // predios precisam do caminho com profundidade por vertice para entrar no z-buffer
#endif
#include "C/draw.h"
#include "C/main.h"
#include "C/models.h"
#include "C/system.h"
#include "C/mission.h"
#include "C/tile.h"
#include "C/texture.h"
#include "d2_ground.h"
#include "ASM/rndrasm.h"


// definidos em draw.c (sem declaracao em header)
struct MVERTEX5x5 { MVERTEX verts[5][5]; };
void ConvertPolygonTypes(MODEL *model, _pct *pc);
extern int combointensity;

// ---------------------------------------------------------------- cache de projecao (indices de vertice de modelo sao u_char)
// uma entrada de 8 bytes por vertice (um acesso de cache de dados): SXY empacotado (x baixo, y alto), SZ e a geracao
#ifdef D2_SUBPIXEL
// 16 bytes (uma linha de cache): o RSP (rsp_d2vp.S com -DD2_SUBPIXEL) tambem produz xyq, bit a bit igual a vc_proj
struct VCEnt { unsigned int xy; unsigned short z, gen; unsigned int xyq; unsigned int pad; };   // xyq: x,y em 1/4 de pixel (s13.2), mesma conta de xy sem o truncamento
static unsigned int s_vcQ;
#else
struct VCEnt { unsigned int xy; unsigned short z, gen; };
#endif
static VCEnt s_vc[256] __attribute__((aligned(16)));
static short s_vcCam[256][3];        // IR1..IR3 (posicao na camera): so as versoes com luz dinamica usam
static unsigned short s_vcCur = 1;
static D2XCam s_vcCam0;
static const SVECTOR *s_vcSrc;

static VCEnt *s_vcBase = s_vc;        // cache do modelo atual: s_vc (CPU, sob demanda) ou o resultado do RSP

#ifdef D2_RSP_PROJ
// ---------------------------------------------------------------- projecao dos predios no RSP
// DrawMapPSX chama d2_vp_begin/d2_vp_add/d2_vp_kick assim que a lista de predios fica pronta: o RSP (livre nesse ponto do quadro)
// projeta todos os vertices de cada predio enquanto a CPU desenha objetos animados, sprites e o chao. Em DrawAllBuildings, vc_begin
// usa o resultado do RSP quando o modelo e a camera (rotacao, translacao, H, deslocamento) sao exatamente os do pedido; senao projeta
// na CPU como antes. O RSP faz a mesma conta bit a bit (rsp_d2vp.S), entao a imagem nao muda.
extern "C" void d2_rspvp_setproj(unsigned int hw, unsigned int ofx, unsigned int ofy);
extern "C" void d2_rspvp_cmd(const void *src, int n, void *out, const unsigned short *row);
extern "C" void d2_rspvp_mark(int g);
extern "C" void d2_rspvp_wait(int g);
extern "C" void d2_rspvp_wb(const void *p, int bytes);
extern "C" void d2_rspvp_inv(void *p, int bytes);
enum { VP_MAXS = 96, VP_MAXV = 6144, VP_TAG = 0x8000 };
struct VPSlot { const SVECTOR *src; const VCEnt *out; int tr[3]; short rot[9]; int n; };
static VPSlot s_vp[VP_MAXS];
static VCEnt s_vpOut[VP_MAXV] __attribute__((aligned(16)));
static int s_vpN, s_vpPos, s_vpUsed, s_vpOfx, s_vpOfy;
static unsigned int s_vpH;
static int s_vpCar0 = 0x7fffffff;      // primeiro pedido de carro do quadro
extern "C" void d2_vp_cars_begin(void) { s_vpCar0 = s_vpN; }
static bool s_vpOk, s_vpOn;
static int s_vpGrpEnd[4], s_vpGrps, s_vpGrpSynced;   // fim (em pedidos) de cada grupo enviado; grupos ja esperados
#ifdef D2_RSP_PROJ_LOG
#include <cop0.h>
extern "C" void debugf(const char *fmt, ...);
static unsigned s_vpHit, s_vpMiss, s_vpFrames, s_vpVerts; static unsigned long long s_vpWait;
#endif
#ifdef D2_VP_CHECK
extern "C" void debugf(const char *fmt, ...);
static void vc_proj(const SVECTOR *v, unsigned int *xy, unsigned int *z, short *cam);
static const VPSlot *s_vpChkSlot; static unsigned s_vpChkN, s_vpChkBad;
#endif
static inline int vp_abs(int a) { return a < 0 ? -a : a; }

extern "C" void d2_vp_begin(void)
{
#ifdef D2_RSP_PROJ_LOG
	if (++s_vpFrames == 60)
	{
		debugf("[rspproj] modelos %u/q  vertices %u/q  usados %u  cpu %u  espera %u us/q\n", (unsigned)(s_vpHit + s_vpMiss) / 60, s_vpVerts / 60,
			s_vpHit / 60, s_vpMiss / 60, (unsigned)(s_vpWait * 1000 / 46875 / 60));
		s_vpFrames = s_vpHit = s_vpMiss = s_vpVerts = 0; s_vpWait = 0;
	}
#endif
	s_vpN = s_vpPos = s_vpUsed = s_vpGrps = s_vpGrpSynced = 0; s_vpOn = false;
	s_vpCar0 = 0x7fffffff;
	s_vpH = d2xvp.h; s_vpOfx = d2xvp.ofx; s_vpOfy = d2xvp.ofy;
	s_vpOk = s_vpH <= 0xffff;
	if (!s_vpOk) return;
	const unsigned int lim = (s_vpH >> 1) + 1;   // H < 2*sz  <=>  sz >= H/2 + 1
	d2_rspvp_setproj((s_vpH << 16) | ((lim ^ 0x8000) & 0xffff), (unsigned int)s_vpOfx, (unsigned int)s_vpOfy);
}
// a camera que DrawAllBuildings vai montar para este predio (Apply_InvCameraMatrixAndSetMatrix): rotacao mtx (MATRIX2), translacao tr
extern "C" void d2_vp_add(const void *verts, int n, const void *mtx, const int *tr)
{
	if (!s_vpOk || s_vpN >= VP_MAXS || n <= 0 || n > 256 || s_vpUsed + n > VP_MAXV) return;
	const short *m = (const short *)mtx;
	// faixas em que o acumulador de 48 bits do RSP da o mesmo resultado que a conta em 32 bits da CPU
	int big = 0;
	for (int k = 0; k < 9; k++) big |= vp_abs(m[k]) > 0x4000;
	for (int j = 0; j < 3; j++) big |= vp_abs(tr[j]) >= (1 << 28);
	if (big) return;
	VPSlot &sl = s_vp[s_vpN];
	unsigned short row[24] __attribute__((aligned(4)));
	for (int j = 0; j < 3; j++)
	{
		const int t = tr[j], tl = (short)(t & 0xffff), th = (t - tl) >> 16;
		row[j * 8 + 0] = (unsigned short)tl; row[j * 8 + 1] = (unsigned short)(th * 4);
		for (int k = 0; k < 3; k++) { const int rp = m[j * 3 + k] << 4; row[j * 8 + 2 + k * 2] = (unsigned short)rp; row[j * 8 + 3 + k * 2] = (unsigned short)(rp >> 16); }
		sl.tr[j] = t;
	}
	for (int k = 0; k < 9; k++) sl.rot[k] = m[k];
	VCEnt *out = &s_vpOut[s_vpUsed];
	const int n2 = ((int)sizeof(VCEnt) == 8) ? ((n + 1) & ~1) : n;           // cada predio comeca numa linha de cache propria
	s_vpUsed += n2;
	d2_rspvp_wb(verts, n * 8);             // vertices do modelo: nada pendente no cache de dados
	d2_rspvp_inv(out, n2 * (int)sizeof(VCEnt));             // a CPU so le depois do RSP escrever
	d2_rspvp_cmd(verts, n, out, row);
	sl.src = (const SVECTOR *)verts; sl.out = out; sl.n = n;
	s_vpN++;
#ifdef D2_RSP_PROJ_LOG
	s_vpVerts += n;
#endif
}
// fecha o grupo de pedidos atual e manda o RSP comecar (cada grupo tem seu ponto de sincronizacao: ladrilhos no RSP foram
// medidos e descartados, ~6 vertices por modelo nao pagam o custo fixo do pedido)
extern "C" void d2_vp_kick(void)
{
	if (s_vpGrps < 4 && s_vpN > (s_vpGrps ? s_vpGrpEnd[s_vpGrps - 1] : 0)) { d2_rspvp_mark(s_vpGrps); s_vpGrpEnd[s_vpGrps++] = s_vpN; }
}
// DrawAllBuildings liga o uso so enquanto desenha (os pedidos ficam na ordem em que ele desenha)
extern "C" void d2_vp_use(int on) { s_vpOn = on && s_vpN > 0; }
// camera do modelo: a D2XCam explicita do site de desenho (d2_drawcam) ou, onde ainda nao ha, o estado antigo d2xf
// (-DD2_CAM_CHECK: conta quantas cargas usam a camera explicita x o estado antigo e, enquanto os sites tambem escrevem em d2xf, confere os dois)
#ifdef D2_CAM_CHECK
extern "C" void debugf(const char *fmt, ...);
static unsigned s_ccN, s_ccBad, s_ccNull;
#endif
static inline void vc_cam_load(void)
{
	if (d2_drawcam)
	{
		s_vcCam0 = *d2_drawcam;
#ifdef D2_CAM_CHECK
		D2XCam g; d2x_cam(&g);
		const int *a = &g.r11, *b = &s_vcCam0.r11;
		int d = 0;
		for (int k = 0; k < 9; k++) d |= a[k] ^ b[k];
		d |= (g.tx != s_vcCam0.tx) | (g.ty != s_vcCam0.ty) | (g.tz != s_vcCam0.tz) | (g.ofx != s_vcCam0.ofx) | (g.ofy != s_vcCam0.ofy) | (g.h != s_vcCam0.h);
		s_ccN++; if (d) s_ccBad++;
		if (!(s_ccN & 0x3fff)) debugf("[camchk] n=%u ruins=%u sem_cam=%u\n", s_ccN, s_ccBad, s_ccNull);
#endif
	}
	else
	{
		d2x_cam(&s_vcCam0);
#ifdef D2_CAM_CHECK
		s_ccN++; s_ccNull++;
#endif
	}
}
// o predio pedido com a camera atual do GTE (rotacao, translacao, H e deslocamento identicos), ou nullptr
static const VCEnt *vp_find(const SVECTOR *src)
{
	if (s_vcCam0.h != s_vpH || s_vcCam0.ofx != s_vpOfx || s_vcCam0.ofy != s_vpOfy) return nullptr;
	const int *r = &s_vcCam0.r11;
	const int ct0 = (int)(s_vcCam0.tx >> 12), ct1 = (int)(s_vcCam0.ty >> 12), ct2 = (int)(s_vcCam0.tz >> 12);
	for (int k = s_vpPos; k < s_vpN && k < s_vpPos + 10; k++)
	{
		const VPSlot &sl = s_vp[k];
		if (sl.src != src || sl.tr[0] != ct0 || sl.tr[1] != ct1 || sl.tr[2] != ct2) continue;
		int d = 0;
		for (int q = 0; q < 9; q++) d |= sl.rot[q] ^ r[q];
		if (d) continue;
		while (s_vpGrpSynced < s_vpGrps && k >= (s_vpGrpSynced ? s_vpGrpEnd[s_vpGrpSynced - 1] : 0))
		{   // primeiro pedido deste grupo: espera o RSP terminar o grupo
#ifdef D2_RSP_PROJ_LOG
			const unsigned int t0 = C0_COUNT(); d2_rspvp_wait(s_vpGrpSynced); s_vpWait += C0_COUNT() - t0;
#else
			d2_rspvp_wait(s_vpGrpSynced);
#endif
			s_vpGrpSynced++;
		}
		if (k >= (s_vpGrps ? s_vpGrpEnd[s_vpGrps - 1] : 0)) return nullptr;   // (pedido fora de grupo enviado: nao acontece)
		s_vpPos = k + 1;
#ifdef D2_VP_CHECK
		s_vpChkSlot = &sl;
#endif
		return sl.out;
	}
	return nullptr;
}
#endif

static inline void vc_begin(const SVECTOR *src)
{
	s_vcSrc = src;
	vc_cam_load();                  // (o caminho subdividido projeta na CPU com esta camera mesmo quando o modelo veio do RSP)
#ifdef D2_RSP_PROJ
	if (__builtin_expect(s_vpOn, 0))
	{
		if (const VCEnt *b = vp_find(src)) { s_vcBase = (VCEnt *)b; s_vcCur = VP_TAG;
#ifdef D2_VP_CHECK
			for (int i = 0; i < s_vpChkSlot->n; i++)
			{
				unsigned int xy, z; vc_proj(&src[i], &xy, &z, 0); s_vpChkN++;
#ifdef D2_SUBPIXEL
				const unsigned int q = s_vcQ, bq = b[i].xyq;
#else
				const unsigned int q = 0, bq = 0;
#endif
				if (b[i].xy != xy || b[i].z != (unsigned short)z || bq != q) { if (s_vpChkBad++ < 6) debugf("[vpchk] v%d xy %08x/%08x z %04x/%04x q %08x/%08x\n", i, (unsigned)b[i].xy, xy, (unsigned)b[i].z, z, bq, q); }
			}
			{ static unsigned lastp; if (s_vpChkN - lastp >= 100000) { lastp = s_vpChkN; debugf("[vpchk] verts %u ruins %u\n", s_vpChkN, s_vpChkBad); } }
#endif
#ifdef D2_RSP_PROJ_LOG
			s_vpHit++;
#endif
			return; }
#ifdef D2_RSP_PROJ_LOG
		s_vpMiss++;
#endif
	}
	static unsigned short s_vcGen = 1;
	if (++s_vcGen >= VP_TAG) { for (int i = 0; i < 256; i++) s_vc[i].gen = 0; s_vcGen = 1; }
	s_vcCur = s_vcGen;
#else
	if (++s_vcCur == 0) { for (int i = 0; i < 256; i++) s_vc[i].gen = 0; s_vcCur = 1; }
#endif
	s_vcBase = s_vc;
}
// projecao so para desenho (nao altera o estado do GTE emulado do jogo): soma de produtos em 32 bits (a translacao e multipla de 4096,
// entao (tr<<12 + S)>>12 == tr + (S>>12)) e divisao H/SZ por uma unica instrucao divu em vez da tabela UNR do PS1 (diferenca <= 1/65536 em h)
static __attribute__((noinline)) void vc_proj(const SVECTOR *v, unsigned int *xy, unsigned int *z, short *cam)
{
	const int vx = v->vx, vy = v->vy, vz = v->vz;
	const int a1 = (int)(s_vcCam0.tx >> 12) + ((s_vcCam0.r11 * vx + s_vcCam0.r12 * vy + s_vcCam0.r13 * vz) >> 12);
	const int a2 = (int)(s_vcCam0.ty >> 12) + ((s_vcCam0.r21 * vx + s_vcCam0.r22 * vy + s_vcCam0.r23 * vz) >> 12);
	const int a3 = (int)(s_vcCam0.tz >> 12) + ((s_vcCam0.r31 * vx + s_vcCam0.r32 * vy + s_vcCam0.r33 * vz) >> 12);
	const unsigned int sz = (unsigned int)d2x_clamp(a3, 0, 0xffff);
	unsigned int h = 0x1ffff;
	if (s_vcCam0.h < sz * 2) { h = (s_vcCam0.h << 16) / sz; if (h > 0x1ffff) h = 0x1ffff; }
	const int ir1 = d2x_clamp(a1, -0x8000, 0x7fff), ir2 = d2x_clamp(a2, -0x8000, 0x7fff);
	const int sx = d2x_clamp((int)(((long long)s_vcCam0.ofx + (long long)ir1 * (int)h) >> 16), -0x400, 0x3ff);
	const int sy = d2x_clamp((int)(((long long)s_vcCam0.ofy + (long long)ir2 * (int)h) >> 16), -0x400, 0x3ff);
	*xy = ((unsigned int)(unsigned short)sy << 16) | (unsigned short)sx;
#ifdef D2_SUBPIXEL
	{
		const int qx = d2x_clamp((int)(((long long)s_vcCam0.ofx + (long long)ir1 * (int)h) >> 14), -0x1000, 0xfff);
		const int qy = d2x_clamp((int)(((long long)s_vcCam0.ofy + (long long)ir2 * (int)h) >> 14), -0x1000, 0xfff);
		s_vcQ = ((unsigned int)(unsigned short)qy << 16) | (unsigned short)qx;
	}
#endif
	*z = sz;
	if (cam) { cam[0] = (short)d2x_clamp(a1, -0x8000, 0x7fff); cam[1] = (short)d2x_clamp(a2, -0x8000, 0x7fff); cam[2] = (short)d2x_clamp(a3, -0x8000, 0x7fff); }
}
// projeta o vertice i do modelo (uma vez por modelo); devolve a entrada
static inline const VCEnt *vc_get(int i)
{
	VCEnt *e = &s_vcBase[i];
	if (__builtin_expect(e->gen != s_vcCur, 0))
	{
		unsigned int xy, z;
		vc_proj(&s_vcSrc[i], &xy, &z, 0);
		e->xy = xy; e->z = (unsigned short)z; e->gen = s_vcCur;
#ifdef D2_SUBPIXEL
		e->xyq = s_vcQ;
#endif
	}
	return e;
}
// versao com luz dinamica: tambem guarda a posicao na camera
static inline const VCEnt *vc_get_lit(int i)
{
	VCEnt *e = &s_vc[i];
	if (__builtin_expect(e->gen != s_vcCur, 0))
	{
		unsigned int xy, z;
		vc_proj(&s_vcSrc[i], &xy, &z, s_vcCam[i]);
		e->xy = xy; e->z = (unsigned short)z; e->gen = s_vcCur;
#ifdef D2_SUBPIXEL
		e->xyq = s_vcQ;
#endif
	}
	return e;
}
// carros: o motor chama d2_vc_car_begin(vlist) antes do laco e d2_vc_car_rtpt3(indices) por triangulo (no lugar de LDV3 + RTPT)
extern "C" void d2_vc_car_begin(const void *vlist)
{
#ifdef D2_RSP_PROJ
	if (s_vpCar0 < s_vpN)
	{	// pedidos dos carros (D2VpCars): a procura recomeca no primeiro carro a cada chamada
		const bool on = s_vpOn; const int pos = s_vpPos;
		s_vpOn = true; s_vpPos = s_vpCar0;
		vc_begin((const SVECTOR *)vlist);
		s_vpOn = on; s_vpPos = pos;
		return;
	}
#endif
	vc_begin((const SVECTOR *)vlist);
}
static inline short vc_sx(unsigned int xy) { return (short)(xy & 0xffff); }
static inline short vc_sy(unsigned int xy) { return (short)(xy >> 16); }
#ifdef D2_CAR_PERSP
#ifdef D2_SUBPIXEL
#define CQ_XY xyq
#elif defined(D2_ZBUFFER)
#define CQ_XY xy          // z-buffer: o carro fica nos pixels inteiros do PS1, so ganha profundidade
#else
#error D2_CAR_PERSP exige D2_SUBPIXEL
#endif
static const VCEnt *s_cqE[3];       // vertices do ultimo triangulo de carro projetado
#define CQ_SET(A, B, C) (s_cqE[0] = (A), s_cqE[1] = (B), s_cqE[2] = (C))
#else
#define CQ_SET(A, B, C) ((void)0)
#endif
extern "C" void d2_vc_car_rtpt3(unsigned int ix)
{
	const VCEnt *A = vc_get(ix & 0xff), *B = vc_get((ix >> 8) & 0xff), *C = vc_get((ix >> 16) & 0xff);
	CQ_SET(A, B, C);
	d2xf.sz[0] = d2xf.sz[3]; d2xf.sz[1] = A->z; d2xf.sz[2] = B->z; d2xf.sz[3] = C->z;
	d2xf.sx[0] = vc_sx(A->xy); d2xf.sy[0] = vc_sy(A->xy);
	d2xf.sx[1] = vc_sx(B->xy); d2xf.sy[1] = vc_sy(B->xy);
	d2xf.sx[2] = vc_sx(C->xy); d2xf.sy[2] = vc_sy(C->xy);
}
// plotCarPolyB3 direto: cache de projecao -> (xy0,xy1,xy2, NCLIP, OTZ) sem passar pelo registrador SXY/SZ/MAC do modelo
extern "C" { unsigned int d2_car_xy[3]; void d2_vc_car_b3(unsigned int ix, unsigned int *xy, int *nclip, int *otz); }
// NCLIP com os tres SXY
static inline int vc_nclip(unsigned int a, unsigned int b, unsigned int c)
{
	const int x0 = vc_sx(a), y0 = vc_sy(a), x1 = vc_sx(b), y1 = vc_sy(b), x2 = vc_sx(c), y2 = vc_sy(c);
	return x0 * y1 + x1 * y2 + x2 * y0 - x0 * y2 - x1 * y0 - x2 * y1;
}
// AVSZ3/AVSZ4 (OTZ)
static inline int vc_avsz3(unsigned int z1, unsigned int z2, unsigned int z3)
{
	const long long m = (long long)d2xf.zsf3 * (int)(z1 + z2 + z3);
	return d2x_clamp((int)(m >> 12), 0, 0xffff);
}
static inline int vc_avsz4(unsigned int z0, unsigned int z1, unsigned int z2, unsigned int z3)
{
	const long long m = (long long)d2xf.zsf4 * (int)(z0 + z1 + z2 + z3);
	return d2x_clamp((int)(m >> 12), 0, 0xffff);
}
extern "C" void d2_vc_car_b3(unsigned int ix, unsigned int *xy, int *nclip, int *otz)
{
	const VCEnt *A = vc_get(ix & 0xff), *B = vc_get((ix >> 8) & 0xff), *C = vc_get((ix >> 16) & 0xff);
	xy[0] = A->xy; xy[1] = B->xy; xy[2] = C->xy;
	CQ_SET(A, B, C);
	*nclip = vc_nclip(A->xy, B->xy, C->xy);
	*otz = vc_avsz3(A->z, B->z, C->z);
}
#ifdef D2_CAR_PERSP
// triangulos de carro: vertices em 1/4 de pixel e profundidade por vertice (pacote 0xB6, D2CarGT3); perto demais do plano da
// camera (mesma regra do chao) o triangulo fica no pacote inteiro do PS1
static inline bool cq_ok(void)
{
	const unsigned near = d2xvp.h / 2 + 1;
	return s_cqE[0]->z >= near && s_cqE[1]->z >= near && s_cqE[2]->z >= near;
}
static inline void cq_fill(D2CarGT3 *q)
{
	setcode(&q->prim, D2_CARQ_CODE); setlen(&q->prim, D2_GROUND_WORDS);
	d2_st_ss(&q->prim.x0, s_cqE[0]->CQ_XY); d2_st_ss(&q->prim.x1, s_cqE[1]->CQ_XY); d2_st_ss(&q->prim.x2, s_cqE[2]->CQ_XY);
	q->depth[0] = s_cqE[0]->z; q->depth[1] = s_cqE[1]->z; q->depth[2] = s_cqE[2]->z; q->pad = 0;
}
extern "C" int d2_car_gt3q(void *prim, int sz)
{
	if (!d2_zmode || !cq_ok()) return sz;
	cq_fill((D2CarGT3 *)prim);
	return (int)sizeof(D2CarGT3);
}
extern "C" int d2_car_ft3q(void *prim, int sz)
{
	if (!d2_zmode || !cq_ok() || (((POLY_FT3 *)prim)->code & 2)) return sz;
	const POLY_FT3 f = *(const POLY_FT3 *)prim;      // layout de 32 bytes -> o de GT3 (cor igual nos 3 vertices)
	D2CarGT3 *q = (D2CarGT3 *)prim;
	POLY_GT3 *g = &q->prim;
	g->r0 = g->r1 = g->r2 = f.r0; g->g0 = g->g1 = g->g2 = f.g0; g->b0 = g->b1 = g->b2 = f.b0; g->p1 = g->p2 = 0;
	g->u0 = f.u0; g->v0 = f.v0; g->clut = f.clut; g->u1 = f.u1; g->v1 = f.v1; g->tpage = f.tpage; g->u2 = f.u2; g->v2 = f.v2; g->pad2 = 0;
	cq_fill(q);
	return (int)sizeof(D2CarGT3);
}
#endif
static inline void vc_campos(int i, SVECTOR *out) { out->vx = s_vcCam[i][0]; out->vy = s_vcCam[i][1]; out->vz = s_vcCam[i][2]; out->pad = 0; }

// Pacote próprio do N64. Mantém o tamanho/layout compacto do FT4 para caber na
// primtab e na OT original, mas não representa um comando da GPU do PS1.
// Quad inteiro fora da tela de 320x256 (todos os x < 0, x > 320, y < 0 ou y > 256): nem vira primitiva (o despacho o descartaria)
static inline bool vc_off4(unsigned int a, unsigned int b, unsigned int c, unsigned int d)
{
	if (a & b & c & d & 0x80008000u) return true;
#define D2_OFFR(v) ((((v) & 0x07FF07FFu) ^ 0x04000400u) + 0x02FF02BFu)
	return (D2_OFFR(a) & D2_OFFR(b) & D2_OFFR(c) & D2_OFFR(d) & 0x08000800u) != 0;
}
#define VC_OFF4(A, B, C, D) (__builtin_expect(vc_off4(A, B, C, D), 0) && NumPlayers == 1)
// As proximas linhas de cache da area de primitivas serao sobrescritas por inteiro: cria a linha sem ler a RAM
static char *s_primLine;
static inline void prim_ahead(void *p)
{
	char *l = s_primLine; const char *e = (char *)p + 64;
	if (__builtin_expect((unsigned)(l - (char *)p) > 80u, 0)) l = (char *)(((uintptr_t)p + 15) & ~(uintptr_t)15);
	while (l < e) { __asm__ volatile("cache 0x0D,0(%0)" : : "r"(l) : "memory"); l += 16; }
	s_primLine = l;
}
static inline void d2n_set_ft4(POLY_FT4 *p) { setlen(p, 9); setcode(p, 0xB3); }

// The projection saturates below half the geom screen distance. Keep
// those quads on the existing path until they can be clipped in 3D.
static int ground_packet(POLY_FT4 *prim, _pct *pc,
                         unsigned z0, unsigned z1, unsigned z2, unsigned z3)
{
#ifdef D2_DISABLE_GROUND_PERSPECTIVE
    return sizeof(POLY_FT4);
#else
#ifdef D2_ZBUFFER
    if (d2_zmode) if (prim->code == 0xBE || prim->code == 0x2E) return sizeof(POLY_FT4);      // semitransparente (sombra): ordem da OT, sem Z
#endif
    const unsigned near = d2xvp.h / 2 + 1;
    if (z0 < near || z1 < near || z2 < near || z3 < near ||
        PRIMTAB_SIZE - (pc->primptr - pc->current->primtab) <
            60000 + (int)sizeof(D2GroundQuad))
        return sizeof(POLY_FT4);

    D2GroundQuad *quad = (D2GroundQuad *)prim;
    setcode(prim, D2_GROUND_CODE);
    setlen(prim, D2_GROUND_WORDS);
    quad->depth[0] = z0;
    quad->depth[1] = z1;
    quad->depth[2] = z2;
    quad->depth[3] = z3;
    return sizeof(D2GroundQuad);
#endif
}

// quad do mundo com perspectiva; com D2_SUBPIXEL, vertices em 1/4 de pixel (codigo 0xB5) em vez de inteiros do PS1
static inline int ground_packetq(POLY_FT4 *prim, _pct *pc, const VCEnt *A, const VCEnt *B, const VCEnt *C, const VCEnt *D)
{
	const int bytes = ground_packet(prim, pc, A->z, B->z, C->z, D->z);
#ifdef D2_SUBPIXEL
	if (bytes != (int)sizeof(POLY_FT4))
	{
		setcode(prim, D2_GROUNDQ_CODE);
		d2_st_ss(&prim->x0, A->xyq); d2_st_ss(&prim->x1, B->xyq); d2_st_ss(&prim->x2, C->xyq); d2_st_ss(&prim->x3, D->xyq);
	}
#endif
	return bytes;
}
// ---------------------------------------------------------------- Tile1x1 (chao, calcadas, agua)
void Tile1x1(MODEL *model)
{
	int Z, ofse, i;
	PL_POLYFT4 *polys;
	u_char ptype;
	POLY_FT4 *prims;

	vc_begin(GET_MODEL_DATA(SVECTOR, model, vertices));
	polys = GET_MODEL_DATA(PL_POLYFT4, model, poly_block);

	if ((model->shape_flags & SHAPE_FLAG_WATER) || (model->flags2 & MODEL_FLAG_GRASS))
		ofse = 229;
	else
		ofse = 133;

	i = model->num_polys;
	while (i-- > 0)
	{
		ptype = polys->id & 0x1f;
		const VCEnt *A = vc_get(polys->v0), *B = vc_get(polys->v1), *C = vc_get(polys->v3);
		const int opz = vc_nclip(A->xy, B->xy, C->xy);
		if (opz > 0)
		{
			const VCEnt *D = vc_get(polys->v2);
			if (!VC_OFF4(A->xy, B->xy, C->xy, D->xy))
			{
			prims = (POLY_FT4 *)plotContext.primptr;
			prim_ahead(prims);

			d2_st_b4(&prims->r0, plotContext.colour);
			d2n_set_ft4(prims);

			d2_st_ss(&prims->x0, A->xy);
			d2_st_ss(&prims->x1, B->xy);
			d2_st_ss(&prims->x2, C->xy);
			d2_st_ss(&prims->x3, D->xy);
			Z = vc_avsz4(A->z, B->z, C->z, D->z);

			prims->tpage = D2_FAT | (*plotContext.ptexture_pages)[polys->texture_set];
			prims->clut = (*plotContext.ptexture_cluts)[polys->texture_set][polys->texture_id];

			*(ushort *)&prims->u0 = *(ushort *)&polys->uv0;
			*(ushort *)&prims->u1 = *(ushort *)&polys->uv1;
			*(ushort *)&prims->u2 = *(ushort *)&polys->uv3;
			*(ushort *)&prims->u3 = *(ushort *)&polys->uv2;

            const int bytes = ground_packetq(prims, &plotContext, A, B, C, D);
#ifdef D2_ZBUFFER
			if (d2_zmode && bytes != (int)sizeof(POLY_FT4)) prims->tpage |= 0x8000;      // chao: grava Z sem testar
#endif
			addPrim(plotContext.ot + (Z >> 1) + ofse, prims);
			plotContext.primptr += bytes;
			}
		}
		polys = (PL_POLYFT4 *)((char *)polys + plotContext.polySizes[ptype]);
	}
	plotContext.current->primptr = plotContext.primptr;
}

#ifdef DYNAMIC_LIGHTING
// ---------------------------------------------------------------- Tile1x1Lit (com luzes dinamicas)
void Tile1x1Lit(MODEL *model)
{
	int Z, ofse, i;
	PL_POLYFT4 *polys;
	u_char ptype;
	POLY_GT4 *prims;

	vc_begin(GET_MODEL_DATA(SVECTOR, model, vertices));
	polys = GET_MODEL_DATA(PL_POLYFT4, model, poly_block);

	if ((model->shape_flags & SHAPE_FLAG_WATER) || (model->flags2 & MODEL_FLAG_GRASS))
		ofse = 229;
	else
		ofse = 133;

	i = model->num_polys;
	while (i-- > 0)
	{
		ptype = polys->id & 0x1f;
		const VCEnt *A = vc_get_lit(polys->v0), *B = vc_get_lit(polys->v1), *C = vc_get_lit(polys->v3);
		const int opz = vc_nclip(A->xy, B->xy, C->xy);
		if (opz > 0)
		{
			const VCEnt *D = vc_get_lit(polys->v2);
			prims = (POLY_GT4 *)plotContext.primptr;

			d2_st_b4(&prims->r0, plotContext.colour);
			d2_st_b4(&prims->r1, plotContext.colour);
			d2_st_b4(&prims->r2, plotContext.colour);
			d2_st_b4(&prims->r3, plotContext.colour);
			setPolyGT4(prims);

			d2_st_ss(&prims->x0, A->xy);
			d2_st_ss(&prims->x1, B->xy);
			d2_st_ss(&prims->x2, C->xy);
			d2_st_ss(&prims->x3, D->xy);
			Z = vc_avsz4(A->z, B->z, C->z, D->z);

			prims->tpage = (*plotContext.ptexture_pages)[polys->texture_set];
			prims->clut = (*plotContext.ptexture_cluts)[polys->texture_set][polys->texture_id];

			*(ushort *)&prims->u0 = *(ushort *)&polys->uv0;
			*(ushort *)&prims->u1 = *(ushort *)&polys->uv1;
			*(ushort *)&prims->u2 = *(ushort *)&polys->uv3;
			*(ushort *)&prims->u3 = *(ushort *)&polys->uv2;

			SVECTOR tmpPos;
			vc_campos(polys->v0, &tmpPos); GetDLightLevel(&tmpPos, (u_int *)&prims->r0);
			vc_campos(polys->v1, &tmpPos); GetDLightLevel(&tmpPos, (u_int *)&prims->r1);
			vc_campos(polys->v3, &tmpPos); GetDLightLevel(&tmpPos, (u_int *)&prims->r2);
			vc_campos(polys->v2, &tmpPos); GetDLightLevel(&tmpPos, (u_int *)&prims->r3);

			addPrim(plotContext.ot + (Z >> 1) + ofse, prims);
			plotContext.primptr += sizeof(POLY_GT4);
		}
		polys = (PL_POLYFT4 *)((char *)polys + plotContext.polySizes[ptype]);
	}
	plotContext.current->primptr = plotContext.primptr;
}
#endif

// ---------------------------------------------------------------- drawMesh / drawMeshLit (quad subdividido por makeMesh)
// makeMesh deixa 4 sub-quads com 9 vertices distintos: v1 p1 p3 p5 v2 p4 p2 v3 v4 (ver tile.c)
static const unsigned char s_meshMap[4][4] = { { 0, 1, 2, 3 }, { 1, 4, 3, 5 }, { 3, 5, 6, 7 }, { 2, 3, 8, 6 } };
static inline void mesh_project(MVERTEX (*VSP)[5][5], int numPolys, unsigned int *xy, unsigned int *z, short (*cam)[3], const MVERTEX **src)
{
	vc_cam_load();
	if (numPolys == 1)
	{
		for (int k = 0; k < 4; k++) { src[k] = &(*VSP)[0][k]; vc_proj((const SVECTOR *)src[k], &xy[k], &z[k], cam ? cam[k] : 0); }
		return;
	}
	const MVERTEX *u[9] = { &(*VSP)[0][0], &(*VSP)[0][1], &(*VSP)[0][2], &(*VSP)[0][3], &(*VSP)[1][1], &(*VSP)[1][3], &(*VSP)[2][2], &(*VSP)[2][3], &(*VSP)[3][2] };
	for (int k = 0; k < 9; k++) { src[k] = u[k]; vc_proj((const SVECTOR *)u[k], &xy[k], &z[k], cam ? cam[k] : 0); }
}

// Cache das projecoes calculadas em d2_ground_single_ok para reaproveitamento em draw_mesh
static const MVERTEX (*s_ground_vsp)[5][5] = nullptr;
static unsigned int s_ground_xy[4], s_ground_z[4];
static int s_ground_single_cached = 0;

static void draw_mesh(MVERTEX (*VSP)[5][5], int n, _pct *pc,
                      const VCEnt *const *corners)
{
	POLY_FT4 *prim = (POLY_FT4 *)pc->primptr;
	const int numPolys = n < 2 ? 1 : 4;
	unsigned int xy[9], z[9];
	// consome o cache de d2_ground_single_ok em qualquer caminho: so vale para a chamada logo em seguida
	const int groundCached = numPolys == 1 && s_ground_single_cached && s_ground_vsp == VSP;
	s_ground_single_cached = 0;
	s_ground_vsp = nullptr;
#ifdef D2_TEST_BUILDING_CACHE
	if (corners)
	{
		static const unsigned char cornerSlots[] = { 0, 4, 7, 8 };
		for (int i = 0; i < 4; ++i)
		{
			xy[cornerSlots[i]] = corners[i]->xy;
			z[cornerSlots[i]] = corners[i]->z;
		}
		const MVERTEX (*grid)[5] = *VSP;
		vc_proj((const SVECTOR *)&grid[0][1], &xy[1], &z[1], nullptr);
		vc_proj((const SVECTOR *)&grid[0][2], &xy[2], &z[2], nullptr);
		vc_proj((const SVECTOR *)&grid[0][3], &xy[3], &z[3], nullptr);
		vc_proj((const SVECTOR *)&grid[1][3], &xy[5], &z[5], nullptr);
		vc_proj((const SVECTOR *)&grid[2][2], &xy[6], &z[6], nullptr);
	}
	else
#endif
	if (groundCached)
	{
		xy[0] = s_ground_xy[0]; xy[1] = s_ground_xy[1];
		xy[2] = s_ground_xy[2]; xy[3] = s_ground_xy[3];
		z[0] = s_ground_z[0]; z[1] = s_ground_z[1];
		z[2] = s_ground_z[2]; z[3] = s_ground_z[3];
	}
	else
	{
		const MVERTEX *src[9];
		mesh_project(VSP, numPolys, xy, z, nullptr, src);
	}

	for (int index = 0; index < numPolys; index++)
	{
		const unsigned char *mp = numPolys == 1 ? s_meshMap[0] : s_meshMap[index];
		prim_ahead(prim);

		int opz = vc_nclip(xy[mp[0]], xy[mp[1]], xy[mp[2]]);
		const int zz = vc_avsz3(z[mp[0]], z[mp[1]], z[mp[2]]);
		if (pc->flags & (PLOT_NO_CULL | PLOT_INV_CULL))
		{
			if (pc->flags & PLOT_NO_CULL) opz = 1;
			else opz = -opz;
		}
		if (opz > 0 && zz > 5 && !VC_OFF4(xy[mp[0]], xy[mp[1]], xy[mp[2]], xy[mp[3]]))
		{
			d2n_set_ft4(prim);
			d2_st_b4(&prim->r0, pc->colour);

			d2_st_ss(&prim->x0, xy[mp[0]]);
			d2_st_ss(&prim->x1, xy[mp[1]]);
			d2_st_ss(&prim->x2, xy[mp[2]]);
			d2_st_ss(&prim->x3, xy[mp[3]]);

			*(ushort *)&prim->u0 = (*VSP)[index][0].uv.val;
			*(ushort *)&prim->u1 = (*VSP)[index][1].uv.val;
			*(ushort *)&prim->u2 = (*VSP)[index][2].uv.val;
			*(ushort *)&prim->u3 = (*VSP)[index][3].uv.val;

			prim->clut = pc->clut;
			prim->tpage = D2_FAT | pc->tpage;
            pc->primptr = (char *)prim;
            const int bytes = (d2_zmode || (pc->flags & D2_PLOT_GROUND))
                ? ground_packet(prim, pc, z[mp[0]], z[mp[1]], z[mp[2]], z[mp[3]])
                : sizeof(POLY_FT4);
            if (d2_zmode && bytes != (int)sizeof(POLY_FT4) && (pc->flags & D2_PLOT_GROUND)) prim->tpage |= 0x8000;
			addPrim(pc->ot + (zz >> 1), prim);
			prim = (POLY_FT4 *)((char *)prim + bytes);
		}
	}
	pc->primptr = (char *)prim;
}

// Chao com perspectiva correta (D2GroundQuad): o quad nao precisa ser subdividido em 2x2 quando os 4 cantos estao alem do plano
// proximo e a extensao de UV cabe na janela de 64 texels; devolve 1 nesse caso (4 projecoes em vez de 9 + malha + 4 quads).
int d2_ground_single_ok(MVERTEX (*VSP)[5][5])
{
	vc_cam_load();
	const unsigned int near = d2xvp.h / 2 + 1;
	int umin = 255, umax = 0, vmin = 255, vmax = 0;
	s_ground_single_cached = 0;
	s_ground_vsp = nullptr;
	for (int k = 0; k < 4; k++)
	{
		unsigned int xy, z;
		vc_proj((const SVECTOR *)&(*VSP)[0][k], &xy, &z, nullptr);
		if (z < near) return 0;
		s_ground_xy[k] = xy;
		s_ground_z[k] = z;
		const int u = (*VSP)[0][k].uv.s.u0, v = (*VSP)[0][k].uv.s.v0;
		if (u < umin) umin = u; if (u > umax) umax = u; if (v < vmin) vmin = v; if (v > vmax) vmax = v;
	}
	if ((umax - umin) <= 63 && (vmax - vmin) <= 63)
	{
		s_ground_vsp = VSP;
		s_ground_single_cached = 1;
		return 1;
	}
	return 0;
}

void drawMesh(MVERTEX (*VSP)[5][5], int, int n, _pct *pc)
{
	draw_mesh(VSP, n, pc, nullptr);
}

#ifdef DYNAMIC_LIGHTING
void drawMeshLit(MVERTEX (*VSP)[5][5], int m, int n, _pct *pc)
{
	POLY_GT4 *prim = (POLY_GT4 *)pc->primptr;
	const int numPolys = n < 2 ? 1 : 4;
	unsigned int xy[9], z[9]; short cam[9][3]; const MVERTEX *src[9];
	s_ground_single_cached = 0;   // precisa de cam[]: nao usa o cache do chao, so o invalida
	s_ground_vsp = nullptr;
	mesh_project(VSP, numPolys, xy, z, cam, src);

	for (int index = 0; index < numPolys; index++)
	{
		const unsigned char *mp = numPolys == 1 ? s_meshMap[0] : s_meshMap[index];
		setPolyGT4(prim);

		int opz = vc_nclip(xy[mp[0]], xy[mp[1]], xy[mp[2]]);
		const int zz = vc_avsz3(z[mp[0]], z[mp[1]], z[mp[2]]);
		if (pc->flags & (PLOT_NO_CULL | PLOT_INV_CULL))
		{
			if (pc->flags & PLOT_NO_CULL) opz = 1;
			else opz = -opz;
		}
		if (opz > 0 && zz > 5)
		{

			d2_st_ss(&prim->x0, xy[mp[0]]);
			d2_st_ss(&prim->x1, xy[mp[1]]);
			d2_st_ss(&prim->x2, xy[mp[2]]);
			d2_st_ss(&prim->x3, xy[mp[3]]);

			d2_st_b4(&prim->r0, plotContext.colour);
			d2_st_b4(&prim->r1, plotContext.colour);
			d2_st_b4(&prim->r2, plotContext.colour);
			d2_st_b4(&prim->r3, plotContext.colour);

			SVECTOR tmpPos;
			u_int *cols[4] = { (u_int *)&prim->r0, (u_int *)&prim->r1, (u_int *)&prim->r2, (u_int *)&prim->r3 };
			for (int k = 0; k < 4; k++)
			{
				tmpPos.vx = cam[mp[k]][0]; tmpPos.vy = cam[mp[k]][1]; tmpPos.vz = cam[mp[k]][2]; tmpPos.pad = 0;
				GetDLightLevel(&tmpPos, cols[k]);
			}
			setPolyGT4(prim);

			*(ushort *)&prim->u0 = (*VSP)[index][0].uv.val;
			*(ushort *)&prim->u1 = (*VSP)[index][1].uv.val;
			*(ushort *)&prim->u2 = (*VSP)[index][2].uv.val;
			*(ushort *)&prim->u3 = (*VSP)[index][3].uv.val;

			prim->clut = pc->clut;
			prim->tpage = pc->tpage;
			addPrim(pc->ot + (zz >> 1), prim);
			prim++;
		}
	}
	pc->primptr = (char *)prim;
}
#endif

// ---------------------------------------------------------------- predios
#ifdef D2_ZBUFFER
// faixa, calcada ou remendo deitado no chao (todos os vertices rentes ao solo do modelo): coplanar com o chao, grava Z sem testar
static inline bool z_flat(const SVECTOR *v, const PL_POLYFT4 *p)
{
#define D2_LOWV(i) ((unsigned)(v[i].vy + 48) <= 96u)
	return D2_LOWV(p->v0) && D2_LOWV(p->v1) && D2_LOWV(p->v2) && D2_LOWV(p->v3);
}
#define D2_ZFLAT(model, polys, prim) do { if ((prim)->code == D2_GROUND_CODE && z_flat(GET_MODEL_DATA(SVECTOR, model, vertices), polys)) (prim)->tpage |= 0x8000; } while (0)
#else
#define D2_ZFLAT(model, polys, prim) do {} while (0)
#endif
#ifdef D2_DIST_BAL
extern "C" uint32_t d2_rdp_clut_avg(int clut);
#endif
void PlotBuildingModel(MODEL *model, int rot, _pct *pc)
{
	int Z, r, i;
	PL_POLYFT4 *polys;
	u_char ptype;
	POLY_FT4 *prims;
	int combo;

	vc_begin(GET_MODEL_DATA(SVECTOR, model, vertices));
	polys = GET_MODEL_DATA(PL_POLYFT4, model, poly_block);
	combo = combointensity;
	ConvertPolygonTypes(model, pc);
	r = (rot >> 3) * 4;
#if defined(D2_DIST_BAL) && defined(D2_FLAT_DIST)   // opt-in: predios distantes sem textura (rejeitado visualmente)
	const bool far = (int)(s_vcCam0.tz >> 12) > D2_FLAT_DIST;   // profundidade do predio (translacao ja na camera)
#endif

	i = model->num_polys;
	while (i-- > 0)
	{
		ptype = polys->id & 31;
		if (ptype != 11 && ptype != 21 && ptype != 23)
		{
			polys = (PL_POLYFT4 *)((char *)polys + pc->polySizes[ptype]);
			continue;
		}
		const VCEnt *A = vc_get(polys->v0), *B = vc_get(polys->v1), *C = vc_get(polys->v3);
		const int opz = vc_nclip(A->xy, B->xy, C->xy);

		if (ptype == 21)
			pc->colour = combo & 0x2ffffff | 0x2c000000;
		else
			pc->colour = pc->f4colourTable[r - polys->th & 31];

		const VCEnt *D;
		if (opz > 0 && (D = vc_get(polys->v2), !VC_OFF4(A->xy, B->xy, C->xy, D->xy)))
		{
			pc->tpage = (*pc->ptexture_pages)[polys->texture_set];
			pc->clut = (*pc->ptexture_cluts)[polys->texture_set][polys->texture_id];
#if defined(D2_DIST_BAL) && defined(D2_FLAT_DIST)
			if (far)
			{   // nivel mais distante: face sem textura, cor = media da paleta x cor da face / 128 (a modulacao do PS1)
				const uint32_t avg = d2_rdp_clut_avg(pc->clut), c = pc->colour;
				unsigned int fr = ((avg & 255) * (c & 255)) >> 7, fg = (((avg >> 8) & 255) * ((c >> 8) & 255)) >> 7, fb = (((avg >> 16) & 255) * ((c >> 16) & 255)) >> 7;
				if (fr > 255) fr = 255; if (fg > 255) fg = 255; if (fb > 255) fb = 255;
				POLY_F4 *pf = (POLY_F4 *)pc->primptr;
				setlen(pf, 5); setcode(pf, 0xE8);
				pf->r0 = (u_char)fr; pf->g0 = (u_char)fg; pf->b0 = (u_char)fb;
				d2_st_ss(&pf->x0, A->xy);
				d2_st_ss(&pf->x1, B->xy);
				d2_st_ss(&pf->x2, C->xy);
				d2_st_ss(&pf->x3, D->xy);
				Z = vc_avsz4(A->z, B->z, C->z, D->z);
				addPrim(pc->ot + (Z >> 1), pf);
				pc->primptr += sizeof(POLY_F4);
				polys = (PL_POLYFT4 *)((char *)polys + pc->polySizes[ptype]);
				continue;
			}
#endif

			prims = (POLY_FT4 *)pc->primptr;
			prim_ahead(prims);
			d2n_set_ft4(prims);
			d2_st_b4(&prims->r0, pc->colour);

			d2_st_ss(&prims->x0, A->xy);
			d2_st_ss(&prims->x1, B->xy);
			d2_st_ss(&prims->x2, C->xy);
			d2_st_ss(&prims->x3, D->xy);
			Z = vc_avsz4(A->z, B->z, C->z, D->z);

			prims->tpage = D2_FAT | pc->tpage;
			prims->clut = pc->clut;

			ushort uv0, uv1, uv2, uv3;
			if (ptype == 23)
			{
				POLYGT4 *pgt4 = (POLYGT4 *)polys;
				uv0 = *(ushort *)&pgt4->uv0; uv1 = *(ushort *)&pgt4->uv1; uv2 = *(ushort *)&pgt4->uv2; uv3 = *(ushort *)&pgt4->uv3;
			}
			else
			{
				uv0 = *(ushort *)&polys->uv0; uv1 = *(ushort *)&polys->uv1; uv2 = *(ushort *)&polys->uv2; uv3 = *(ushort *)&polys->uv3;
			}

			*(ushort *)&prims->u0 = uv0;
			*(ushort *)&prims->u1 = uv1;
			*(ushort *)&prims->u2 = uv3;
			*(ushort *)&prims->u3 = uv2;

			#ifdef D2_WORLD_PERSP
			const int wb_ = d2_zmode ? ground_packetq(prims, pc, A, B, C, D) : (int)sizeof(POLY_FT4);
				D2_ZFLAT(model, polys, prims);
			#else
			const int wb_ = sizeof(POLY_FT4);
			#endif
			addPrim(pc->ot + (Z >> 1), prims);
			pc->primptr += wb_;
		}
		polys = (PL_POLYFT4 *)((char *)polys + pc->polySizes[ptype]);
	}
}

void PlotBuildingModelSubdivNxN(MODEL *model, int rot, _pct *pc, int n)
{
	int Z, r, i;
	int diff, minZ, maxZ;
	PL_POLYFT4 *polys;
	u_char ptype;
	POLY_FT4 *prims;
	SVECTOR *srcVerts;
	int combo;
	MVERTEX5x5 subdiVerts;

	srcVerts = GET_MODEL_DATA(SVECTOR, model, vertices);
	vc_begin(srcVerts);
	polys = GET_MODEL_DATA(PL_POLYFT4, model, poly_block);
	combo = combointensity;
	ConvertPolygonTypes(model, pc);
	r = (rot >> 3) * 4;

	i = model->num_polys;
	while (i-- > 0)
	{
		ptype = polys->id & 31;
		if (ptype != 11 && ptype != 21 && ptype != 23)
		{
			polys = (PL_POLYFT4 *)((char *)polys + pc->polySizes[ptype]);
			continue;
		}
		const VCEnt *A = vc_get(polys->v0), *B = vc_get(polys->v1), *C = vc_get(polys->v3);
		const int opz = vc_nclip(A->xy, B->xy, C->xy);

		if (ptype == 21)
			pc->colour = combo & 0x2ffffffU | 0x2c000000;
		else
			pc->colour = pc->f4colourTable[r - polys->th & 31];

		if (opz > 0)
		{
			pc->scribble[0] = A->z; pc->scribble[1] = B->z; pc->scribble[2] = C->z;

			pc->tpage = (*pc->ptexture_pages)[polys->texture_set];
			pc->clut = (*pc->ptexture_cluts)[polys->texture_set][polys->texture_id];

			minZ = pc->scribble[2];
			if (pc->scribble[1] < minZ) minZ = pc->scribble[1];
			if (pc->scribble[0] < minZ) minZ = pc->scribble[0];

			maxZ = pc->scribble[2];
			if (maxZ < pc->scribble[1]) maxZ = pc->scribble[1];

			diff = maxZ - minZ;
			if (maxZ < pc->scribble[0]) diff = pc->scribble[0] - minZ;

			ushort uv0, uv1, uv2, uv3;
			if (ptype == 23)
			{
				POLYGT4 *pgt4 = (POLYGT4 *)polys;
				uv0 = *(ushort *)&pgt4->uv0; uv1 = *(ushort *)&pgt4->uv1; uv2 = *(ushort *)&pgt4->uv2; uv3 = *(ushort *)&pgt4->uv3;
			}
			else
			{
				uv0 = *(ushort *)&polys->uv0; uv1 = *(ushort *)&polys->uv1; uv2 = *(ushort *)&polys->uv2; uv3 = *(ushort *)&polys->uv3;
			}

			if (n == 0 || diff << 2 <= minZ - 350)
			{
				const VCEnt *D = vc_get(polys->v2);
				if (VC_OFF4(A->xy, B->xy, C->xy, D->xy)) { polys = (PL_POLYFT4 *)((char *)polys + pc->polySizes[ptype]); continue; }
				prims = (POLY_FT4 *)pc->primptr;
				prim_ahead(prims);
				d2n_set_ft4(prims);
				d2_st_b4(&prims->r0, pc->colour);

				d2_st_ss(&prims->x0, A->xy);
				d2_st_ss(&prims->x1, B->xy);
				d2_st_ss(&prims->x2, C->xy);
				d2_st_ss(&prims->x3, D->xy);
				Z = vc_avsz4(A->z, B->z, C->z, D->z);

				prims->tpage = D2_FAT | pc->tpage;
				prims->clut = pc->clut;

				*(ushort *)&prims->u0 = uv0;
				*(ushort *)&prims->u1 = uv1;
				*(ushort *)&prims->u2 = uv3;
				*(ushort *)&prims->u3 = uv2;

				#ifdef D2_WORLD_PERSP
				const int wb_ = d2_zmode ? ground_packetq(prims, pc, A, B, C, D) : (int)sizeof(POLY_FT4);
				D2_ZFLAT(model, polys, prims);
				#else
				const int wb_ = sizeof(POLY_FT4);
				#endif
				addPrim(pc->ot + (Z >> 1), prims);
				pc->primptr += wb_;
			}
			else
			{
				int sub = n;
				if (n == 1)
				{
					if (minZ - 150 < (diff << 1)) sub = 4;
					else sub = 2;
				}

				copyVector(&subdiVerts.verts[0][0], &srcVerts[polys->v0]);
				subdiVerts.verts[0][0].uv.val = uv0;
				copyVector(&subdiVerts.verts[0][1], &srcVerts[polys->v1]);
				subdiVerts.verts[0][1].uv.val = uv1;
				copyVector(&subdiVerts.verts[0][2], &srcVerts[polys->v3]);
				subdiVerts.verts[0][2].uv.val = uv3;
				copyVector(&subdiVerts.verts[0][3], &srcVerts[polys->v2]);
				subdiVerts.verts[0][3].uv.val = uv2;

				makeMesh((MVERTEX(*)[5][5])subdiVerts.verts, sub, sub);
#ifdef D2_TEST_BUILDING_CACHE
				const VCEnt *corners[] = { A, B, vc_get(polys->v2), C };
				draw_mesh(&subdiVerts.verts, sub, pc, corners);
#else
				drawMesh((MVERTEX(*)[5][5])subdiVerts.verts, sub, sub, pc);
#endif
			}
		}
		polys = (PL_POLYFT4 *)((char *)polys + pc->polySizes[ptype]);
	}
}


// PlotModelSubdivNxN (objetos de cenario/pedestres/etc. com subdivisao): mesmo cache de projecao dos predios, sem passar pelos
// registradores LDV3/RTPT/NCLIP/STOPZ/STSZ3/AVSZ4 do modelo. Mesma ordem de efeitos sobre _pct (colour, scribble, tpage, clut).
void PlotModelSubdivNxN(MODEL *model, int rot, _pct *pc, int n)
{
	int Z, r, pr, nr, opz;
	int diff, minZ, maxZ;
	PL_POLYFT4 *polys;
	u_char ptype;
	POLY_FT4 *prims;
	SVECTOR *srcVerts;
	int combo;
	MVERTEX5x5 subdiVerts;

	ConvertPolygonTypes(model, pc);
	srcVerts = GET_MODEL_DATA(SVECTOR, model, vertices);
	vc_begin(srcVerts);
	polys = GET_MODEL_DATA(PL_POLYFT4, model, poly_block);
	combo = combointensity;
	pr = (rot >> 3) * 4;
	nr = ((rot + 32 & 63) >> 3) * 4;
	if (pc->flags & PLOT_TRANSPARENT) combo |= 0x2000000;

	int i = model->num_polys;
	while (i > 0)
	{
		ptype = polys->id & 31;
		if (ptype != 11 && ptype != 21 && ptype != 23)
		{
			polys = (PL_POLYFT4 *)((char *)polys + pc->polySizes[ptype]);
			i--;
			continue;
		}
		const VCEnt *A = vc_get(polys->v0), *B = vc_get(polys->v1), *C = vc_get(polys->v3);
		opz = vc_nclip(A->xy, B->xy, C->xy);
		r = pr;
		if (pc->flags & (PLOT_INV_CULL | PLOT_NO_CULL))
		{
			if (opz < 0) r = nr;
			if (pc->flags & PLOT_NO_CULL) opz = 1;
			else opz = -opz;
		}

		if (ptype == 21 || (pc->flags & PLOT_NO_SHADE))
			pc->colour = combo & 0x2ffffffU | 0x2c000000;
		else
			pc->colour = pc->f4colourTable[r - polys->th & 31];

		if (opz > 0)
		{
			pc->scribble[0] = A->z; pc->scribble[1] = B->z; pc->scribble[2] = C->z;
			pc->tpage = (*pc->ptexture_pages)[polys->texture_set];
			if ((pc->flags & PLOT_CUSTOM_PALETTE) == 0)
				pc->clut = (*pc->ptexture_cluts)[polys->texture_set][polys->texture_id];

			minZ = pc->scribble[2];
			if (pc->scribble[1] < minZ) minZ = pc->scribble[1];
			if (pc->scribble[0] < minZ) minZ = pc->scribble[0];
			maxZ = pc->scribble[2];
			if (maxZ < pc->scribble[1]) maxZ = pc->scribble[1];
			diff = maxZ - minZ;
			if (maxZ < pc->scribble[0]) diff = pc->scribble[0] - minZ;

			ushort uv0, uv1, uv2, uv3;
			if (ptype == 23)
			{
				POLYGT4 *pgt4 = (POLYGT4 *)polys;
				uv0 = *(ushort *)&pgt4->uv0; uv1 = *(ushort *)&pgt4->uv1; uv2 = *(ushort *)&pgt4->uv2; uv3 = *(ushort *)&pgt4->uv3;
			}
			else
			{
				uv0 = *(ushort *)&polys->uv0; uv1 = *(ushort *)&polys->uv1; uv2 = *(ushort *)&polys->uv2; uv3 = *(ushort *)&polys->uv3;
			}

			if (n == 0 || diff << 2 <= minZ - 350)
			{
				const VCEnt *D = vc_get(polys->v2);
				prims = (POLY_FT4 *)pc->primptr;
				d2n_set_ft4(prims);
				d2_st_b4(&prims->r0, pc->colour);
				d2_st_ss(&prims->x0, A->xy);
				d2_st_ss(&prims->x1, B->xy);
				d2_st_ss(&prims->x2, C->xy);
				d2_st_ss(&prims->x3, D->xy);
				Z = vc_avsz4(A->z, B->z, C->z, D->z);
				prims->tpage = D2_FAT | pc->tpage;
				prims->clut = pc->clut;
				*(ushort *)&prims->u0 = uv0;
				*(ushort *)&prims->u1 = uv1;
				*(ushort *)&prims->u2 = uv3;
				*(ushort *)&prims->u3 = uv2;
				#ifdef D2_WORLD_PERSP
				const int wb_ = d2_zmode ? ground_packetq(prims, pc, A, B, C, D) : (int)sizeof(POLY_FT4);
				D2_ZFLAT(model, polys, prims);
				#else
				const int wb_ = sizeof(POLY_FT4);
				#endif
				addPrim(pc->ot + (Z >> 1), prims);
				pc->primptr += wb_;
			}
			else
			{
				r = n;
				if (n == 1) r = (minZ - 150 < (diff << 1)) ? 4 : 2;
				copyVector(&subdiVerts.verts[0][0], &srcVerts[polys->v0]);
				subdiVerts.verts[0][0].uv.val = uv0;
				copyVector(&subdiVerts.verts[0][1], &srcVerts[polys->v1]);
				subdiVerts.verts[0][1].uv.val = uv1;
				copyVector(&subdiVerts.verts[0][2], &srcVerts[polys->v3]);
				subdiVerts.verts[0][2].uv.val = uv3;
				copyVector(&subdiVerts.verts[0][3], &srcVerts[polys->v2]);
				subdiVerts.verts[0][3].uv.val = uv2;
				makeMesh((MVERTEX(*)[5][5])subdiVerts.verts, r, r);
				drawMesh((MVERTEX(*)[5][5])subdiVerts.verts, r, r, pc);
			}
		}
		polys = (PL_POLYFT4 *)((char *)polys + pc->polySizes[ptype]);
		i--;
	}
}
