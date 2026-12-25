// Driver 2 N64 - envio da projecao dos predios ao RSP (D2_RSP_PROJ). Microcodigo em rsp_d2vp.S.
// Fica fora de d2_vtxcache.cpp porque os cabecalhos do motor (PsyCross) colidem com os da libdragon.
#include <libdragon.h>
#include <rspq_constants.h>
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

// Espera do RSP que se recupera sozinha. A libdragon conta uma interrupcao por ponto de sincronizacao; ha emuladores que perdem uma delas (ou o
// aviso de comandos novos) e a conta nunca mais fecha: o RSP fica parado, sem nada na fila, e o jogo espera ate a tela "wait loop timed out".
// Aqui: se o RSP continua parado e sem nada pendente depois de varios avisos, ele ja leu a fila inteira, logo todo ponto pedido ja passou.
// No console o laco sai pela conta normal e nada disto roda. Entra no lugar das funcoes da libdragon pelo --wrap do ligador (Makefile.d2)
extern "C" {
extern volatile int __rspq_syncpoints_done[4];
void __real_rspq_syncpoint_wait(rspq_syncpoint_t id);
void __real_rspq_wait(void);
void __wrap_rspq_syncpoint_wait(rspq_syncpoint_t id)
{
	if (rspq_syncpoint_check(id)) return;
	if (get_interrupts_state() == INTERRUPTS_ENABLED)
	{
		rspq_flush();
		const uint32_t t0 = TICKS_READ(); uint32_t tn = t0 + TICKS_FROM_MS(2); int idle = 0, lost = 0;
		while (!rspq_syncpoint_check(id) && TICKS_BEFORE(TICKS_READ(), t0 + TICKS_FROM_MS(150)))
		{
			if (TICKS_BEFORE(TICKS_READ(), tn)) continue;
			tn = TICKS_READ() + TICKS_FROM_MS(2);
			const uint32_t st = *SP_STATUS, stop = SP_STATUS_HALTED | SP_STATUS_BROKE;
			if (*(volatile uint32_t *)0xA4300008 & 1) { idle = lost = 0; continue; }             // interrupcao do RSP a caminho
			if (st & SP_STATUS_SIG_SYNCPOINT)
			{   // ponto marcado, mas sem interrupcao: conta aqui
				idle = 0; if (++lost < 5) continue;
				disable_interrupts();
				if (*SP_STATUS & SP_STATUS_SIG_SYNCPOINT) { ++__rspq_syncpoints_done[0]; data_cache_hit_writeback(&__rspq_syncpoints_done[0], 4); MEMORY_BARRIER(); *SP_STATUS = SP_WSTATUS_CLEAR_SIG_SYNCPOINT; }
				enable_interrupts(); lost = 0; continue;
			}
			lost = 0;
			if ((st & stop) != stop) { idle = 0; continue; }
			if (st & SP_STATUS_SIG_MORE) idle = 0; else idle++;       // dormiu com aviso pendente: so acorda de novo
			if (idle < 5) { rspq_flush(); continue; }
			disable_interrupts();
			rspq_syncpoint_t last = id;
			for (rspq_syncpoint_t q : s_sp) if (q - last > 0) last = q;
			if (!rspq_syncpoint_check(last)) { __rspq_syncpoints_done[0] = last; data_cache_hit_writeback(&__rspq_syncpoints_done[0], 4); }
			enable_interrupts();
			return;
		}
	}
	__real_rspq_syncpoint_wait(id);
}
void __wrap_rspq_wait(void) { __wrap_rspq_syncpoint_wait(rspq_syncpoint_new()); __real_rspq_wait(); }
}

// faixas alinhadas a linha de cache (16 bytes)
extern "C" void d2_rspvp_wb(const void *p, int bytes)
{
	const uintptr_t a = (uintptr_t)p & ~(uintptr_t)15, b = ((uintptr_t)p + bytes + 15) & ~(uintptr_t)15;
	data_cache_hit_writeback((const void *)a, b - a);
}
extern "C" void d2_rspvp_inv(void *p, int bytes) { data_cache_hit_invalidate(p, (unsigned long)bytes); }
