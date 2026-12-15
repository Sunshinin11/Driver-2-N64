// Medicao por fase do quadro (so em builds de log, D2_LOG=1). Tempo exclusivo: cada tick do CP0 vai para a fase
// mais interna ativa; o que nao esta em nenhuma fase cai em D2PH_OUTROS (construcao da OT, camera, resto do motor).
// Na ROM de jogar (D2_LOG=0) tudo vira nada.
#ifndef D2_PHASE_H
#define D2_PHASE_H
// bancada parada (D2_BENCH_IDLE): histograma do trabalho de cada quadro (sys_n64.c d2_fw_frame), sempre ligado nessas ROMs de medicao
#if defined(D2_BENCH_IDLE) && !defined(D2_DIAG_FRAMEWORK)
#define D2_DIAG_FRAMEWORK
#endif
#ifdef __cplusplus
extern "C" {
#endif
enum { D2PH_OUTROS = 0, D2PH_LOGICA, D2PH_DISPATCH, D2PH_WAIT_RDP, D2PH_PACE, D2PH_VBLCB, D2PH_AUDIO, D2PH_N };
#if D2_LOG
extern unsigned int d2_ph_acc[D2PH_N];
extern int d2_ph_stack[8], d2_ph_sp;
extern unsigned int d2_ph_t;
static inline unsigned int d2_ph_now(void) { unsigned int c; __asm__ volatile("mfc0 %0,$9" : "=r"(c)); return c; }
static inline void d2_ph_push(int id)
{
    const unsigned int t = d2_ph_now();
    d2_ph_acc[d2_ph_stack[d2_ph_sp]] += t - d2_ph_t; d2_ph_t = t;
    if (d2_ph_sp < 7) d2_ph_stack[++d2_ph_sp] = id;
}
static inline void d2_ph_pop(void)
{
    const unsigned int t = d2_ph_now();
    d2_ph_acc[d2_ph_stack[d2_ph_sp]] += t - d2_ph_t; d2_ph_t = t;
    if (d2_ph_sp > 0) d2_ph_sp--;
}
#else
static inline void d2_ph_push(int id) { (void)id; }
static inline void d2_ph_pop(void) {}
#endif
#ifdef __cplusplus
}
#endif
#endif
