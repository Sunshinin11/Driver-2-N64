// Backend N64 da camada PsyX (substitui o OpenGL/SDL do PC). Etapa E1b: VRAM do PS1 em RDRAM, tempo, controle e
// o "contrato" de render (GR_*) ainda vazio - o desenho com o RDP entra na etapa E4.
#include "psx/types.h"
#include "psx/libgte.h"
#include "psx/libgpu.h"
#include "psx/libspu.h"
#include "PsyX/PsyX_public.h"
#include "PsyX/PsyX_globals.h"
#include "PsyX/PsyX_render.h"
#include "../redriver2/src_rebuild/PsyCross/src/audio/PsyX_SPUAL.h"
#include "d2_vram.h"
#include "C/xaplay.h"
#include <libdragon.h>
#include <malloc.h>
#include <wav64.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

extern int gMasterVolume;

extern "C" {
// --- ponte libdragon (sys_n64.c)
void d2_sys_init(void);
int  d2_sys_vbl_count(void);
void d2_sys_set_vbl_cb(void (*f)(void));
void d2_sys_pump_vbl_cb(void);
void d2_sys_wait_vbl_until(int target);

// --- estado de sistema (era PsyX_main.cpp)
unsigned int g_swapTime;
int g_vmode = 0;                 // 0 = NTSC
int g_activeKeyboardControllers;
int g_windowWidth = 320, g_windowHeight = 240;
int g_dbg_wireframeMode, g_dbg_texturelessMode;

void d2_vram_touch(int x, int y, int w, int h);
int PsyX_Sys_GetVBlankCount() { return d2_sys_vbl_count(); }
int PsyX_Sys_SetVMode(int mode) { int old = g_vmode; g_vmode = mode; return old; }

extern "C" void d2_sys_present(const char *who);
void PsyX_WaitForTimestep(int count)
{
    d2_sys_present("vsync");
    static int last;
    int now = d2_sys_vbl_count();
    if (last == 0 || now - last > 8) last = now;      // primeira chamada ou atraso grande: nao tenta "recuperar"
    d2_sys_wait_vbl_until(last + count);
    last = d2_sys_vbl_count() > last + count ? d2_sys_vbl_count() : last + count;
}
void PsyX_EnableSwapInterval(int enable) { (void)enable; }
void PsyX_SetSwapInterval(int interval) { (void)interval; }
void PsyX_GetScreenSize(int *w, int *h) { *w = 320; *h = 240; }
void PsyX_GetPSXWidescreenMappedViewport(struct _RECT16 *r) { r->x = 0; r->y = 0; r->w = 320; r->h = 240; }
void PsyX_SetCursorPosition(int x, int y) { (void)x; (void)y; }
void PsyX_SetCursorRelative(int enable) { (void)enable; }

// --- VRAM de textura (ver d2_vram.h): metade esquerda no formato do PS1, metade direita ja no formato do RDP
#define VRAM_W 1024
#define VRAM_H 512
unsigned short d2_vramR[512 * 512] __attribute__((aligned(64)));
unsigned short d2_vramLc[D2_LC_W * 512] __attribute__((aligned(64)));
unsigned short *d2_vramFb;
unsigned short *d2_fb_get(void)
{
    if (!d2_vramFb) { d2_vramFb = (unsigned short *)memalign(64, 320 * 512 * 2); memset(d2_vramFb, 0, 320 * 512 * 2); data_cache_hit_writeback_invalidate(d2_vramFb, 320 * 512 * 2); debugf("[vram] x<320 recebeu dado: area de framebuffer alocada (320 KB)\n"); }
    return d2_vramFb;
}

#ifdef D2_FBTRIP
extern "C" { int d2_fbtrip_n; } static int s_fbc[3], s_fbl[3];
extern "C" void d2_fbtrip(const char *k, int x, int y, unsigned v)
{
    const int i = k[0] == 'R' ? 0 : k[0] == 'W' ? 1 : 2; s_fbc[i]++;
    if (s_fbl[i] < 12 && (i == 1 || s_fbc[i] == 1 || (s_fbc[i] % 4096) == 0)) { s_fbl[i]++; debugf("FBTRIP %s x=%d y=%d v=%x n=%d\n", k, x, y, v, s_fbc[i]); }
}
#endif
unsigned short d2_clut_map[512 * 64];
unsigned short d2_clut_pool[D2_CLUT_MAX][16];
__attribute__((section(".bss.d2_hot"), aligned(16))) unsigned short d2_clut_cell[D2_CLUT_MAX];
int d2_clut_n, d2_clut_bad;
extern "C" void d2_clut_pos(unsigned int h, int *x, int *y) { d2_clut_xy(h, x, y); }
unsigned short d2_clut_h(int x, int y)
{
    const unsigned int cell = (unsigned int)(((y & 511) << 6) | ((x & 1023) >> 4));
    if (d2_clut_map[cell]) return d2_clut_map[cell];
    if (d2_clut_n >= D2_CLUT_MAX) { d2_clut_bad++; return (unsigned short)D2_CLUT_MAX; }
    const int cx = (int)(cell & 63) * 16, cy = (int)(cell >> 6);
    for (int i = 0; i < 16; i++) d2_clut_pool[d2_clut_n][i] = d2_vram_rd(cx + i, cy);   // o que ja estava na VRAM antes de virar paleta
    d2_clut_cell[d2_clut_n] = (unsigned short)cell;
    d2_clut_map[cell] = (unsigned short)(++d2_clut_n);
    return d2_clut_map[cell];
}

// o RDP le a metade direita por DMA: depois de escrever, leva as linhas de cache para a RDRAM
static void d2_vram_r_flush(int x, int y, int w, int h)
{
    if (x < D2_LC_X0 && d2_vramFb)
    {
        const int xe = x + w < D2_LC_X0 ? x + w : D2_LC_X0;
        for (int i = 0; i < h; i++)
            data_cache_hit_writeback(&d2_vramFb[((y + i) & 511) * D2_LC_X0 + x], (size_t)(xe - x) * 2);
    }
    if (x < 512 && x + w > D2_LC_X0)
    {
        const int xs = x < D2_LC_X0 ? D2_LC_X0 : x, xe = x + w < 512 ? x + w : 512;
        for (int i = 0; i < h; i++)
            data_cache_hit_writeback(&d2_vramLc[((y + i) & 511) * D2_LC_W + xs - D2_LC_X0], (size_t)(xe - xs) * 2);
    }
    if (x + w <= 512) return;
    const int x0 = x < 512 ? 512 : x;
    for (int i = 0; i < h; i++)
        data_cache_hit_writeback(&d2_vramR[(((y + i) & 511) << 9) + (x0 - 512)], (size_t)(x + w - x0) * 2);
}


#if D2_LOG
volatile uint32_t d2_vram_conv_ticks;
static inline uint32_t d2_c0(void) { uint32_t c; __asm__ volatile("mfc0 %0,$9" : "=r"(c)); return c; }
// A4: uso de cada faixa da VRAM sombra (16 colunas de 64 meias-palavras x 2 metades de 256 linhas): escritas e leituras.
// Faixa so escrita e nunca lida = copia que pode sair da RAM.
unsigned d2_vramUseW[32], d2_vramUseR[32];
void d2_vram_use(unsigned *a, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) return;
    for (int bx = (x & 1023) >> 6; bx <= ((x + w - 1) & 1023) >> 6 && bx < 16; bx++)
        for (int by = (y & 511) >> 8; by <= ((y + h - 1) & 511) >> 8 && by < 2; by++) a[by * 16 + bx]++;
}
struct D2ConvT { uint32_t t; D2ConvT() : t(d2_c0()) {} ~D2ConvT() { d2_vram_conv_ticks += d2_c0() - t; } };
#define D2_CONV_T D2ConvT d2ct_
#ifdef D2_TEX_STATS
#define D2_VUSE_W(x, y, w, h) d2_vram_use(d2_vramUseW, (x), (y), (w), (h))
#define D2_VUSE_R(x, y, w, h) d2_vram_use(d2_vramUseR, (x), (y), (w), (h))
#else
#define D2_VUSE_W(x, y, w, h) ((void)0)
#define D2_VUSE_R(x, y, w, h) ((void)0)
#endif
#else
#define D2_CONV_T
#define D2_VUSE_W(x, y, w, h) ((void)0)
#define D2_VUSE_R(x, y, w, h) ((void)0)
#endif
void GR_ClearVRAM(int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b)
{
    D2_VUSE_W(x, y, w, h);
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > VRAM_W) w = VRAM_W - x;
    if (y + h > VRAM_H) h = VRAM_H - y;
    if (w <= 0 || h <= 0) return;
    d2_vram_touch(x, y, w, h);
    d2_vram_r_barrier();
    const unsigned short v = r | (g << 5) | (b << 11);
    for (int i = 0; i < h; i++)
        for (int j = 0; j < w; j++) d2_vram_wr(x + j, y + i, v);
    d2_vram_r_flush(x, y, w, h);
}
void GR_CopyVRAM(unsigned short *src, int x, int y, int w, int h, int dst_x, int dst_y)
{
    D2_CONV_T;
    D2_VUSE_W(dst_x, dst_y, w, h);
    if (!src) D2_VUSE_R(x, y, w, h);
    const int stride = w;
    const bool ext = src != 0;
    // recorta o destino em VRAM; ajusta a origem junto
    if (dst_x < 0) { x -= dst_x; w += dst_x; dst_x = 0; }
    if (dst_y < 0) { y -= dst_y; h += dst_y; dst_y = 0; }
    if (dst_x + w > VRAM_W) w = VRAM_W - dst_x;
    if (dst_y + h > VRAM_H) h = VRAM_H - dst_y;
    if (w <= 0 || h <= 0) return;
    d2_vram_touch(dst_x, dst_y, w, h);
    d2_vram_r_barrier();
    if (ext) {
        // dados vindos da memoria do jogo estao no formato do PS1 (bytes little-endian): troca os bytes de cada palavra de 16 bits
        const unsigned short *s = src + x + y * stride;
        for (int i = 0; i < h; i++, s += stride)
            for (int j = 0; j < w; j++) { unsigned short v = s[j]; d2_vram_wr(dst_x + j, dst_y + i, (unsigned short)((v >> 8) | (v << 8))); }
    } else {
        // VRAM -> VRAM (MoveImage): uma linha por vez, via buffer (as regioes podem se sobrepor)
        unsigned short tmp[VRAM_W];
        for (int i = 0; i < h; i++) {
            for (int j = 0; j < w; j++) tmp[j] = d2_vram_rd(x + j, y + i);
            for (int j = 0; j < w; j++) d2_vram_wr(dst_x + j, dst_y + i, tmp[j]);
        }
    }
    d2_vram_r_flush(dst_x, dst_y, w, h);
}
// Upload de CORES (paletas e imagens de 16 bits): o jogo manda palavras do PS1, a VRAM guarda direto o RGBA5551 do RDP.
// Retorna 0 so se o retangulo sai da VRAM.
int GR_LoadColor(const unsigned short *src, int dst_x, int dst_y, int w, int h)
{
    D2_CONV_T;
    D2_VUSE_W(dst_x, dst_y, w, h);
    if (dst_x < 0 || dst_y < 0 || dst_x + w > VRAM_W || dst_y + h > VRAM_H) return 0;
    d2_vram_touch(dst_x, dst_y, w, h);
    for (int i = 0; i < h; i++, src += w)
    {
        const int y = dst_y + i;
        for (int j = 0; j < w; j++)
        {
            const int x = dst_x + j;
            if (j == 0 || (x & 15) == 0) d2_clut_h(x, y);
            d2_vram_wr(x, y, (unsigned short)((src[j] >> 8) | (src[j] << 8)));   // palavra do PS1 (bytes little-endian)
        }
    }
    return 1;
}
void GR_ReadVRAM(unsigned short *dst, int x, int y, int dst_w, int dst_h)
{
    D2_VUSE_R(x, y, dst_w, dst_h);
    if (x < 0 || y < 0 || x >= VRAM_W || y >= VRAM_H) return;
    int w = dst_w; if (x + w > VRAM_W) w = VRAM_W - x;
    for (int i = 0; i < dst_h && y + i < VRAM_H; i++, dst += dst_w)
        for (int j = 0; j < w; j++) { unsigned short v = d2_vram_rd(x + j, y + i); dst[j] = (unsigned short)((v >> 8) | (v << 8)); }
}


// --- audio (SPU): vozes nativas (wav64 VADPCM) sobre o mixer RSP do libdragon; sem SPU RAM nem ADPCM PS1
#define D2_SPU_RAM_SIZE (128 * 1024)
#define D2_SPU_VOICES 24
static constexpr int XA_CHANNEL = D2_SPU_VOICES;
#define D2_SFX_TAG 0x40000000u
#define D2_MUS_TAG 0x20000000u
static u_int s_spuTransfer, s_spuTop = 0x1000;
static bool s_spuInited, s_spuMute;

struct D2SpuVoice {
    u_int addr, loopAddr;
    short volL, volR;
    u_short pitch;
#ifdef D2_SPU_ADSR
    u_short ar, dr, sr, rr, sl; u_char smode, rmode, adsrSet, phase;   // phase: 0 = sem envelope, 1 A, 2 D, 3 S, 4 R
    float env; uint32_t tick;
#endif
};
static D2SpuVoice s_spuVoice[D2_SPU_VOICES];


struct D2NativeSfx {
    wav64_t *wav;
    u_int orig_sr;
};

static D2NativeSfx s_native_sfx[72][35];
static D2NativeSfx s_native_mus[8][64];
static int s_current_song = 0;

// endereco de voz -> wav64 nativo (SFX: lump/idx; musica: song/idx; os 16 bits baixos sao o offset de amostra do XM, ignorado)
static inline wav64_t *d2_native_wave(u_int addr, u_int *orig_sr)
{
    if (addr & D2_SFX_TAG) {
        u_int lump = (addr >> 8) & 0xFF, idx = addr & 0xFF;
        if (lump < 72 && idx < 35) { *orig_sr = s_native_sfx[lump][idx].orig_sr; return s_native_sfx[lump][idx].wav; }
    } else if (addr & D2_MUS_TAG) {
        u_int song = (addr >> 24) & 0xF, idx = (addr >> 16) & 0xFF;
        if (song < 8 && idx < 64) { *orig_sr = s_native_mus[song][idx].orig_sr; return s_native_mus[song][idx].wav; }
    }
    *orig_sr = 0;
    return NULL;
}

extern "C" void d2_vadpcm_set_current_song(int song)
{
    s_current_song = song;
}
static int s_current_lump = -1;

extern "C" void d2_vadpcm_set_current_lump(int lump)
{
    s_current_lump = lump;
}

extern "C" void d2_vadpcm_reset(void)
{
    if (s_spuInited) {
        for (int i = 0; i < 16; i++) {
            mixer_ch_stop(i);
        }
    }
    for (int l = 0; l < 72; l++) {
        for (int s = 0; s < 35; s++) {
            if (s_native_sfx[l][s].wav) {
                wav64_close(s_native_sfx[l][s].wav);
                s_native_sfx[l][s].wav = NULL;
                s_native_sfx[l][s].orig_sr = 0;
            }
        }
    }
    for (int m = 0; m < 8; m++) {
        for (int s = 0; s < 64; s++) {
            if (s_native_mus[m][s].wav) {
                wav64_close(s_native_mus[m][s].wav);
                s_native_mus[m][s].wav = NULL;
                s_native_mus[m][s].orig_sr = 0;
            }
        }
    }
    s_current_lump = -1;
}

extern "C" int d2_vadpcm_process_music(int num_samples, void *samps_ptr)
{
    struct SampleDataEntry { u_int address, length, loop, samplerate; };
    SampleDataEntry *samps = (SampleDataEntry *)samps_ptr;
    int song = s_current_song;
    if (song < 0 || song >= 8) return 0;
    // troca de faixa: libera as amostras da faixa anterior
    for (int m = 0; m < 8; m++) {
        if (m == song) continue;
        for (int i = 0; i < 64; i++) if (s_native_mus[m][i].wav) {
            wav64_close(s_native_mus[m][i].wav); s_native_mus[m][i].wav = NULL; s_native_mus[m][i].orig_sr = 0;
        }
    }
    wav64_loadparms_t parms;
    memset(&parms, 0, sizeof(parms));
    parms.streaming_mode = WAV64_STREAMING_NONE;
    int loaded = 0;
    for (int i = 0; i < num_samples && i < 64; i++) {
        if (!s_native_mus[song][i].wav) {
            char fn[64];
            snprintf(fn, sizeof(fn), "rom:/MUS64/M%02d_S%03d.wav64", song, i);
            wav64_t *w = wav64_load(fn, &parms);
            if (!w) { debugf("[VADPCM] WARN: failed to load %s\n", fn); continue; }
            s_native_mus[song][i].wav = w;
            s_native_mus[song][i].orig_sr = samps[i].samplerate ? samps[i].samplerate : 22050;
        }
        samps[i].address = D2_MUS_TAG | ((u_int)song << 24) | ((u_int)i << 16);
        loaded++;
    }
    debugf("[VADPCM] music=%d loaded=%d/%d\n", song, loaded, num_samples);
    return loaded > 0;
}

extern "C" int d2_vadpcm_process_lump(int dbank, int start_idx, int num_samples, void *samps_ptr)
{
    if (s_current_lump < 0 || s_current_lump >= 72 || dbank == 0) return 0;

    struct SampleDataEntry {
        u_int address, length, loop, samplerate;
    };
    SampleDataEntry *samps = (SampleDataEntry *)samps_ptr;

    wav64_loadparms_t parms;
    memset(&parms, 0, sizeof(parms));
    parms.streaming_mode = WAV64_STREAMING_NONE;

    int loaded_count = 0;
    // sons repetidos entre lumps ficam num arquivo so (tools/convert_sfx_wav64.py)
    static uint16_t s_alias[72 * 35]; static bool s_aliasOk;
    if (!s_aliasOk)
    {
        FILE *f = fopen("rom:/SFX64/ALIAS.BIN", "rb");
        s_aliasOk = f && fread(s_alias, 2, 72 * 35, f) == 72 * 35;
        if (f) fclose(f);
        assertf(s_aliasOk, "SFX64/ALIAS.BIN ausente na ROM");
    }
    for (int i = 0; i < num_samples && i < 35; i++) {
        char fn[64];
        const unsigned al = s_alias[s_current_lump * 35 + i];
        if (al == 0xFFFFu) continue;
        snprintf(fn, sizeof(fn), "rom:/SFX64/L%02u_S%02u.wav64", al >> 8, al & 0xFFu);

        if (!s_native_sfx[s_current_lump][i].wav) {
            wav64_t *w = wav64_load(fn, &parms);
            if (!w) {
                debugf("[VADPCM] WARN: failed to load %s\n", fn);
                continue;
            }
            s_native_sfx[s_current_lump][i].wav = w;
            s_native_sfx[s_current_lump][i].orig_sr = samps[i].samplerate ? samps[i].samplerate : 22050;
        }

        samps[i].address = D2_SFX_TAG | ((u_int)s_current_lump << 8) | (u_int)i;
        loaded_count++;
    }

    debugf("[VADPCM] lump=%d bank=%d loaded=%d/%d\n", s_current_lump, dbank, loaded_count, num_samples);
    s_current_lump = -1;
    return (loaded_count > 0) ? 1 : 0;
}

static constexpr float D2_SPU_MASTER_VOL = 0.22f;   // varias vozes somam: volume menor evita estourar (clipping) o mixer
static constexpr float D2_SPU_MAX_FREQ   = 44100.0f;

static float d2_spu_calc_freq(u_short pitch)
{
    float freq = 44100.0f * (float)pitch / 4096.0f;
    if (freq < 100.0f) freq = 100.0f;
    if (freq > D2_SPU_MAX_FREQ) freq = D2_SPU_MAX_FREQ;
    return freq;
}

static bool s_envVolOnly;   // D2_SPU_ADSR: o tick do envelope so troca o volume (altura nao mudou)
static void d2_spu_apply_voice(const D2SpuVoice *v, int ch)
{
    if (!s_spuInited || !mixer_ch_playing(ch)) return;
#ifdef D2_SPU_ADSR
    const float envk = v->adsrSet && v->phase ? v->env : 1.0f;
#else
    const float envk = 1.0f;
#endif
    float vl = s_spuMute ? 0.0f : ((float)v->volL / 16384.0f) * D2_SPU_MASTER_VOL * envk;
    float vr = s_spuMute ? 0.0f : ((float)v->volR / 16384.0f) * D2_SPU_MASTER_VOL * envk;
    if (vl < -1.0f) vl = -1.0f; else if (vl > 1.0f) vl = 1.0f;
    if (vr < -1.0f) vr = -1.0f; else if (vr > 1.0f) vr = 1.0f;
    mixer_ch_set_vol(ch, vl, vr);
    if (s_envVolOnly) return;
    if (v->addr & (D2_SFX_TAG | D2_MUS_TAG)) {
        u_int orig_sr;
        wav64_t *wav = d2_native_wave(v->addr, &orig_sr);
        if (wav && orig_sr > 0) {
            float freq = 44100.0f * ((float)v->pitch / 4096.0f) * ((float)wav->wave.frequency / (float)orig_sr);
            if (freq < 100.0f) freq = 100.0f;
            if (freq > D2_SPU_MAX_FREQ) freq = D2_SPU_MAX_FREQ;
            mixer_ch_set_freq(ch, freq);
            return;
        }
    }
    mixer_ch_set_freq(ch, d2_spu_calc_freq(v->pitch));
}

#ifdef D2_SPU_ADSR
// Envelope ADSR do SPU do PS1 (aproximacao continua das formulas do hardware: ver README, "SPU"). Nivel 0..1.
// Por amostra (44,1 kHz): passo linear = (step << max(0, 11-shift)) / (1 << max(0, shift-11)) de 32767; exponencial: fator por ciclo.
static float d2_env_lin(int shift, int step) { const int up = shift < 11 ? 11 - shift : 0, cy = shift > 11 ? shift - 11 : 0; return (float)((step << up)) / (float)(1 << cy) / 32767.0f; }
static float d2_env_expf(int shift, int step) { const int up = shift < 11 ? 11 - shift : 0, cy = shift > 11 ? shift - 11 : 0; return powf(1.0f - (float)((step << up)) / 32768.0f, 1.0f / (float)(1 << cy)); }
// f^n sem powf quando o decaimento no intervalo e pequeno (caso comum: 1 - n(1-f)); powf so nos decaimentos rapidos
static inline float d2_env_pow(float f, float n) { const float d = n * (1.0f - f); return d < 0.25f ? 1.0f - d : powf(f, n); }
static void d2_env_tick(D2SpuVoice *v, int ch)
{
    if (!v->adsrSet || !v->phase) return;
    const uint32_t now = C0_COUNT();
    if (now - v->tick < 187500u) return;   // envelope a cada 4 ms
    float n = (float)(now - v->tick) * (44100.0f / 46875000.0f);
    v->tick = now;
    const float slv = (float)(v->sl + 1) * 2048.0f / 32768.0f;
    if (v->phase == 1) { v->env += d2_env_lin(v->ar >> 2, 7 - (v->ar & 3)) * n; if (v->env >= 1.0f) { v->env = 1.0f; v->phase = 2; } }
    else if (v->phase == 2) { v->env *= d2_env_pow(d2_env_expf(v->dr & 15, 8), n); if (v->env <= slv) { v->env = slv; v->phase = 3; } }
    else if (v->phase == 3)
    {
        if (v->smode == SPU_VOICE_EXPDec) v->env *= d2_env_pow(d2_env_expf(v->sr >> 2, 8 - (v->sr & 3)), n);
        else if (v->smode == SPU_VOICE_LINEARDecN || v->smode == SPU_VOICE_LINEARDecR) v->env -= d2_env_lin(v->sr >> 2, 8 - (v->sr & 3)) * n;
        else if (v->smode == SPU_VOICE_LINEARIncN || v->smode == SPU_VOICE_LINEARIncR) v->env += d2_env_lin(v->sr >> 2, 7 - (v->sr & 3)) * n;
        if (v->env > 1.0f) v->env = 1.0f;
    }
    else
    {
        if (v->rmode == SPU_VOICE_EXPDec) v->env *= d2_env_pow(d2_env_expf(v->rr & 31, 8), n);
        else v->env -= d2_env_lin(v->rr & 31, 8) * n;
    }
    if (v->env <= 1.0f / 2048.0f) { v->env = 0.0f; if (v->phase == 4 || v->phase == 3) { mixer_ch_stop(ch); v->phase = 0; return; } }
    s_envVolOnly = true; d2_spu_apply_voice(v, ch); s_envVolOnly = false;
}
static void d2_env_all(void) { for (int n = 0; n < D2_SPU_VOICES; n++) d2_env_tick(&s_spuVoice[n], n); }
#endif
static void d2_spu_shape(D2SpuVoice *v, int ch)
{
#ifdef D2_SPU_ADSR
    if (v->adsrSet) { v->env = 0.0f; v->phase = 1; v->tick = C0_COUNT(); }
#endif
    mixer_ch_stop(ch);
    if (v->addr & (D2_SFX_TAG | D2_MUS_TAG)) {
        u_int osr;
        wav64_t *wav = d2_native_wave(v->addr, &osr);
        if (wav) {
            mixer_ch_play(ch, &wav->wave);
            d2_spu_apply_voice(v, ch);
            return;
        }
    }
}

// limites de cada canal do mixer (usado na partida e ao abrir o menu)
static void d2_mixer_open()
{
    mixer_init(D2_SPU_VOICES + 1);
    for (int i = 0; i < D2_SPU_VOICES; i++) mixer_ch_set_limits(i, 16, D2_SPU_MAX_FREQ, 0);
}
// O mixer guarda um bloco de 48 bytes por canal, recriado a cada som novo. Depois de uma partida eles ficavam espalhados pelo heap e as
// duas telas de 640x480 do menu nao cabiam mais (caia para 640x240 e 20 quadros/s). Chamado antes de abrir essas telas.
extern "C" void d2_mixer_compact(void)
{
    if (!s_spuInited) return;
    mixer_close(); audio_close();              // (o mixer so reabre com a fila de audio vazia)
    audio_init(32000, 4); d2_mixer_open();
}
int PsyX_SPUAL_InitSound()
{
    if (s_spuInited) return 1;
#ifdef D2_DIAG_NO_AUDIO
    return 1;   // diagnostico: sem mixer/AI (nenhum trabalho de audio na CPU ou no RSP); a logica de som do jogo continua chamando
#endif
    audio_init(32000, 4); d2_mixer_open(); wav64_init_compression(2);
    for (int i = 0; i < D2_SPU_VOICES; i++)
    {
        D2SpuVoice *v = &s_spuVoice[i]; memset(v, 0, sizeof *v);
        v->pitch = 4096;     }
    s_spuInited = true; return 1;
}
void PsyX_SPUAL_ShutdownSound() {
    if (s_spuInited) {
        UnprepareXA();
        d2_vadpcm_reset();
        mixer_close(); audio_close(); s_spuInited = false;
    }
}
int PsyX_SPUAL_Alloc(int size) { int a = (s_spuTop + 15) & ~15; if (a + size > D2_SPU_RAM_SIZE) return -1; s_spuTop = a + size; return a; }
int PsyX_SPUAL_InitAlloc(int, char *) { s_spuTop = 0x1000; return 0; }
void PsyX_SPUAL_Free(u_int) {}
u_int PsyX_SPUAL_Write(u_char *, u_int size) { return size; }
u_int PsyX_SPUAL_Read(u_char *, u_int) { return 0; }
u_int PsyX_SPUAL_SetTransferStartAddr(u_int addr) { s_spuTransfer = addr; return addr; }
void PsyX_SPUAL_GetVoiceVolume(int n, short *l, short *r) { if (n < 0 || n >= D2_SPU_VOICES) { *l = *r = 0; } else { *l = s_spuVoice[n].volL; *r = s_spuVoice[n].volR; } }
void PsyX_SPUAL_GetVoicePitch(int n, u_short *p) { *p = n >= 0 && n < D2_SPU_VOICES ? s_spuVoice[n].pitch : 0; }
void PsyX_SPUAL_SetVoiceAttr(SpuVoiceAttr *a)
{
    for (int n = 0; n < D2_SPU_VOICES; n++) if (a->voice & (1u << n))
    {
        D2SpuVoice *v = &s_spuVoice[n];
        if (a->mask & SPU_VOICE_VOLL) v->volL = a->volume.left;
        if (a->mask & SPU_VOICE_VOLR) v->volR = a->volume.right;
        if (a->mask & SPU_VOICE_PITCH) v->pitch = a->pitch;
        if (a->mask & SPU_VOICE_WDSA) v->addr = a->addr;
        if (a->mask & SPU_VOICE_LSAX) v->loopAddr = a->loop_addr;
#ifdef D2_SPU_ADSR
        if (a->mask & SPU_VOICE_ADSR_AR) { v->ar = a->ar; v->adsrSet = 1; }
        if (a->mask & SPU_VOICE_ADSR_DR) { v->dr = a->dr; v->adsrSet = 1; }
        if (a->mask & SPU_VOICE_ADSR_SR) { v->sr = a->sr; v->adsrSet = 1; }
        if (a->mask & SPU_VOICE_ADSR_RR) { v->rr = a->rr; v->adsrSet = 1; }
        if (a->mask & SPU_VOICE_ADSR_SL) { v->sl = a->sl; v->adsrSet = 1; }
        if (a->mask & SPU_VOICE_ADSR_SMODE) v->smode = (u_char)a->s_mode;
        if (a->mask & SPU_VOICE_ADSR_RMODE) v->rmode = (u_char)a->r_mode;
#endif
        if (s_spuInited) d2_spu_apply_voice(v, n);
    }
}
void PsyX_SPUAL_SetKey(int on, u_int bits) { if (!s_spuInited) return; for (int n = 0; n < D2_SPU_VOICES; n++) if (bits & (1u << n)) { if (on) d2_spu_shape(&s_spuVoice[n], n); else {
#ifdef D2_SPU_ADSR
        if (s_spuVoice[n].adsrSet && s_spuVoice[n].phase && mixer_ch_playing(n)) { s_spuVoice[n].phase = 4; s_spuVoice[n].tick = C0_COUNT(); } else
#endif
        mixer_ch_stop(n); } } }
// Estado da tecla (key-on). Com D2_SPU_ADSR, a voz em liberacao (fase 4) ja teve key-off: conta como desligada, senao o StopChannel
// do jogo (sound.c) fica em laco ate 8 VSyncs esperando a liberacao terminar (era a causa dos +5 ms de SpuGetKeyStatus por quadro).
int PsyX_SPUAL_GetKeyStatus(u_int bits)
{
    int r = 0;
    if (s_spuInited) for (int n = 0; n < D2_SPU_VOICES; n++) if (bits & (1u << n))
    {
#ifdef D2_SPU_ADSR
        if (s_spuVoice[n].adsrSet && s_spuVoice[n].phase == 4) continue;
#endif
        if (mixer_ch_playing(n)) r |= 1u << n;
    }
    return r;
}
void PsyX_SPUAL_GetAllKeysStatus(char *s) { for (int n = 0; n < D2_SPU_VOICES; n++) s[n] = s_spuInited && mixer_ch_playing(n); }
int PsyX_SPUAL_SetMute(int on) { int old = s_spuMute; s_spuMute = on != 0; if (s_spuInited) { for (int n = 0; n < D2_SPU_VOICES; n++) d2_spu_apply_voice(&s_spuVoice[n], n); } return old; }
// O mixer so precisa ser chamado quando um buffer de audio libera (~3 vezes por quadro de 50 ms); as chamadas vem de dentro
// dos lacos de desenho (~500 por quadro) e cada uma consultava a fila do AI. Aqui so a cada 1 ms (C0_COUNT, 46875 por ms).
// No menu a fila de audio e curta (um bloco de 40 ms, e o proximo montado na ultima hora, em vez de 3 ou 4): o som da troca de opcao sai logo. No jogo e nas cargas
// a fila longa continua, porque os quadros podem demorar.
static uint32_t s_feTick; static bool s_feOn;
extern "C" void d2_fe_tick(void) { s_feTick = C0_COUNT(); s_feOn = true; }
static inline void d2_mix_throttled()
{
    static uint32_t s_lastMix;
    const uint32_t now = C0_COUNT();
    if (now - s_lastMix < 46875u) return;
    s_lastMix = now;
#ifdef D2_SPU_ADSR
    d2_env_all();
#endif
    if (s_feOn)
    {
        if (now - s_feTick < 46875u * 120u)
        {
            // o bloco seguinte so e montado quando faltam menos de 16 ms do atual (AI_LEN, 4 bytes por amostra)
            const int nq = audio_get_queued_buffers();
            if (nq == 0 || (nq == 1 && *(volatile uint32_t *)0xA4500004 < 32000u * 4u * 16u / 1000u)) { short *b = audio_write_begin(); mixer_poll(b, audio_get_buffer_length()); audio_write_end(); }
            return;
        }
        s_feOn = false;
    }
    mixer_try_play();
}
void d2_audio_pump() {
    d2_sys_pump_vbl_cb();
    if (s_spuInited) d2_mix_throttled();
}
// so alimenta o mixer (sem os callbacks de VBL): chamada dentro de laços longos, como o desenho da OT
void d2_audio_mix() { if (s_spuInited) d2_mix_throttled(); }
int PsyX_SPUAL_SetReverb(int) { return 0; }
int PsyX_SPUAL_GetReverbState() { return 0; }
u_int PsyX_SPUAL_SetReverbVoice(int, u_int) { return 0; }
u_int PsyX_SPUAL_GetReverbVoice() { return 0; }

} // extern "C"

static wav64_t *xa_wave;
static bool xa_prepared, xa_paused;
static double xa_position;
#ifndef D2_XA_GAIN
#define D2_XA_GAIN 0.45f   // ganho do XA (vozes): ~ -7 dB
#endif
static float xa_gain = 1.0f;

void StopXA()
{
    if (xa_wave) {
        mixer_ch_stop(XA_CHANNEL);
        wav64_close(xa_wave);
        xa_wave = nullptr;
    }
    xa_paused = false;
}

void UnprepareXA()
{
    StopXA();
    xa_prepared = false;
}

void PrepareXA()
{
    xa_prepared = s_spuInited;
}

void SetXAVolume(int volume)
{
    xa_gain = (10000.0f + volume) / 10000.0f;
    if (xa_gain < 0.0f) xa_gain = 0.0f;
    if (xa_gain > 1.0f) xa_gain = 1.0f;
    xa_gain *= D2_XA_GAIN;     // vozes (XA) ficavam muito mais altas que musica e efeitos (esses passam por D2_SPU_MASTER_VOL)
    if (xa_wave && !xa_paused)
        mixer_ch_set_vol(XA_CHANNEL, xa_gain, xa_gain);
}

int XAPrepared()
{
    if (xa_wave && !xa_paused && !mixer_ch_playing(XA_CHANNEL))
        UnprepareXA();
    return xa_wave ? 2 : xa_prepared;
}

void PlayXA(int bank, int track)
{
    if (!s_spuInited || !XAPrepared() || xa_wave ||
        bank < 0 || bank >= 4 || track < 0 || track >= 32)
        return;

    char path[40];
    snprintf(path, sizeof(path), "/XA64/B%d_T%02d.wav64", bank, track);
    if (dfs_rom_addr(path) == 0) {
        UnprepareXA();
        return;
    }

    char rom_path[48];
    snprintf(rom_path, sizeof(rom_path), "rom:%s", path);
    xa_wave = wav64_load(rom_path, nullptr);
    if (!xa_wave) {
        UnprepareXA();
        return;
    }
    mixer_ch_play(XA_CHANNEL, &xa_wave->wave);
    SetXAVolume(gMasterVolume);
}

void PauseXA()
{
    if (xa_wave && !xa_paused && mixer_ch_playing(XA_CHANNEL)) {
        xa_position = mixer_ch_get_pos(XA_CHANNEL);
        mixer_ch_stop(XA_CHANNEL);
        xa_paused = true;
    }
}

void ResumeXA()
{
    if (xa_wave && xa_paused) {
        mixer_ch_play(XA_CHANNEL, &xa_wave->wave);
        mixer_ch_set_pos(XA_CHANNEL, xa_position);
        mixer_ch_set_vol(XA_CHANNEL, xa_gain, xa_gain);
        xa_paused = false;
    }
}
