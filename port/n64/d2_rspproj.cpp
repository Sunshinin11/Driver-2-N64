// Driver 2 N64 - envio da projecao dos predios ao RSP (D2_RSP_PROJ). Microcodigo em rsp_d2vp.S.
// Fica fora de d2_vtxcache.cpp porque os cabecalhos do motor (PsyCross) colidem com os da libdragon.
#include <libdragon.h>
#include <stdint.h>

DEFINE_RSP_UCODE(rsp_d2vp);
static uint32_t s_ovl;
static rspq_syncpoint_t s_sp[4];

enum { D2VP_CMD_SET_PROJ = 0, D2VP_CMD_PROJ = 1 };

extern "C" void d2_rspvp_setproj(uint32_t hw, uint32_t ofx, uint32_t ofy)
{
	if (!s_ovl) s_ovl = rspq_overlay_register(&rsp_d2vp);
	rspq_write(s_ovl, D2VP_CMD_SET_PROJ, 0, hw, ofx, ofy);
}

// row: 3 linhas de 8 meias-palavras (ver rsp_d2vp.S)
extern "C" void d2_rspvp_cmd(const void *src, int n, void *out, const uint16_t *row)
{
	const uint32_t *w = (const uint32_t *)row;
	rspq_write(s_ovl, D2VP_CMD_PROJ, (uint32_t)n, PhysicalAddr(src), PhysicalAddr(out), 0x8000,
		w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7], w[8], w[9], w[10], w[11]);
}

// um ponto de sincronizacao por grupo de pedidos: cada grupo espera so pelos seus
extern "C" void d2_rspvp_mark(int g) { s_sp[g] = rspq_syncpoint_new(); rspq_flush(); }
extern "C" void d2_rspvp_wait(int g) { rspq_syncpoint_wait(s_sp[g]); }

// faixas alinhadas a linha de cache (16 bytes)
extern "C" void d2_rspvp_wb(const void *p, int bytes)
{
	const uintptr_t a = (uintptr_t)p & ~(uintptr_t)15, b = ((uintptr_t)p + bytes + 15) & ~(uintptr_t)15;
	data_cache_hit_writeback((const void *)a, b - a);
}
extern "C" void d2_rspvp_inv(void *p, int bytes) { data_cache_hit_invalidate(p, (unsigned long)bytes); }
