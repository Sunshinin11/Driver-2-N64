#include <libdragon.h>
#include <fmv.h>
#include <h264.h>
#include <malloc.h>
#include <rspq_constants.h>
#include <stdio.h>
#include <stdlib.h>
#include "C/fmvplay.h"

#if D2_LOG
static int s_fmvDrawn, s_fmvLast;   // medicao: quadros desenhados x ultimo quadro do video (a diferenca foi pulada para manter o sincronismo)
#endif
static void CheckSkip(void *ctx, int frame_idx, float time_sec, fmv_control_t *control)
{
    bool *skip = static_cast<bool *>(ctx);
#if D2_LOG
    s_fmvDrawn++; s_fmvLast = frame_idx;
#else
    (void)frame_idx;
#endif
#ifdef D2_TEST_FMV
#ifndef D2_TEST_FMV_SEG
#define D2_TEST_FMV_SEG 4.0f
#endif
    if (time_sec > D2_TEST_FMV_SEG) { control->stop(control); return; }   // teste: toca ~D2_TEST_FMV_SEG s de cada video
#else
    (void)time_sec;
#endif
    joypad_poll();
    if (joypad_get_buttons_pressed(JOYPAD_PORT_1).start) {
        *skip = true;
        control->stop(control);
    }
}

// Fila do RSP durante os videos. O decodificador H.264 da libdragon guarda os coeficientes de cada macrobloco num rodizio de 128 posicoes
// (NUM_PARALLEL_MACROBLOCKS) e reaproveita a posicao sem conferir se o RSP ja leu: ele conta com a fila padrao, de 2 x 0x200 palavras, que nao
// deixa o RSP atrasar tanto. A nossa tem 2 x 0x1000 (tools/libdragon_rspq.sh) e cabe um quadro inteiro (220 macroblocos): no console, onde o
// RSP atrasa mais que no emulador, a CPU escrevia por cima e o jogo parava com "RSP ASSERTION FAILED (0xaf00)". So os videos usam o tamanho padrao.
extern "C" {
    struct d2_rspq_ctx { void *buffers[2]; int buf_size, buf_idx; };       // comeco de rspq_ctx_t (rspq.c)
    extern struct d2_rspq_ctx *rspq_ctx;
    void rspq_next_buffer(void);
}
static void d2_rspq_limit(bool video)
{
    enum { FULL = RSPQ_DRAM_LOWPRI_BUFFER_SIZE, STD = 0x200 };
    if (FULL <= STD) return;                                               // libdragon sem a fila maior: nada a fazer
    rspq_wait();
    const int from = video ? FULL : STD;
    assertf(rspq_ctx && rspq_ctx->buf_size == from, "rspq: fila de %d palavras, esperava %d", rspq_ctx ? rspq_ctx->buf_size : -1, from);
    if (video) { rspq_next_buffer(); rspq_wait(); }      // vai para o comeco do outro buffer: o atual pode estar cheio alem do tamanho menor
    rspq_ctx->buf_size = video ? STD : FULL;
    rspq_next_buffer();                                                    // o buffer atual ainda tem o limite antigo
    rspq_wait();
}

extern "C" void d2_video_ram_release(void);
int FMV_main(RENDER_ARGS *args)
{
    d2_video_ram_release();   // o decodificador precisa da RAM das telas de 640x480 (titulo e menu) e do Z
    static bool registered;
    bool skip = false;
    bool audio_started = false;
    for (unsigned i = 0; i < args->nRenders && i < 4 && !skip; ++i) {
        char path[32];
        snprintf(path, sizeof(path), "/FMV64/R%02u.h264", (unsigned)args->Args[i].render);
        if (!dfs_rom_addr(path))
            continue;

        if (!registered) {
            video_register_codec(&h264_codec);
            registered = true;
        }
        if (!audio_started) {
            rspq_wait();
            audio_init(32000, 4);
            mixer_init(1);
            wav64_init_compression(2);   /* audio dos videos em ULC */
            audio_started = true;
        }
        char rom_path[40];
        snprintf(rom_path, sizeof(rom_path), "rom:%s", path);
        fmv_parms_t options = {};
        options.disable_display_init = true;
        options.disable_subtitles = !args->subtitle;
        options.decode_ahead_pics = 1;
        options.osd_callback = CheckSkip;
        options.osd_ctx = &skip;
#if D2_LOG
        { struct mallinfo mi = mallinfo(); debugf("[fmv] heap usado=%d livre_na_arena=%d\n", (int)mi.uordblks, (int)mi.fordblks); }
        s_fmvDrawn = 0; s_fmvLast = 0;
        const unsigned t0 = (unsigned)get_ticks();
#endif
        d2_rspq_limit(true);
        fmv_play(rom_path, &options);
        d2_rspq_limit(false);
#if D2_LOG
        debugf("[fmv] id=%u desenhados=%d ultimo=%d pulados=%d ms=%u\n", (unsigned)args->Args[i].render, s_fmvDrawn, s_fmvLast,
               s_fmvLast + 1 - s_fmvDrawn, (unsigned)(((unsigned)get_ticks() - t0) / 46875u));
#endif
    }

    if (audio_started) {
        mixer_close();
        audio_close();
    }
    return skip;
}
