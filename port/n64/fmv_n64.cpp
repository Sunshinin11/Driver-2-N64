#include <libdragon.h>
#include <fmv.h>
#include <mpeg1.h>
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

int FMV_main(RENDER_ARGS *args)
{
    static bool registered;
    bool skip = false;
    bool audio_started = false;
    for (unsigned i = 0; i < args->nRenders && i < 4 && !skip; ++i) {
        char path[32];
        snprintf(path, sizeof(path), "/FMV64/R%02u.m1v", (unsigned)args->Args[i].render);
        if (!dfs_rom_addr(path))
            continue;

        if (!registered) {
            video_register_codec(&mpeg1_codec);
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
        s_fmvDrawn = 0; s_fmvLast = 0;
        const unsigned t0 = (unsigned)get_ticks();
#endif
        fmv_play(rom_path, &options);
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
