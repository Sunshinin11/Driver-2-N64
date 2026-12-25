// ROM de jogar: nenhuma telemetria. Fora dos builds de medicao, debugf some na compilacao (argumentos inclusive) e os relatorios
// periodicos (tempo por quadro, heap, contadores) nem entram. Incluido por -include em todo arquivo de port/n64 (Makefile.d2).
#pragma once
#if !D2_LOG && !defined(D2_MEAS) && !defined(D2_BENCH_IDLE) && !defined(D2_BENCH_ROUTE) && !defined(D2_DIAG_TROCA) && !defined(D2_STATE_HASH) && \
    !defined(D2_RSP_PROJ_LOG) && !defined(D2_VP_CHECK) && !defined(D2_CAM_CHECK) && !defined(D2_TEX_STATS) && !defined(D2_RDPQ_VALIDATE)
#define D2_QUIET 1
#ifdef __cplusplus
extern "C" {
#endif
#include <debug.h>
#ifdef __cplusplus
}
#endif
#undef debugf
#define debugf(...) ((void)0)
#endif
