// Renderizador N64 (RDP) da camada PsyX: recebe os triangulos ja transformados (coordenadas de tela do PS1) e desenha com rdpq.
// As texturas do PS1 vivem na VRAM (1024x512 de 16 bits). Para cada triangulo texturizado, a regiao usada da pagina de textura e
// decodificada (CI4/CI8/RGBA16 no formato do RDP) para um cache pequeno e carregada na TMEM; a paleta (CLUT) vai junto.
#include <libdragon.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include "psx/types.h"
#include "psx/libgte.h"
#include "psx/libgpu.h"
#include "PsyX/PsyX_public.h"
#include "PsyX/PsyX_globals.h"
#include "PsyX/PsyX_render.h"
#include "d2_t3d_world.h"

extern "C" {
#include "d2_vram.h"
#include "d2_ground.h"
#include "d2_xf.h"
#include "d2_ticks.h"
#include "d2_phase.h"
// marca de uso do autosync da rdpq em linha (a funcao da libdragon so faz este OR; autosync ocupa os 17 bits de cima de rdpq_tracking)
extern "C" { extern uint32_t rdpq_tracking; }
static inline __attribute__((always_inline)) void d2_as_use(uint32_t res) { rdpq_tracking |= res << 15; }
#define __rdpq_autosync_use(r) d2_as_use(r)
extern "C" void __rdpq_autosync_change(uint32_t res);
#if D2_LOG
extern "C" { extern unsigned d2_vramUseW[32], d2_vramUseR[32]; void d2_vram_use(unsigned *a, int x, int y, int w, int h); }
#endif
extern "C" void d2_lpk_report(void);
extern "C" { unsigned int d2_tk_cars, d2_tk_blds, d2_tk_tiles; }
// memset rapido (o da libc roda ~1 ciclo/byte): preenche com palavras de 64 bits; usado via --wrap=memset (Makefile.d2).
// Cerca de 80 KB por quadro passam por aqui (limpeza da OT e dos buffers do RSPQ).
extern "C" void *__real_memset(void *, int, size_t);
extern "C" void *__wrap_memset(void *p, int c, size_t n)
{
    if (n < 64) return __real_memset(p, c, n);
    unsigned char *d = (unsigned char *)p;
    const unsigned long long v = 0x0101010101010101ull * (unsigned char)c;
    while (((uintptr_t)d & 7) && n) { *d++ = (unsigned char)c; n--; }
    unsigned long long *q = (unsigned long long *)d;
    while (n >= 64) {
        q[0] = v; q[1] = v; q[2] = v; q[3] = v;
        q[4] = v; q[5] = v; q[6] = v; q[7] = v;
        q += 8; n -= 64;
    }
    while (n >= 16) { q[0] = v; q[1] = v; q += 2; n -= 16; }
    if (n >= 8) { *q++ = v; n -= 8; }
    d = (unsigned char *)q;
    while (n--) *d++ = (unsigned char)c;
    return p;
}   // VRAM nativa (metade esquerda com bytes trocados, metade direita ja no formato do RDP)
extern DRAWENV activeDrawEnv;
extern DISPENV activeDispEnv;
void d2_sys_note_frame(void);      // sys_n64.c
void d2_log_push(const char *);
int d2_sys_vbl_count(void);
void d2_sys_wait_vbl_until(int target);
}

#define D2DBG(...) ((void)0)
// Tamanho da tela do N64: 320x240 no jogo; 512x480 entrelacado nos menus do PS1 (que desenham em 640x512), para o
// texto nao perder colunas/linhas ao ser reduzido (d2_display_set). D2_NO_HIRES_FE desliga.
static int s_scrW = 320, s_scrH = 240;
#define SCREEN_W s_scrW
#define SCREEN_H s_scrH
static int s_cropY;                         // menus de 640x512 em 640x480: 16 linhas de cada borda ficam de fora, o resto sai 1 para 1
#define D2_DISPY (activeDispEnv.disp.y + s_cropY)
static int s_dispLw = -1, s_dispLh = -1;   // ultimo tamanho de tela do PS1 visto por begin_batch (-1 = recalcular a escala)

// Texto dos menus: no PS1 a semitransparencia "media" so vale nos texels cuja cor tem o bit STP; o miolo das letras
// (sem STP) sai opaco. O N64 tem 1 bit de alfa (aqui usado para cor 0 = transparente) e aplicava 50% na letra inteira,
// deixando o texto acinzentado. Nos menus (tela do PS1 em alta resolucao, 640x512) desenha esses sprites/quads opacos.
static inline BlendMode fe_semi(BlendMode bm, bool tex)
{
    return (tex && bm == BM_AVERAGE && activeDispEnv.disp.w >= 512) ? BM_NONE : bm;
}

// ---------------------------------------------------------------- estado de cena
static surface_t *s_fb;
static bool s_scene;
int d2_rdp_frames;
extern "C" int d2_rdp_scene_active(void) { return s_scene; }
extern "C" int d2_rdp_frame_count(void) { return d2_rdp_frames; }
extern "C" surface_t* d2_rdp_get_current_fb(void) { return s_fb; }

TextureID g_whiteTexture = 1, g_vramTexture = 2;
static TexFormat s_texFormat;
static bool s_textured, s_offscreen;
static BlendMode s_blend;
static int s_modeKey = -1;
static int s_batchKey = -1;           // chave do ultimo begin_batch: zerar sempre que outro codigo trocar o modo do RDP
static int s_ctxCx0, s_ctxCx1, s_ctxCy0, s_ctxCy1;   // scissor em quartos de pixel (GR_SetupClipMode / begin_batch)
extern "C" { static void persp_off(void); }
static bool s_perspOn;               // perspectiva do RDP ligada (so o chao usa); a proxima primitiva que nao e chao desliga
static int s_benchTris, s_benchTex;
static int s_triCount, s_texTriCount, s_subTri, s_calls; static unsigned s_areaH[6];
static int s_scx0, s_scy0, s_scx1 = SCREEN_W, s_scy1 = SCREEN_H;
static int s_clipKey[6] = { -1 };
static bool s_envDirty = true;      // 1f: recorte/tela possivelmente mudados (ver check_clip_fast)   // ultimo recorte aplicado (GR_SetupClipMode so reconfigura quando muda)
static bool s_rdpInit;

// Fase 4: Instrumentacao detalhada de cobertura e diagnostico
static unsigned int s_ft4Total = 0;
static unsigned int s_ft4Rsp = 0;
static unsigned int s_ft4Cpu = 0;
static unsigned int s_ft4Ci4Eligible = 0;
static unsigned int s_ft4RejDim = 0;
static unsigned int s_ft4RejFmt = 0;
static unsigned int s_ft4RejClip = 0;
static unsigned int s_ft4RejScale = 0;
static unsigned int s_ft4RejUp = 0;
static unsigned int s_ft3Total = 0;
static unsigned int s_directFt4Total = 0;
static unsigned int s_ovlSwitches = 0;
static uint32_t s_lastOvlSent = 0xFFFFFFFF;

#if D2_LOG
static unsigned short s_ovlSite[4096];   // medicao: trocas de overlay por linha do fonte que provocou a troca
#endif
static inline void track_ovl_switch_l(uint32_t ovl, int line) {
    if (ovl != s_lastOvlSent) {
        s_ovlSwitches++;
        s_lastOvlSent = ovl;
#if D2_LOG
        if (line < 4096 && s_ovlSite[line] < 65535) s_ovlSite[line]++;
#endif
    }
    (void)line;
}
#define track_ovl_switch(o) track_ovl_switch_l((o), __LINE__)
#include <rsp.h>
#include <rspq.h>
DEFINE_RSP_UCODE(rsp_d2gpu);
DEFINE_RSP_UCODE(rsp_d2gpu_z);
static uint32_t s_ovlPs1, s_ovlN64;
#ifndef D2_ZMODE_INIT
#define D2_ZMODE_INIT 0        // o jogo liga no modo PS1; N64 e opcao no menu
#endif
extern "C" { int d2_zmode = D2_ZMODE_INIT; }            // modo grafico escolhido no menu: 0 = PS1, 1 = N64 (perspectiva e z-buffer)
static int s_zmodeCur;
static uint32_t s_d2gpuOvl = 0;
static int s_rspOfx = 0x7FFFFFFF;
static int s_rspOfy = 0x7FFFFFFF;
static int s_rspAlpha = 255;
static int s_rspTexOu = 0x7FFFFFFF;
static int s_rspTexOv = 0x7FFFFFFF;
static unsigned int s_rspF3Count = 0;
static unsigned int s_rspF4Count = 0;
static unsigned int s_rspFT4Count = 0;
static unsigned int s_ft4Fallback = 0;

enum {   // rsp_d2gpu.S
    D2G_CMD_SET_OFFSET = 0,
    D2G_CMD_SET_ALPHA  = 1,
    D2G_CMD_POLY_F3    = 2,
    D2G_CMD_POLY_F4    = 3,
    D2G_CMD_RESYNC     = 4,
    D2G_CMD_BIND       = 5,
    D2G_CMD_DRAW_END   = 6,
    D2G_CMD_POLY_FT4W  = 7,
    D2G_CMD_POLY_GT3W  = 8,
    D2G_CMD_GROUNDW    = 9,
    D2G_CMD_SPLITW     = 10,
    D2G_CMD_SET_BIAS   = 11,
    D2G_CMD_SET_FOG    = 12,     // so no microcodigo do modo N64
};

#ifdef D2_ZBUFFER
// z-buffer opcional (-DD2_ZBUFFER): superficie de 320x240x16 (150 KB), anexada so na tela de jogo (os menus de 512x480 nao usam Z)
static surface_t s_zbuf;
// ---- nevoa do modo N64: comeca em FIM - D2_FOG_SPAN e fecha em FIM (unidades de profundidade do jogo). A cor sai do horizonte do ceu
#ifndef D2_FOG_END
#define D2_FOG_END 10800
#endif
#ifndef D2_FOG_SHIFT
#define D2_FOG_SHIFT 4
#endif
#define D2_FOG_SPAN ((512 << D2_FOG_SHIFT) / 3)
#define D2_FOG_ZSKY (D2_FOG_END - 600)     // o ceu grava esta profundidade: predio alem dela some atras do ceu em vez de virar uma placa chapada acima da nevoa
#ifndef D2_FOG_SKY
#define D2_FOG_SKY 72         // altura da nevoa no ceu, em pontos acima do horizonte
#endif
extern "C" { int d2_fog_far = D2_FOG_ZSKY; }   // o motor nao desenha o que a nevoa ja escondeu (draw.c, so no modo N64)
static uint32_t s_fogRGB = 0x808890;
static int s_hzA, s_hzB, s_hzC;     // altura sobre o horizonte de um ponto da tela, em 1/4096 de ponto: A * x + B * y + C
#define D2_NOAA_COV SOM_COVERAGE_DEST_ZAP
static bool s_skyMode;      // o RDP esta no modo do ceu (d2w_sky)
static bool s_zOn;          // este quadro tem Z anexado
static bool s_zCur;         // o modo atual do RDP testa Z (so primitivos com coeficientes de Z)
#define D2_IWONE (s_zmodeCur ? 16777216u : 65536u)   // 1/W em s16.16 com W = d / 256: 8 bits a mais de precisao para o Z
static inline unsigned d2_zfromiw(uint32_t iw) { const uint32_t k = iw * 24u; return k >= 32767u ? 0u : 32767u - k; }   // 1/d e linear na tela: Z = 1 - near/d (near = 48)
#else
#define D2_IWONE 65536u
#endif
static void rdp_init_once(void)
{
    if (s_rdpInit) return;
    s_rdpInit = true;
    rdpq_init();
    d2_t3d_init();
    s_ovlPs1 = rspq_overlay_register(&rsp_d2gpu); s_ovlN64 = rspq_overlay_register(&rsp_d2gpu_z);
    s_d2gpuOvl = s_ovlPs1;
#ifdef D2_RDPQ_VALIDATE
    rdpq_debug_start();   // diagnostico: o validador da rdpq acusa SYNC_TILE/SYNC_LOAD/SYNC_PIPE faltando (o Ares nao reproduz esses conflitos)
#endif
    debugf("[rsp_ovl] registered rsp_d2gpu ucode ovl_id=0x%08lx\n", (unsigned long)s_d2gpuOvl);
}

// ---------------------------------------------------------------- versoes da VRAM (para invalidar o cache de texturas)
// grade de 16 x 16 celulas: 64 palavras de largura x 32 linhas de altura
static __attribute__((section(".bss.d2_hot"), aligned(16))) unsigned int s_cellVer[16 * 16];
static unsigned int s_vramWrites;
static __attribute__((section(".bss.d2_hot"), aligned(16))) unsigned int s_cellPref[17][17];
static bool s_cellPrefDirty = true;

extern "C" void d2_vram_touch(int x, int y, int w, int h)
{
    s_vramWrites++;
    s_cellPrefDirty = true;
    if (w <= 0 || h <= 0) return;
    int cx0 = x >> 6, cx1 = (x + w - 1) >> 6, cy0 = y >> 5, cy1 = (y + h - 1) >> 5;
    if (cx0 < 0) cx0 = 0; if (cy0 < 0) cy0 = 0; if (cx1 > 15) cx1 = 15; if (cy1 > 15) cy1 = 15;
    for (int cy = cy0; cy <= cy1; cy++)
        for (int cx = cx0; cx <= cx1; cx++) s_cellVer[cy * 16 + cx]++;
}
static void update_cell_pref(void)
{
    for (int cy = 0; cy < 16; cy++)
    {
        unsigned int row_sum = 0;
        for (int cx = 0; cx < 16; cx++)
        {
            row_sum += s_cellVer[cy * 16 + cx];
            s_cellPref[cy + 1][cx + 1] = s_cellPref[cy][cx + 1] + row_sum;
        }
    }
    s_cellPrefDirty = false;
}
static inline unsigned int cell_signature(int wx, int wy, int ww, int wh)
{
    const int cx0 = (wx & 1023) >> 6, cx1 = ((wx + ww - 1) & 1023) >> 6;
    const int cy0 = (wy & 511) >> 5, cy1 = ((wy + wh - 1) & 511) >> 5;
    if (__builtin_expect(cx0 == cx1 && cy0 == cy1, 1))
        return s_cellVer[cy0 * 16 + cx0];
    if (__builtin_expect(s_cellPrefDirty, 0))
        update_cell_pref();
    return s_cellPref[cy1 + 1][cx1 + 1] - s_cellPref[cy0][cx1 + 1] - s_cellPref[cy1 + 1][cx0] + s_cellPref[cy0][cx0];
}

// versao da celula onde a paleta realmente mora. O clut e um identificador do pool nativo de paletas (d2_clut_xy da a
// posicao); usar os bits do clut como coordenada do PS1 apontava para outra celula e a paleta trocada na carga de uma
// area nunca era recarregada (texturas de predios com cores embaralhadas ate recarregar a fase).
static inline unsigned int pal_cver(int clut)
{
    int cx, cy; d2_clut_xy((unsigned)clut & 0xFFFF, &cx, &cy);
    return s_cellVer[((cy & 511) >> 5) * 16 + ((cx & 1023) >> 6)];
}
#define D2_PAL_CVER(clut) pal_cver(clut)

// cor media (0x00BBGGRR) das 16 cores nao transparentes de uma paleta: predios distantes sem textura (d2_vtxcache.cpp)
extern "C" uint32_t d2_rdp_clut_avg(int clut)
{
    static struct { int clut; unsigned int cver; uint32_t rgb; } s_avg[256];
    const unsigned int cver = pal_cver(clut);
    auto &e = s_avg[(clut ^ (clut >> 8)) & 255];
    if (e.clut == clut && e.cver == cver) return e.rgb;
    int cx, cy; d2_clut_xy((unsigned)clut & 0xFFFF, &cx, &cy);
    unsigned int r = 0, g = 0, b = 0, n = 0;
    for (int i = 0; i < 16; i++)
    {
        const unsigned short v = d2_vram_rd(cx + i, cy);
        if (!v) continue;
        r += v & 31; g += (v >> 5) & 31; b += (v >> 10) & 31; n++;
    }
    uint32_t rgb = 0x808080;
    if (n) rgb = ((r * 255 / (31 * n)) & 255) | (((g * 255 / (31 * n)) & 255) << 8) | (((b * 255 / (31 * n)) & 255) << 16);
    e.clut = clut; e.cver = cver; e.rgb = rgb;
    return rgb;
}

// ---------------------------------------------------------------- cache de regioes de textura decodificadas
#define TEX_SLOTS 64
#define TEX_BYTES 4096
struct TexSlot
{
    unsigned int key0, key1, key2;     // identificam a regiao e variante aditiva/CLUT
    unsigned int sig;
    unsigned int gen;            // muda a cada nova decodificacao do slot
    unsigned int use;            // carimbo do ultimo uso (o RDP pode ainda nao ter lido os dados)
    unsigned short wpad, h;      // largura (com padding) e altura em texels
    unsigned char valid;
    unsigned char data[TEX_BYTES] __attribute__((aligned(16)));
};
static TexSlot *s_slots;
static unsigned int s_dbgHit, s_dbgMiss, s_dbgTex, s_dbgTexStep; static int s_dbgPath; static unsigned int s_dbgPM[4], s_dbgPT[4];
#define PAL_RING 64
static unsigned short s_palRing[PAL_RING][256] __attribute__((aligned(16)));
static unsigned int s_palUse[PAL_RING];
static int s_palIdx;
#if D2_LOG
unsigned int d2_ph_acc[D2PH_N]; int d2_ph_stack[8], d2_ph_sp; unsigned int d2_ph_t;
#endif

// A1: sync seletivo nos comandos crus do overlay (como no Mega Man X4 N64): cada recurso do RDP fica "ocupado" quando uma
// primitiva (ou uma carga) pode estar usando-o; o SYNC correspondente so vai no comando quando o recurso esta ocupado.
//   s_busyPipe: primitiva desde o ultimo SYNC_PIPE (exigido antes de SET_TEX_IMAGE)
//   s_busyTmem: primitiva desde o ultimo SYNC_LOAD (exigido antes de LOAD_TILE/LOAD_TLUT)
//   s_busyTile: bit 0 = TILE0 (primitivas), bit 6 = TILE6 (LOAD_TILE da janela), bit 7 = TILE7 (LOAD_TLUT); SYNC_TILE zera
// A sincronizacao automatica da rdpq continua ligada para as chamadas rdpq_* (modo, recorte, retangulos, triangulos da CPU):
// estas marcas sao conservadoras (qualquer primitiva marca tudo).
static uint8_t s_busyPipe = 1, s_busyTmem = 1, s_busyTile = 0xFF;
#if D2_LOG
static unsigned s_syEmit, s_sySkip;   // SYNCs emitidos / evitados pelos comandos crus (por quadro, impressos em [estado])
#endif
#ifdef D2_SYNC_SELETIVO
static inline void d2_drawn(void) { s_busyPipe = 1; s_busyTmem = 1; s_busyTile |= 1; }
#else
static inline void d2_drawn(void) {}   // padrao: o microcodigo sempre sincroniza (versao medida como mais rapida no Ares)
#endif
#if D2_DPC_HUD
static unsigned d2_hud_cpu_ticks, d2_hud_frame_ticks, *d2_hud_end_mark;
extern "C" { int d2_hud_felony, d2_hud_cops, d2_hud_cars; }   // escritos pelo motor a cada passo (diagnostico de lentidao)
#endif
static unsigned int s_useCounter, s_doneCounter;     // carimbos de uso x ultimo ponto em que o RDP comprovadamente terminou
static unsigned int s_endStamp[2];
static unsigned int s_waitN[8], s_waitC[8];
static inline unsigned int d2_cp0_count(void) { unsigned int c; __asm__ volatile("mfc0 %0,$9" : "=r"(c)); return c; }
static void rdp_wait_idle_s(int site) { d2_ph_push(D2PH_WAIT_RDP); const unsigned int t0 = d2_cp0_count(); rspq_wait(); d2_ph_pop(); s_waitC[site] += d2_cp0_count() - t0; s_waitN[site]++; s_doneCounter = s_useCounter; }
#define rdp_wait_idle() rdp_wait_idle_s(0)
static int s_palClut = -1, s_palFmt = -1;
static unsigned int s_palVer;

static int s_curRgbaMode = 0;
static int s_palIA = 0;              // paleta da TMEM em formato IA16 (so o alfa = brilho do texel): quads de 4 bits no modo SUBTRACT
static BlendMode s_curBlend = BM_NONE;

static inline unsigned short conv_color(unsigned short v)
{
    // PS1: xBBBBBGGGGGRRRRR (0x0000 = transparente) -> RDP: RRRRRGGGGGBBBBBA
    return (unsigned short)(((v & 31) << 11) | (((v >> 5) & 31) << 6) | (((v >> 10) & 31) << 1) | (v != 0));
}

static inline uint32_t psx_to_rgba32(unsigned short v)
{
    if (v == 0) return 0;
    const int r5 = v & 31, g5 = (v >> 5) & 31, b5 = (v >> 10) & 31;
    const int r = (r5 << 3) | (r5 >> 2);
    const int g = (g5 << 3) | (g5 >> 2);
    const int b = (b5 << 3) | (b5 >> 2);
    const int maxc = r > g ? (r > b ? r : b) : (g > b ? g : b);
    if (maxc == 0) return 0;
    int r_norm = (r * 255) / maxc;
    int g_norm = (g * 255) / maxc;
    int b_norm = (b * 255) / maxc;
    if (r_norm > 255) r_norm = 255;
    if (g_norm > 255) g_norm = 255;
    if (b_norm > 255) b_norm = 255;
    return ((uint32_t)r_norm << 24) | ((uint32_t)g_norm << 16) | ((uint32_t)b_norm << 8) | (uint32_t)maxc;
}
static inline unsigned short pal_word(int x, int y)
{
    if (!s_palIA) return d2_vram_rdn(x, y);
    return (unsigned short)(psx_to_rgba32(d2_vram_rd(x, y)) & 255);   // IA16: intensidade 0, alfa = max(r,g,b) como no RGBA32
}

struct PalEnt { int clut; unsigned int sig, gen, use, vw, cver; int valid, bank; unsigned short pal[16] __attribute__((aligned(16))); };
#define PAL_CACHE 1024
static PalEnt s_palCache[PAL_CACHE];
// copias de paleta reescritas enquanto a anterior ainda podia estar na fila do RDP (ver upload_pal_bank_slow)
#define PAL16_RING 256
static unsigned short s_pal16Ring[PAL16_RING][16] __attribute__((aligned(16)));
static unsigned int s_pal16RingUse[PAL16_RING];
static int s_pal16RingPos;
static short s_palRingOf[PAL_CACHE];   // copia do anel em uso por entrada, + 1 (0: a da propria entrada)
static inline const unsigned short *pal_data(const PalEnt *e) { const int r = s_palRingOf[e - s_palCache]; return r ? s_pal16Ring[r - 1] : e->pal; }


struct UploadState
{
    TexSlot *slot;
    unsigned int gen;
    int clut, fmt;
    unsigned int palVer;
    struct PalEnt *palEnt;
    unsigned int palGen;
} s_lastUp;
static unsigned int s_genCounter;

// ---------------------------------------------------------------- VRAM "sombra" (4 bits): x >= 512 ja no formato do RDP (nibbles trocados)
// 512 palavras x 512 linhas; convertida por celula (64 x 32 palavras) sob demanda, sempre que a celula da VRAM mudou
#define SH_W 512
static unsigned int s_shLastUse;
static int s_upOu, s_upOv;                         // origem (em texels) da regiao que ficou na TMEM: coordenadas de textura = (u - ou, v - ov)
static TexSlot s_shTag;
static int s_winBase = -1;          // base (0/512 bytes) da imagem de textura ativa para a janela; -1 = outra imagem
static unsigned int s_cBankHitX, s_dCntP, s_dTicks, s_tTicks, s_nTri, s_nClip, s_clipTicks, s_upTicks, s_nSub, s_palT, s_winHitT, s_winMissT, s_regT, s_vwFrame, s_nHitVw;
static inline unsigned int cnt0(void) { unsigned int c; __asm__ volatile("mfc0 %0,$9" : "=r"(c)); return c; }
static unsigned int s_cLdSh, s_cLdReg, s_cLdWin, s_cTlut, s_cWinHit, s_cCalls;   // contadores por quadro (uploads de textura / paleta)                            // so o endereco e usado (marca "TMEM carregada a partir da sombra")
static struct { unsigned int k0, k1, sig; } s_shLast;

static inline void d2_perf_tlut_upload(const void *pal, int idx, int n) {
    rdpq_tex_upload_tlut(pal, idx, n);
    s_busyTile |= 0x80;   // A1: a carga pela rdpq tambem usa o TILE7 (o proximo LoadTlut cru precisa saber)
}
#define rdpq_tex_upload_tlut d2_perf_tlut_upload

static inline void d2_perf_load_tile(rdpq_tile_t tile, int s0, int t0, int s1, int t1) {
    rdpq_load_tile(tile, s0, t0, s1, t1);
    s_busyTile |= (uint8_t)(1u << (tile & 7));   // A1: o descritor usado pela carga fica ocupado
}
#define rdpq_load_tile d2_perf_load_tile

static inline size_t d2_perf_upload_sub(rdpq_tile_t tile, const surface_t *surf, const rdpq_texparms_t *parms, int s0, int t0, int s1, int t1) {
    return rdpq_tex_upload_sub(tile, surf, parms, s0, t0, s1, t1);
}
#define rdpq_tex_upload_sub d2_perf_upload_sub

// o RDP le a metade direita da VRAM (paginas de textura) por DMA: antes de reescreve-la, espera ele terminar
extern "C" void d2_vram_r_barrier(void) { if (s_shLastUse > s_doneCounter) rdp_wait_idle_s(1); }
extern "C" void d2_gpu_wait(void) { rdp_wait_idle_s(1); }   // mapa em tela cheia: troca os pedacos da textura no meio do quadro

// decodifica a regiao (u0,v0,w,h com passo step) da pagina (px,py) para o slot; retorna false se nao couber
static TexSlot *get_region(int px, int py, int fmt, int u0, int v0, int w, int h, int step, int *outW, int *outH, int *outWpad, int clut, int rgba_mode)
{
    const bool is_rgba32 = (rgba_mode != 0);
    const int sw = (w + step - 1) / step, sh = (h + step - 1) / step;
    int wpad;
    if (is_rgba32) wpad = (sw + 1) & ~1;
    else if (fmt == TF_4_BIT) wpad = (sw + 15) & ~15;
    else if (fmt == TF_8_BIT) wpad = (sw + 7) & ~7;
    else wpad = (sw + 3) & ~3;
    int bytes = is_rgba32 ? (wpad * 4 * sh) : (fmt == TF_4_BIT ? (wpad / 2) * sh : fmt == TF_8_BIT ? wpad * sh : wpad * 2 * sh);
    if (w <= 0 || h <= 0) return 0;
    if (is_rgba32)
    {
        if (((sw * 2 + 7) & ~7) * sh > 2048) return 0;
        if (bytes > TEX_BYTES) return 0;
    }
    else
    {
        if (bytes > 2048) return 0;   // com paleta: a metade alta da TMEM e da TLUT
    }
    *outW = sw; *outH = sh; *outWpad = wpad;

    unsigned int k0 = (unsigned)px | ((unsigned)py << 10) | ((unsigned)fmt << 20) | ((unsigned)step << 24) | ((unsigned)rgba_mode << 28);
    unsigned int k1 = ((unsigned)u0 & 0xFF) | (((unsigned)v0 & 0xFF) << 8) | (((unsigned)(w > 0 ? w - 1 : 0) & 0xFF) << 16) | (((unsigned)(h > 0 ? h - 1 : 0) & 0xFF) << 24);
    unsigned int k2 = is_rgba32 ? ((unsigned int)(clut & 0xFFFF) | ((unsigned int)rgba_mode << 16)) : 0;
    unsigned int hsh = (k0 * 0x9E3779B1u) ^ (k1 * 0x85EBCA6Bu) ^ (k2 * 0xC2B2AE35u);
    hsh ^= hsh >> 15; hsh *= 0x2C1B3C6Du; hsh ^= hsh >> 13;
    const unsigned int base = hsh % TEX_SLOTS;

    // palavras de VRAM que a regiao toca (para a assinatura)
    int wx, ww;
    if (fmt == TF_4_BIT) { wx = px + (u0 >> 2); ww = ((u0 + w - 1) >> 2) - (u0 >> 2) + 1; }
    else if (fmt == TF_8_BIT) { wx = px + (u0 >> 1); ww = ((u0 + w - 1) >> 1) - (u0 >> 1) + 1; }
    else { wx = px + u0; ww = w; }
    unsigned int sig = cell_signature(wx, py + v0, ww, h);
    if (is_rgba32 && fmt != TF_16_BIT)
    {
        int cx, cy; d2_clut_xy((unsigned)clut & 0xFFFF, &cx, &cy);
        sig ^= cell_signature(cx, cy, fmt == TF_4_BIT ? 16 : 256, 1);
    }

    TexSlot *s = 0;
    for (int i = 0; i < 4; i++)
    {
        TexSlot *c = &s_slots[(base + i) % TEX_SLOTS];
        if (c->valid && c->key0 == k0 && c->key1 == k1 && c->key2 == k2 && c->sig == sig) {
            c->use = ++s_useCounter; s_dbgHit++;
            return c;
        }
    }
    // precisa decodificar: so reutiliza um slot cujos dados o RDP ja terminou de ler
    for (int i = 0; i < 4 && !s; i++)
    {
        TexSlot *c = &s_slots[(base + i) % TEX_SLOTS];
        if (!c->valid || c->use <= s_doneCounter) s = c;
    }
    if (!s) { rdp_wait_idle_s(2); s = &s_slots[base]; }

    // decodifica
    s_dbgMiss++; s_dbgTex += sw * sh; s_dbgPM[fmt & 3]++; s_dbgPT[fmt & 3] += sw * sh; if (step > 1) s_dbgTexStep += sw * sh;
    unsigned char *dst = s->data;
    if (is_rgba32)
    {
        uint32_t *d32 = (uint32_t *)dst;
        int cx, cy; d2_clut_xy((unsigned)clut & 0xFFFF, &cx, &cy);
        for (int y = 0; y < sh; y++)
        {
            const int vy = py + v0 + y * step;
            uint32_t *d = d32 + y * wpad;
            if (fmt == TF_4_BIT)
            {
                for (int x = 0; x < sw; x++)
                {
                    int u = u0 + x * step;
                    unsigned int word = d2_vram_rd(px + (u >> 2), vy);
                    int idx = (word >> ((u & 3) * 4)) & 15;
                    unsigned short psx_col = d2_vram_rd(cx + idx, cy);
                    d[x] = psx_to_rgba32(psx_col);
                }
            }
            else if (fmt == TF_8_BIT)
            {
                for (int x = 0; x < sw; x++)
                {
                    int u = u0 + x * step;
                    unsigned int word = d2_vram_rd(px + (u >> 1), vy);
                    int idx = (word >> ((u & 1) * 8)) & 255;
                    unsigned short psx_col = d2_vram_rd(cx + idx, cy);
                    d[x] = psx_to_rgba32(psx_col);
                }
            }
            else
            {
                for (int x = 0; x < sw; x++)
                {
                    int u = u0 + x * step;
                    unsigned short psx_col = d2_vram_rd(px + u, vy);
                    d[x] = psx_to_rgba32(psx_col);
                }
            }
            for (int pb = sw; pb < wpad; pb++) d[pb] = 0;
        }
    }
    else
    {
        for (int y = 0; y < sh; y++)
        {
            const int vy = py + v0 + y * step;
            if (fmt == TF_4_BIT)
            {
                unsigned char *d = dst + y * (wpad / 2);
                int x = 0;
                if (step == 1 && (u0 & 3) == 0)
                {
                    // 4 texels (uma palavra da VRAM) por vez: troca os nibbles de cada byte (o RDP quer o texel da esquerda no nibble alto)
                    const int words = sw >> 2;
                    const int x0 = (px + (u0 >> 2)) & 1023;
                    unsigned short *d16 = (unsigned short *)d;
                    if (x0 >= 512 && x0 + words <= 1024)
                        memcpy(d16, &d2_vramR[(vy & 511) * 512 + (x0 - 512)], (size_t)words * 2);   // metade direita: ja no formato do RDP
                    else
                        for (int k = 0; k < words; k++) d16[k] = d2_vconv(d2_vram_rd(x0 + k, vy));
                    x = words << 2;
                }
                for (; x < sw; x++)
                {
                    int u = u0 + x * step;
                    unsigned int word = d2_vram_rd(px + (u >> 2), vy);
                    unsigned int n = (word >> ((u & 3) * 4)) & 15;
                    if (x & 1) d[x >> 1] |= (unsigned char)n; else d[x >> 1] = (unsigned char)(n << 4);
                }
                for (int pb = (sw + 1) >> 1; pb < (wpad >> 1); pb++) d[pb] = 0;
            }
            else if (fmt == TF_8_BIT)
            {
                unsigned char *d = dst + y * wpad;
                int x = 0;
                if (step == 1 && (u0 & 1) == 0)
                {
                    const int words = sw >> 1;
                    unsigned short *d16 = (unsigned short *)d;
                    const int x0 = (px + (u0 >> 1)) & 1023;
                    if (x0 >= D2_LC_X0 && x0 + words <= 512)
                    { const unsigned short *srcL = &d2_vramLc[(vy & 511) * D2_LC_W + x0 - D2_LC_X0]; for (int k = 0; k < words; k++) d16[k] = d2_vswap(d2_vconv(srcL[k])); }   // metade esquerda: desfaz os nibbles (copia unica no formato do RDP)
                    else
                        for (int k = 0; k < words; k++) { unsigned int wv = d2_vram_rd(x0 + k, vy); d16[k] = (unsigned short)((wv << 8) | (wv >> 8)); }
                    x = words << 1;
                }
                for (; x < sw; x++)
                {
                    int u = u0 + x * step;
                    unsigned int word = d2_vram_rd(px + (u >> 1), vy);
                    d[x] = (unsigned char)(word >> ((u & 1) * 8));
                }
                for (int pb = sw; pb < wpad; pb++) d[pb] = 0;
            }
            else
            {
                unsigned short *d = (unsigned short *)(dst + y * wpad * 2);
                for (int x = 0; x < sw; x++) d[x] = d2_vram_rdn(px + u0 + x * step, vy);
                for (int x = sw; x < wpad; x++) d[x] = 0;
            }
        }
    }
    data_cache_hit_writeback(dst, (bytes + 15) & ~15);
    s->key0 = k0; s->key1 = k1; s->key2 = k2; s->sig = sig; s->valid = 1; s->gen = ++s_genCounter; s->use = ++s_useCounter;
    return s;
}

static TexSlot s_winTag;
static bool s_leanTiles;              // TILE0 (CI4 64x64) e TILE6 (carga I8) configurados para a janela
static bool s_tmemWin;                // a TMEM (metade baixa) contem a janela s_win
static bool s_tmemDirty = true;       // TMEM ou TILE alterado: requer sincronizacao na proxima primitiva
// ---------------------------------------------------------------- bancos de paleta na TMEM (CI4): 16 bancos de 16 cores; o banco 0 fica
// para o caminho antigo, 1..15 sao um cache LRU (clut -> banco). Acerto = so troca o banco no TILE0 (1 comando).
static __attribute__((section(".bss.d2_hot"), aligned(16))) struct { int clut; unsigned int gen, lru; } s_bank[16];
static unsigned int s_bankLru;
static int s_curBank = -1;            // banco configurado no TILE0 da janela (-1 = desconhecido)
static int s_pbClut = -1; static unsigned int s_pbVw, s_pbCver;
static bool s_palDead = true;         // algo sobrescreveu a metade alta da TMEM: o RSP precisa esquecer os bancos 1..8
static bool s_rspPersp;               // o ultimo comando do overlay deixou a perspectiva ligada (so o chao)
static void banks_invalidate(void)
{
    s_palDead = true;
    for (int i = 0; i < 16; i++) s_bank[i].clut = -1;
    s_curBank = -1;
    s_pbClut = -1;
    s_lastUp.clut = -1;
    s_lastUp.palEnt = 0;
    s_lastUp.palGen = 0;
}

// ---------------------------------------------------------------- modos do RDP
static int s_lastTexFmt = -1;
static int s_lastTexRgbaMode = -1;
static int s_lastPalIA = -1;

struct ModeRaw { uint64_t som, comb; bool ok; };
static ModeRaw s_modeRaw[512];
static uint64_t s_somCur;
// liga/desliga a perspectiva sem o recalculo de modo do RSP (o modo pronto nao passa pela API de modos)
static void d2_set_persp(bool on)
{
#ifdef D2_ZBUF_CPU
    rdpq_mode_persp(on);
#else
    rdpq_set_other_modes_raw(on ? (s_somCur | SOM_TEXTURE_PERSP) : (s_somCur & ~SOM_TEXTURE_PERSP));
#endif
}
// ADD/ADD_QUARTER com textura de 4 bits de um matiz so: CI4 + TLUT IA16 (cor na SHADE), pela janela do RSP, sem converter para RGBA32
static bool s_addCI;
static void set_mode(bool textured, int fmt, BlendMode blend)
{
    int rgba_mode = 0;
    if (blend == BM_ADD) rgba_mode = 1;
    else if (blend == BM_ADD_QUATER_SOURCE) rgba_mode = 2;
    else if (blend == BM_SUBTRACT) rgba_mode = 3;
    // SUBTRACT com textura de 4 bits: o combinador so usa o alfa do texel (= max(r,g,b)), entao CI4 + TLUT IA16 reproduz o RGBA32 e vai pela janela/RSP
    const bool ciSub = textured && fmt == TF_4_BIT && (blend == BM_SUBTRACT || (s_addCI && blend != BM_NONE));
    const int modeBlend = rgba_mode;
    if (ciSub) rgba_mode = 0;
    const int newPalIA = ciSub ? 1 : 0;

    int key = (textured ? (1 + fmt) * 8 + (int)blend : (int)blend) | (s_addCI ? 0x800 : 0);
#ifdef D2_ZBUF_CPU
    if (s_zCur) key |= 0x1000;
#endif
    if (key == s_modeKey) return;
#if D2_LOG
    { extern unsigned d2_cntSetMode; d2_cntSetMode++; }
#endif
    s_modeKey = key; s_skyMode = false;
    s_curBlend = blend;

    if (textured)
    {
        const bool texIncompatible = (fmt != s_lastTexFmt) || (rgba_mode != s_lastTexRgbaMode) ||
                                     (newPalIA != s_lastPalIA) || (s_lastTexFmt < 0);
        if (texIncompatible)
        {
            s_lastUp.slot = 0;     // o estado de textura se perde se formato, modo RGBA ou modo TLUT mudar
            s_lastUp.clut = -1;
            s_lastUp.palEnt = 0;
            s_leanTiles = false;
            s_tmemWin = false;
            s_winBase = -1;
            s_curBank = -1;
            s_pbClut = -1;
            if (rgba_mode != s_curRgbaMode)
            {
                banks_invalidate();
            }
            s_curRgbaMode = rgba_mode;
            s_palIA = newPalIA;
            s_lastTexFmt = fmt;
            s_lastTexRgbaMode = rgba_mode;
            s_lastPalIA = newPalIA;
        }
    }
    // Modos nao texturizados (F3/F4/linhas) comprovadamente nao tocam TMEM, tiles nem TLUT: preserva o estado ativo

    s_perspOn = false;
#ifndef D2_ZBUF_CPU
    // O modo pronto (SOM + combinador) de cada chave e lido do RSP na primeira vez; depois sao 2 comandos em vez de ~12, na CPU e no RSP
    ModeRaw &mr = s_modeRaw[key & 0xFF | ((key >> 3) & 0x100)];
    if (__builtin_expect(mr.ok, 1))
    {
        track_ovl_switch(0);
        rdpq_set_other_modes_raw(mr.som);
        rdpq_set_combiner_raw(mr.comb);
        s_somCur = mr.som; s_rspPersp = false;
        return;
    }
#endif
    rdpq_set_mode_standard();
    rdpq_mode_antialias(AA_NONE);
    rdpq_mode_dithering(DITHER_NONE_NONE);
    rdpq_mode_filter(FILTER_POINT);

    const bool isRgba32 = (modeBlend != 0);
    const bool isSub = (blend == BM_SUBTRACT);

    int pa = 0;
    if (blend == BM_AVERAGE) pa = 128;
#ifdef D2_ZBUFFER
    const bool fogMux = s_zmodeCur && textured && blend == BM_NONE;
#else
    const bool fogMux = false;
#endif
    const bool mixCI = ciSub && blend == BM_AVERAGE;       // paleta mista (fonte): cor e alfa vem da TLUT IA16

    if (isRgba32)
    {
        if (textured)
        {
            if (isSub)
                rdpq_mode_combiner(RDPQ_COMBINER1((ZERO, ZERO, ZERO, ZERO), (TEX0, ZERO, SHADE, ZERO)));
            else
                rdpq_mode_combiner(RDPQ_COMBINER1((TEX0, ZERO, SHADE, ZERO), (TEX0, ZERO, SHADE, ZERO)));
            rdpq_mode_alphacompare(1);
            rdpq_mode_tlut(ciSub ? TLUT_IA16 : TLUT_NONE);
            rdpq_mode_blender(RDPQ_BLENDER((IN_RGB, IN_ALPHA, MEMORY_RGB, INV_MUX_ALPHA)));
        }
        else
        {
            if (isSub)
                rdpq_mode_combiner(RDPQ_COMBINER1((ZERO, ZERO, ZERO, ZERO), (ZERO, ZERO, ZERO, SHADE)));
            else
                rdpq_mode_combiner(RDPQ_COMBINER1((ZERO, ZERO, ZERO, SHADE), (ZERO, ZERO, ZERO, SHADE)));
            rdpq_mode_alphacompare(1);
            rdpq_mode_blender(RDPQ_BLENDER((IN_RGB, IN_ALPHA, MEMORY_RGB, INV_MUX_ALPHA)));
        }
    }
    else if (textured)
    {
        if (mixCI) rdpq_mode_combiner(RDPQ_COMBINER1((TEX0, ZERO, SHADE, ZERO), (ZERO, ZERO, ZERO, TEX0)));
        else if (pa) rdpq_mode_combiner(RDPQ_COMBINER1((TEX0, ZERO, SHADE, ZERO), (TEX0, ZERO, PRIM, ZERO)));
        else if (fogMux) rdpq_mode_combiner(RDPQ_COMBINER1((TEX0, ZERO, SHADE, ZERO), (ZERO, ZERO, ZERO, TEX0)));   // o alfa da SHADE e so da nevoa
        else    rdpq_mode_combiner(RDPQ_COMBINER_TEX_SHADE);
        rdpq_mode_alphacompare(1);
        rdpq_mode_tlut(mixCI ? TLUT_IA16 : fmt == TF_16_BIT ? TLUT_NONE : TLUT_RGBA16);
        if (pa)
        {
            rdpq_set_prim_color(RGBA32(255, 255, 255, pa));
            rdpq_mode_blender(RDPQ_BLENDER((IN_RGB, IN_ALPHA, MEMORY_RGB, INV_MUX_ALPHA)));
        }
        else rdpq_mode_blender(0);
    }
    else
    {
        if (pa)
        {
            rdpq_mode_combiner(RDPQ_COMBINER1((ZERO, ZERO, ZERO, SHADE), (ZERO, ZERO, ZERO, PRIM)));
            rdpq_set_prim_color(RGBA32(255, 255, 255, pa));
            rdpq_mode_blender(RDPQ_BLENDER((IN_RGB, IN_ALPHA, MEMORY_RGB, INV_MUX_ALPHA)));
        }
        else
        {
            rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
            rdpq_mode_blender(0);
        }
    }
#ifdef D2_ZBUF_CPU
    if (s_zCur) rdpq_mode_zbuf(true, blend == BM_NONE);    // so primitivos com Z por vertice chegam aqui; semitransparentes testam e nao escrevem
#else
    rspq_wait();
    mr.som = rdpq_get_other_modes_raw() & 0x00FFFFFFFFFFFFFFull; mr.comb = rdpq_get_combiner_raw() & 0x00FFFFFFFFFFFFFFull; mr.ok = true;
    // nevoa: so escolhe as entradas do misturador (IN_RGB * SHADE_ALPHA + FOG_RGB * resto); quem liga e o RSP, junto com o Z (D2G_Bind)
    if (fogMux)
    {
        mr.som |= 0x0AF00000ull;
        // anti-aliasing reduzido, sem ler a tela: a borda grava so a cobertura e a saida de video mistura com os vizinhos (d2_vi_mode). WRAP em vez
        // de CLAMP porque, com a nevoa ligada, o CLAMP somaria a cobertura 'cheia' que o RDP supoe quando nao le a tela e apagaria a borda.
        // Aqui fica desligado; o RSP inverte os bits junto com o Z (D2G_Bind)
        mr.som = (mr.som & ~(SOM_COVERAGE_DEST_MASK | SOM_AA_ENABLE)) | D2_NOAA_COV;
        rdpq_set_other_modes_raw(mr.som);
    }
    s_somCur = mr.som;
#endif
}

extern "C" void d2_rdp_invalidate_backend_cache(void)
{
    rdpq_sync_pipe();
    rdpq_sync_load();
    rdpq_sync_tile();

    // Restaura o scissor ativo do backend do Driver 2
    rdpq_set_scissor(s_scx0, s_scy0, s_scx1, s_scy1);

    s_modeKey = -1;
    s_batchKey = -1;
    s_perspOn = false;
    s_curRgbaMode = -1;
    s_curBlend = (BlendMode)-1;
    s_lastTexFmt = -1;
    s_lastTexRgbaMode = -1;
    s_lastPalIA = -1;

    memset(&s_lastUp, 0, sizeof(s_lastUp));
    s_lastUp.clut = -1;
    s_lastUp.palVer = (unsigned int)-1;

    s_shLast.k0 = 0;
    s_shLast.k1 = 0;
    s_shLast.sig = 0;

    s_leanTiles = false;
    s_tmemWin = false;
    s_winBase = -1;
    s_curBank = -1;
    s_pbClut = -1;
    banks_invalidate();
}


// Console real (o Ares nao reproduz): em menus, logos e telas de carregamento um bloco da imagem saia com o conteudo de
// outro bloco (o "D" do titulo no topo, um retangulo preto no texto legal). Fora do jogo (d2_fe_safe, ligado pelo motor)
// a CPU espera o RDP terminar o que ja foi enviado antes de qualquer carga de textura/paleta ou troca de descritor:
// nenhuma carga alcanca uma primitiva anterior. Essas telas nao tem orcamento de quadro; o jogo nao passa por aqui.
int d2_fe_safe = 1;
#ifndef D2_FE_NO_SERIAL
static inline void d2_fe_serial(void) { if (__builtin_expect(d2_fe_safe, 0)) rdp_wait_idle_s(6); }
#else
static inline void d2_fe_serial(void) {}
#endif

// ---------------------------------------------------------------- paletas nativas para o RSP
// Tabela com as paletas ja no formato do RDP: 32 bytes por CLUT, primeiro RGBA16 (1..1024), depois IA16 (chave + 1024, quads SUBTRACT).
// So as celulas da VRAM que mudaram sao reconvertidas. O RSP acha o endereco sozinho pela chave.
static unsigned short s_palTab[2 * D2_CLUT_MAX][16] __attribute__((aligned(16)));
static unsigned int s_palTabVer[D2_CLUT_MAX];
static unsigned int s_palTabVw = 0xFFFFFFFFu; static int s_palTabN;
static inline unsigned short d2_pal_ia(unsigned short v)
{
    if (v == 0) return 0;
    const unsigned r = v & 31, g = (v >> 5) & 31, b = (v >> 10) & 31;
    unsigned m = r > g ? r : g; if (b > m) m = b;
    return (unsigned short)(0xFF00 | (m << 3) | (m >> 2));   // intensidade 255: o SUBTRACT ignora a cor do texel; o ADD (s_addCI) usa cor * 1,0
}
// Matiz comum da paleta (0xRRGGBB, maior canal = 255) ou 0 se as cores nao tem o mesmo matiz. As luzes noturnas do jogo usam
// paletas de cinza; o desvio aceito (3 em 31) e o do arredondamento de 5 bits das cores do PS1.
static unsigned int s_palHue[D2_CLUT_MAX];
// Transparencia do PS1 por cor (bit STP): numa primitiva semitransparente so as cores com STP misturam, as outras saem opacas.
// Tipo da paleta: 0 = todas misturam; 1 = mistas e de um matiz so (fonte: a tabela IA16 guarda cor e alfa 50%/100% por cor);
// 2 = nenhuma mistura, ou mistas de varios matizes (desenha opaco)
static unsigned char s_palStp[D2_CLUT_MAX];
static unsigned int d2_pal_hue(const unsigned short *q)
{
    int m = 0, H[3] = { 0, 0, 0 };
    for (int k = 0; k < 16; k++)
    {
        const int c[3] = { q[k] & 31, (q[k] >> 5) & 31, (q[k] >> 10) & 31 };
        const int a = c[0] > c[1] ? (c[0] > c[2] ? c[0] : c[2]) : (c[1] > c[2] ? c[1] : c[2]);
        if (a > m) { m = a; H[0] = c[0]; H[1] = c[1]; H[2] = c[2]; }
    }
    if (!m) return 0xFFFFFFu;
    for (int k = 0; k < 16; k++)
    {
        const int c[3] = { q[k] & 31, (q[k] >> 5) & 31, (q[k] >> 10) & 31 };
        const int a = c[0] > c[1] ? (c[0] > c[2] ? c[0] : c[2]) : (c[1] > c[2] ? c[1] : c[2]);
        for (int i = 0; i < 3; i++) { const int e = c[i] * m - H[i] * a; if (e > 3 * m || e < -3 * m) return 0; }
    }
    return ((unsigned)(H[0] * 255 / m) << 16) | ((unsigned)(H[1] * 255 / m) << 8) | (unsigned)(H[2] * 255 / m);
}
static __attribute__((noinline)) void pal_tab_refresh(void)
{
    const int n = d2_clut_n;
    bool waited = false;
    for (int i = 0; i < n; i++)
    {
        const unsigned c = d2_clut_cell[i];
        const unsigned int ver = s_cellVer[(c >> 11) * 16 + ((c & 63) >> 2)];
        if (i < s_palTabN && s_palTabVer[i] == ver) continue;
        s_palTabVer[i] = ver;
        unsigned short t[16]; const unsigned short *src = d2_clut_pool[i]; unsigned short *dst = s_palTab[i];
        unsigned diff = 0;
        for (int k = 0; k < 16; k++) { t[k] = d2_ps1_to_rdp(src[k]); diff |= t[k] ^ dst[k]; }
        if (i < s_palTabN)
        {
            if (!diff) continue;
            // a copia antiga pode estar na fila do RDP: espera uma vez e faz o RSP esquecer os bancos
            if (!waited) { waited = true; rdp_wait_idle_s(3); }
            s_palDead = true;
        }
        unsigned short *ia = s_palTab[i + D2_CLUT_MAX];
        for (int k = 0; k < 16; k++) { dst[k] = t[k]; ia[k] = d2_pal_ia(src[k]); }
        s_palHue[i] = d2_pal_hue(src);
        {
            int ns = 0, no = 0;
            for (int k = 0; k < 16; k++) if (src[k]) { if (src[k] & 0x8000) ns++; else no++; }
            const int kind = !no ? 0 : (ns && s_palHue[i]) ? 1 : 2;
            s_palStp[i] = (unsigned char)kind;
            if (kind == 1)
            {
                for (int k = 0; k < 16; k++) ia[k] = (unsigned short)(((ia[k] & 255) << 8) | (!src[k] ? 0 : (src[k] & 0x8000) ? 128 : 255));
            }
        }
        data_cache_hit_writeback(dst, 32); data_cache_hit_writeback(ia, 32);
    }
    s_palTabN = n; s_palTabVw = s_vramWrites;
}
static inline unsigned d2_pal_key(int clut) { unsigned h = (unsigned)clut & 0xFFFF; if (h - 1u >= (unsigned)d2_clut_n) h = 1; return s_palIA ? h + D2_CLUT_MAX : h; }
// mistura efetiva de uma primitiva semitransparente de 4 bits, conforme os bits STP da paleta (liga s_addCI para a paleta mista)
static inline BlendMode stp_blend(BlendMode bm, int clut)
{
    if (bm == BM_NONE || s_texFormat != TF_4_BIT) return bm;
    if (s_palTabVw != s_vramWrites || s_palTabN != d2_clut_n) pal_tab_refresh();
    const unsigned h = (unsigned)(clut & 0xFFFF) - 1u;
    if (h >= (unsigned)d2_clut_n || !s_palStp[h]) return bm;
    if (s_palStp[h] == 1 && bm == BM_AVERAGE) { s_addCI = true; return bm; }
    return BM_NONE;
}
// deixa TILE0/TILE6 e o estado do RSP prontos para os comandos que decidem a textura sozinhos
static __attribute__((noinline)) void d2w_ready_slow(void)
{
    if (s_palTabVw != s_vramWrites || s_palTabN != d2_clut_n) pal_tab_refresh();
    if (!s_leanTiles)
    {
        track_ovl_switch(0);
        rdpq_set_tile(TILE6, FMT_I8, 0, 32, NULL);
        rdpq_set_tile(TILE0, FMT_CI4, 0, 32, NULL);
        rdpq_set_tile_size(TILE0, 0, 0, 64, 64);
        s_leanTiles = true;
    }
    track_ovl_switch(s_d2gpuOvl);
    rspq_write(s_d2gpuOvl, D2G_CMD_RESYNC, s_palDead ? 1 : 0, PhysicalAddr(s_palTab), PhysicalAddr(d2_vramLc), PhysicalAddr(d2_vramR));
    s_palDead = false; s_tmemWin = false; s_pbClut = -1;
}
static inline void d2w_ready(void)
{
    if (__builtin_expect(!s_leanTiles | s_palDead | (s_palTabVw != s_vramWrites) | (s_palTabN != d2_clut_n), 0)) d2w_ready_slow();
}
#ifdef D2_VRAM_LEAN
#error "D2_VRAM_LEAN ainda nao tem suporte nos comandos *W do RSP"
#endif
// depois de um comando *W a CPU nao sabe mais qual janela/paleta esta na TMEM
static inline void d2w_done(bool persp)
{
    s_tmemWin = false; s_pbClut = -1; s_winBase = -1; s_perspOn = false; s_rspPersp = persp;
    s_lastUp.slot = &s_winTag; s_lastUp.clut = -1;
    __rdpq_autosync_use(AUTOSYNC_PIPE | AUTOSYNC_TILE(0) | AUTOSYNC_TILE(6) | AUTOSYNC_TILE(7) | AUTOSYNC_TMEM(0));
    s_tmemDirty = false;
}

// ---------------------------------------------------------------- D2_TEXWIN: janela fixa de 64x64 texels (CI4, 2 KB) na TMEM
// Em vez de carregar o retangulo exato de cada triangulo, carrega uma janela de 64x64 da VRAM sombra e mantem enquanto os
// triangulos seguintes couberem nela (mesma pagina, VRAM nao alterada). A carga e um unico LOAD_TILE (tiles fixos).
static __attribute__((section(".bss.d2_hot"), aligned(16))) struct { int px, py, wu0, wv0; unsigned int sig, vw; } s_win;
#ifndef D2_WINALIGN
#define D2_WINALIGN 16
#endif
#if D2_LOG
static unsigned int s_codeHist[256];
struct D2Pks { const char *f; int line, c; unsigned n; };
static D2Pks s_pks[200]; static int s_pksN;
extern "C" void d2_pks(const char *f, int line, int c)
{
    int i = 0; while (i < s_pksN && !(s_pks[i].line == line && s_pks[i].c == c && s_pks[i].f == f)) i++;
    if (i == s_pksN) { if (s_pksN >= 200) return; s_pks[i].f = f; s_pks[i].line = line; s_pks[i].c = c; s_pksN++; }
    s_pks[i].n++;
}
#endif
static unsigned int s_tkGround, s_tkFt4, s_tkDirect, s_nGround, s_nFt4, s_nDirect, s_nCarQ;
static unsigned int s_dbgMissPage, s_dbgMissRange, s_dbgBigW, s_dbgBigH;
static bool upload_pal(int clut);

#if D2_LOG
unsigned d2_cntSetMode;
int d2_cur_region = -1;
#endif
#ifdef D2_TEX_STATS
// B1: pares (regiao, pagina, paleta) usados pelo desenho, com a caixa de UV de cada par e o numero de usos; base para
// dimensionar o atlas CI4 por regiao. Tabela aberta de 4096 entradas (so na ROM de medicao).
struct D2AtlasEnt { int16_t reg; uint8_t page, fmt; uint16_t clut; uint8_t u0, v0, u1, v1; uint32_t n; };
static D2AtlasEnt s_atlas[4096];
static int s_atlasN, s_atlasFull;
static void d2_atlas_note(int px, int py, int clut, int u0, int v0, int w, int h)
{
    const int page = ((px >> 6) & 15) | ((py >> 8) & 1) << 4;
    const int fmt = (int)s_texFormat & 3;
    const int reg = d2_cur_region;
    uint32_t hsh = ((uint32_t)reg * 2654435761u) ^ ((uint32_t)page * 40503u) ^ ((uint32_t)clut * 2246822519u) ^ (uint32_t)fmt;
    for (int i = 0; i < 4096; i++)
    {
        D2AtlasEnt &e = s_atlas[(hsh + i) & 4095];
        if (e.n == 0)
        {
            if (s_atlasN >= 4000) { s_atlasFull++; return; }
            e.reg = (int16_t)reg; e.page = (uint8_t)page; e.fmt = (uint8_t)fmt; e.clut = (uint16_t)clut;
            e.u0 = (uint8_t)u0; e.v0 = (uint8_t)v0; e.u1 = (uint8_t)(u0 + w - 1 > 255 ? 255 : u0 + w - 1); e.v1 = (uint8_t)(v0 + h - 1 > 255 ? 255 : v0 + h - 1);
            e.n = 1; s_atlasN++; return;
        }
        if (e.reg == reg && e.page == page && e.clut == (uint16_t)clut && e.fmt == fmt)
        {
            if (u0 < e.u0) e.u0 = (uint8_t)u0;
            if (v0 < e.v0) e.v0 = (uint8_t)v0;
            { const int uu = u0 + w - 1 > 255 ? 255 : u0 + w - 1; if (uu > e.u1) e.u1 = (uint8_t)uu; }
            { const int vv = v0 + h - 1 > 255 ? 255 : v0 + h - 1; if (vv > e.v1) e.v1 = (uint8_t)vv; }
            e.n++; return;
        }
    }
}
static void d2_atlas_dump(void)
{
    debugf("[atlas] inicio entradas=%d cheia=%d\n", s_atlasN, s_atlasFull);
    for (int i = 0; i < 4096; i++)
    {
        const D2AtlasEnt &e = s_atlas[i];
        if (e.n) debugf("[atlas] r=%d pg=%u fmt=%u clut=%04x uv=%u,%u-%u,%u n=%lu\n", e.reg, e.page, e.fmt, e.clut, e.u0, e.v0, e.u1, e.v1, (unsigned long)e.n);
    }
    debugf("[atlas] fim\n");
    {
      for (int h = 0; h < 2; h++) { char b[400]; int o = snprintf(b, sizeof b, "[vram_uso] y%d", h * 256);
        for (int x = 0; x < 16; x++) o += snprintf(b + o, sizeof b - o, " x%d=%u/%u", x * 64, d2_vramUseW[h * 16 + x], d2_vramUseR[h * 16 + x]);
        debugf("%s (escritas/leituras)\n", b); } }
}
#endif
static bool upload_win(int px, int py, int clut, int u0, int v0, int w, int h)
{
#ifdef D2_UPTRACE
    { extern int CameraCnt; if ((CameraCnt % 150) == 0 && CameraCnt >= 300) debugf("[ut] %d %d %d %d %d %d %d %d\n", CameraCnt, px, py, clut | (s_palIA ? 0x10000 : 0), u0, v0, w, h); }
#endif
#ifdef D2_TEX_STATS
    d2_atlas_note(px, py, clut, u0, v0, w, h);
    { d2_vram_use(d2_vramUseR, px + (u0 >> 2), py + v0, (w + 3) >> 2, h); }
#endif
    s_cCalls++;
    const int key = (int)d2_pal_key(clut);
    const bool hit = s_tmemWin && s_leanTiles && s_win.vw == s_vramWrites && s_win.px == px && s_win.py == py && u0 >= s_win.wu0 && u0 + w <= s_win.wu0 + 64 && v0 >= s_win.wv0 && v0 + h <= s_win.wv0 + 64;
    if (hit && s_pbClut == key && !s_palDead) { s_cWinHit++; s_upOu = s_win.wu0; s_upOv = s_win.wv0; s_lastUp.slot = &s_winTag; return true; }
    d2_fe_serial();
    d2w_ready();
    const uint32_t a1 = (uint32_t)((px >> 6) | (py >> 4)), a3 = ((uint32_t)u0 << 24) | ((uint32_t)v0 << 16) | ((uint32_t)w << 8) | (uint32_t)h;
    track_ovl_switch(s_d2gpuOvl);
    __rdpq_autosync_use(AUTOSYNC_PIPE | AUTOSYNC_TILE(0) | AUTOSYNC_TILE(6) | AUTOSYNC_TILE(7) | AUTOSYNC_TMEM(0));
    s_pbClut = key; s_winBase = -1; s_perspOn = false; s_rspPersp = false; s_lastUp.clut = -1;
    if (hit && s_tmemWin)
    {
        rspq_write(s_d2gpuOvl, D2G_CMD_BIND, 0, a1, (uint32_t)key, a3);
        s_upOu = s_win.wu0; s_upOv = s_win.wv0; s_lastUp.slot = &s_winTag; return true;
    }

    // Origem em grade de 32 texels quando o quad cabe (poucas posicoes possiveis => mais reaproveitamento entre quads vizinhos);
    // senao, centralizada e alinhada a 16 para cobrir o maximo de quads vizinhos do mesmo modelo
    int gu = u0 & ~31, gv = v0 & ~31;
    if (u0 + w > gu + 64 || gu + 64 > 256) gu = -1;
    if (v0 + h > gv + 64 || gv + 64 > 256) gv = -1;
    int opt_wu = (u0 + (w >> 1)) - 32;
    if (opt_wu < 0) opt_wu = 0;
    if (opt_wu > 192) opt_wu = 192;
    int wu0 = opt_wu & ~15;
    if (u0 < wu0) wu0 = u0 & ~15;
    if (u0 + w > wu0 + 64) wu0 = ((u0 + w - 64) + 15) & ~15;
    if (wu0 + 64 > 256) wu0 = 192;
    if (wu0 < 0) wu0 = 0;
    if (gu >= 0) wu0 = gu;

    int opt_wv = (v0 + (h >> 1)) - 32;
    if (opt_wv < 0) opt_wv = 0;
    if (opt_wv > 192) opt_wv = 192;
    int wv0 = opt_wv & ~15;
    if (v0 < wv0) wv0 = v0 & ~15;
    if (v0 + h > wv0 + 64) wv0 = ((v0 + h - 64) + 15) & ~15;
    if (wv0 + 64 > 256) wv0 = 192;
    if (wv0 < 0) wv0 = 0;
    if (gv >= 0) wv0 = gv;
    // (mesma regra de D2G_WinAxis em rsp_d2gpu.S; o bit 0 obriga a carga, para a origem ser exatamente esta)
    s_win.px = px; s_win.py = py; s_win.wu0 = wu0; s_win.wv0 = wv0; s_win.vw = s_vramWrites;
    rspq_write(s_d2gpuOvl, D2G_CMD_BIND, 1, a1, (uint32_t)key, a3);
    s_cLdWin++;
    s_tmemWin = true;
    s_tmemDirty = true;
    s_upOu = wu0; s_upOv = wv0; s_lastUp.slot = &s_winTag;
    return true;
}

static __attribute__((noinline, cold)) bool upload_region_slow(int page, int clut, int u0, int v0, int w, int h, int step, int px, int py)
{
    if (s_rspPersp) { d2_set_persp(false); s_rspPersp = false; s_batchKey = -1; }
    s_upOu = u0; s_upOv = v0;
    int sw, sh, wpad;
    bool useShadow = false;
    int ua = 0, e0 = 0, e1 = 0;
    if (!s_curRgbaMode && s_texFormat == TF_4_BIT && step == 1)
    {
        ua = u0 & ~15;
        e0 = (u0 - ua) & ~1; e1 = ((u0 - ua) + w + 1) & ~1;
        useShadow = ((((e1 - e0) >> 1) + 7) & ~7) * h <= 2048;
    }
    TexSlot *slot = useShadow ? &s_shTag : get_region(px, py, s_texFormat, u0, v0, w, h, step, &sw, &sh, &wpad, clut, s_curRgbaMode);
    if (!slot) return false;
    unsigned int shK0 = 0, shK1 = 0, shSig = 0;
    if (useShadow)
    {
        const int wx = px + (u0 >> 2), ww = ((u0 + w - 1) >> 2) - (u0 >> 2) + 1;
        shSig = cell_signature(wx, py + v0, ww, h);
        shK0 = (unsigned)px | ((unsigned)py << 10) | ((unsigned)u0 << 20);
        shK1 = (unsigned)v0 | ((unsigned)w << 8) | ((unsigned)h << 20);
        s_shLastUse = ++s_useCounter;
        s_upOu = ua + ((u0 - ua) & ~1);   // origem da carga direta (mesma em acerto e em carga nova)
    }

    if (!s_curRgbaMode)
    {
        const bool paletted = s_texFormat != TF_16_BIT;
        const int pkey = clut | (s_palIA ? 0x10000 : 0);
        if (false) {}
        else if (paletted && (s_lastUp.clut != pkey || s_lastUp.fmt != s_texFormat || s_lastUp.palVer != s_vramWrites || s_lastUp.slot == 0))
        {
            int cx, cy; d2_clut_xy((unsigned)clut & 0xFFFF, &cx, &cy);
            const int n = s_texFormat == TF_4_BIT ? 16 : 256;
            s_palIdx = (s_palIdx + 1) % PAL_RING;
            if (s_palUse[s_palIdx] > s_doneCounter) rdp_wait_idle_s(4);
            unsigned short *pal = s_palRing[s_palIdx];
            for (int i = 0; i < n; i++) pal[i] = pal_word(cx + i, cy);
            data_cache_hit_writeback(pal, n * 2);
            rdpq_tex_upload_tlut(pal, 0, n); s_cTlut++; s_winBase = -1; if (n > 16) banks_invalidate(); else s_bank[0].clut = -1;
            if (n > 16) banks_invalidate();
            s_palUse[s_palIdx] = ++s_useCounter;
            s_lastUp.clut = pkey; s_lastUp.fmt = s_texFormat; s_lastUp.palVer = s_vramWrites; s_lastUp.palEnt = 0;
        }
        else if (s_texFormat == TF_8_BIT)
        {
            // paleta de 256 cores: reenvia a cada bloco (algo sobrescreve a metade alta da TMEM entre triangulos; corrigia o loading)
            rdpq_tex_upload_tlut(s_palRing[s_palIdx], 0, 256); s_cTlut++; banks_invalidate();
            s_palUse[s_palIdx] = ++s_useCounter;
        }
    }
    if (useShadow)
    {
        if (s_lastUp.slot != slot || s_shLast.k0 != shK0 || s_shLast.k1 != shK1 || s_shLast.sig != shSig)
        {
            // carga direta da sombra (como a janela): bytes [e0/2, e1/2) das linhas v0..v0+h, origem da textura em ua+e0
            const int e0 = (u0 - ua) & ~1, e1 = ((u0 - ua) + w + 1) & ~1, nb = (e1 - e0) >> 1, pitch = (nb + 7) & ~7;
            const unsigned short *vimg; int vcb, vwb; int vkb;
            if (px >= 512) { vimg = d2_vramR; vcb = 512; vwb = 1024; vkb = 0; }
            else if (px >= D2_LC_X0) { vimg = d2_vramLc; vcb = D2_LC_X0; vwb = D2_LC_W * 2; vkb = 1024; }
            else { vimg = d2_fb_get(); vcb = 0; vwb = D2_LC_X0 * 2; vkb = 2048; }
            int bx = (px - vcb) * 2 + ((ua + e0) >> 1); const int by = py + v0, base = (bx >= 512 && px >= 512) ? 512 : 0;
            { const int bkey = base + vkb;
            if (bkey != s_winBase) { rdpq_set_texture_image_raw(0, PhysicalAddr((const char *)vimg + base), FMT_I8, vwb, 512); s_winBase = bkey; } }
            bx -= base;
            rdpq_set_tile(TILE6, FMT_I8, 0, pitch, NULL);
            rdpq_load_tile(TILE6, bx, by, bx + nb, by + h);
            rdpq_set_tile(TILE0, FMT_CI4, 0, pitch, NULL);
            rdpq_set_tile_size(TILE0, 0, 0, e1 - e0, h);
            s_upOu = ua + e0;
            s_cLdSh++; s_leanTiles = false; s_tmemWin = false;
            s_curBank = -1; s_pbClut = -1;
            s_lastUp.slot = slot; s_shLast.k0 = shK0; s_shLast.k1 = shK1; s_shLast.sig = shSig;
        }
    }
    else if (s_lastUp.slot != slot || s_lastUp.gen != slot->gen)
    {
        if (s_curRgbaMode)
        {
            surface_t surf = surface_make(slot->data, FMT_RGBA32, wpad, sh, wpad * 4);
            rdpq_texparms_t parms = {};
            rdpq_tex_upload_sub(TILE0, &surf, &parms, 0, 0, sw, sh);
            s_cLdReg++; s_leanTiles = false; s_tmemWin = false;
            s_curBank = -1; s_pbClut = -1;
        }
        else
        {
            // carga direta do slot (dados ja no layout final, linhas de 'rowb' bytes multiplos de 8): 4 comandos fixos, sem o tex_loader
            const int rowb = s_texFormat == TF_4_BIT ? wpad / 2 : s_texFormat == TF_8_BIT ? wpad : wpad * 2;
            if (s_texFormat == TF_16_BIT)
            {
                rdpq_set_texture_image_raw(0, PhysicalAddr(slot->data), FMT_RGBA16, wpad, sh);
                rdpq_set_tile(TILE6, FMT_RGBA16, 0, rowb, NULL);
                rdpq_load_tile(TILE6, 0, 0, wpad, sh);
                rdpq_set_tile(TILE0, FMT_RGBA16, 0, rowb, NULL);
            }
            else
            {
                rdpq_set_texture_image_raw(0, PhysicalAddr(slot->data), FMT_I8, rowb, sh);
                rdpq_set_tile(TILE6, FMT_I8, 0, rowb, NULL);
                rdpq_load_tile(TILE6, 0, 0, rowb, sh);
                rdpq_set_tile(TILE0, s_texFormat == TF_4_BIT ? FMT_CI4 : FMT_CI8, 0, rowb, NULL);
            }
            rdpq_set_tile_size(TILE0, 0, 0, sw, sh);
            s_cLdReg++; s_leanTiles = false; s_tmemWin = false; s_winBase = -1;
            s_curBank = -1; s_pbClut = -1;
        }
        s_lastUp.slot = slot; s_lastUp.gen = slot->gen;
    }
    return true;
}

// carrega a regiao (u0,v0,w,h, passo step) da pagina de textura na TMEM (paleta inclusa). Retorna false se nao coube.
static bool upload_region(int page, int clut, int u0, int v0, int w, int h, int step)
{
    if (w <= 0 || h <= 0) return false;
    d2_fe_serial();
    const int px = (page & 15) * 64, py = ((page >> 4) & 1) * 256;
    if (!s_curRgbaMode && s_texFormat == TF_4_BIT && step == 1 && w <= 64 && h <= 64)
    {
        return upload_win(px, py, clut, u0, v0, w, h);
    }
#ifdef D2_TEX_STATS
    d2_atlas_note(px, py, clut, u0, v0, w, h);
    { const int div = s_texFormat == TF_4_BIT ? 4 : s_texFormat == TF_8_BIT ? 2 : 1; d2_vram_use(d2_vramUseR, px + u0 / div, py + v0, (w + div - 1) / div, h); }
#endif
    return upload_region_slow(page, clut, u0, v0, w, h, step, px, py);
}

// Share the original game's live VRAM pages with native 3D. No frozen sprite
// association: region streaming and CLUT changes use the same invalidation path.
extern "C" int d2_rdp_t3d_texture(int page, int clut, int u, int v, int w, int h, int* ou, int* ov)
{
    s_texFormat = TF_4_BIT;
    s_curRgbaMode = 0;
    s_palIA = 0;       // paleta em cores (um primitivo SUBTRACT anterior, como sombra ou marca de pneu, deixa o modo IA ligado)
    rdpq_mode_tlut(TLUT_RGBA16);
    if (!upload_region(page, clut, u, v, w, h, 1)) return 0;
    *ou = s_upOu;
    *ov = s_upOv;
    return 1;
}

// paleta de 16 ou 256 cores (recarrega se mudou CLUT, formato, VRAM ou modo)
static bool upload_pal(int clut)
{
    const int pkey = clut | (s_palIA ? 0x10000 : 0);
    if (s_lastUp.clut == pkey && s_lastUp.fmt == s_texFormat && s_lastUp.palVer == s_vramWrites && s_lastUp.slot != 0) return false;
    d2_fe_serial();
    int cx, cy; d2_clut_xy((unsigned)clut & 0xFFFF, &cx, &cy);
    const int n = s_texFormat == TF_4_BIT ? 16 : 256;
    s_palIdx = (s_palIdx + 1) % PAL_RING;
    if (s_palUse[s_palIdx] > s_doneCounter) rdp_wait_idle_s(5);
    unsigned short *pal = s_palRing[s_palIdx];
    for (int i = 0; i < n; i++) pal[i] = pal_word(cx + i, cy);
    data_cache_hit_writeback(pal, n * 2);
    rdpq_tex_upload_tlut(pal, 0, n); s_cTlut++; s_winBase = -1; s_leanTiles = false; if (n > 16) banks_invalidate(); else s_bank[0].clut = -1;
    if (n > 16) banks_invalidate();
    s_palUse[s_palIdx] = ++s_useCounter;
    s_lastUp.clut = pkey; s_lastUp.fmt = s_texFormat; s_lastUp.palVer = s_vramWrites; s_lastUp.palEnt = 0;
    return true;
}

struct DV { float x, y, u, v, r, g, b, a; };

// recorta o poligono (em ordem) contra um semi-plano no espaco UV: eixo 0 = u, 1 = v; keepGE: mantem valores >= bound (senao <= bound)
static int clip_poly(const DV *in, int n, DV *out, int axis, float bound, bool keepGE)
{
    int m = 0;
    for (int i = 0; i < n; i++)
    {
        const DV &a = in[i], &b = in[(i + 1) % n];
        float va = (axis ? a.v : a.u) - bound, vb = (axis ? b.v : b.u) - bound;
        if (!keepGE) { va = -va; vb = -vb; }
        const bool ina = va >= 0, inb = vb >= 0;
        if (ina) out[m++] = a;
        if (ina != inb)
        {
            float t = va / (va - vb);
            DV c;
            c.x = a.x + (b.x - a.x) * t; c.y = a.y + (b.y - a.y) * t; c.u = a.u + (b.u - a.u) * t; c.v = a.v + (b.v - a.v) * t;
            c.r = a.r + (b.r - a.r) * t; c.g = a.g + (b.g - a.g) * t; c.b = a.b + (b.b - a.b) * t; c.a = a.a + (b.a - a.a) * t;
            out[m++] = c;
        }
    }
    return m;
}

// recorta o poligono contra um semi-plano no espaco de tela (X ou Y): eixo 0 = X, 1 = Y; keepGE: mantem >= bound
static int clip_poly_screen(const DV *in, int n, DV *out, int axis, float bound, bool keepGE)
{
    int m = 0;
    for (int i = 0; i < n; i++)
    {
        const DV &a = in[i], &b = in[(i + 1) % n];
        float va = (axis ? a.y : a.x) - bound, vb = (axis ? b.y : b.x) - bound;
        if (!keepGE) { va = -va; vb = -vb; }
        const bool ina = va >= 0, inb = vb >= 0;
        if (ina) out[m++] = a;
        if (ina != inb)
        {
            float t = va / (va - vb);
            DV c;
            c.x = a.x + (b.x - a.x) * t; c.y = a.y + (b.y - a.y) * t;
            c.u = a.u + (b.u - a.u) * t; c.v = a.v + (b.v - a.v) * t;
            c.r = a.r + (b.r - a.r) * t; c.g = a.g + (b.g - a.g) * t;
            c.b = a.b + (b.b - a.b) * t; c.a = a.a + (b.a - a.a) * t;
            out[m++] = c;
        }
    }
    return m;
}

// versao enxuta de rdpq_triangle_rsp: sem floorf/floor/divisao por vertice (w e sempre 1.0)
static inline int fl4(float v) { return (int)(v * 4.0f + 16384.0f) - 16384; }      // floor(v*4) para |v| < 4096
static inline void emit_tri(bool tex, const DV &a, const DV &b, const DV &c, float ou, float ov, float sc, float sx, float sy)
{
    uint32_t res = AUTOSYNC_PIPE;
    if (tex) res |= AUTOSYNC_TILE(0) | AUTOSYNC_TMEM(0);
    __rdpq_autosync_use(res);
    const DV *d[3] = { &a, &b, &c };
    const float s32 = 32.0f * sc;
    for (int i = 0; i < 3; i++)
    {
        const DV *v = d[i];
        int16_t x = (int16_t)fl4(v->x * sx), y = (int16_t)fl4(v->y * sy);
        uint32_t r = (uint32_t)(v->r * 255.0f + 0.5f);
        uint32_t g = (uint32_t)(v->g * 255.0f + 0.5f);
        uint32_t bl = (uint32_t)(v->b * 255.0f + 0.5f);
        uint32_t al = (uint32_t)(v->a * 255.0f + 0.5f);
        if (r > 255) r = 255; if (g > 255) g = 255; if (bl > 255) bl = 255; if (al > 255) al = 255;
        uint32_t rgba = (r << 24) | (g << 16) | (bl << 8) | al;
        int16_t s = 0, t = 0;
        if (tex) { s = (v->u - ou) * s32; t = (v->v - ov) * s32; }
        rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 32 * i, (x << 16) | (y & 0xFFFF), 0, rgba, (s << 16) | (t & 0xFFFF), tex ? 0x10000 : 0, tex ? 0x10000 : 0);
    }
    if (tex) rdpq_write(20, RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE, 0xC000 | ((RDPQ_CMD_TRI | 6) << 8));
    else     rdpq_write(12, RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE, 0xC000 | ((RDPQ_CMD_TRI | 4) << 8));
    d2_drawn();
}

// versao inteira: coordenadas ja em 1/4 de pixel, cor 0..255, u/v em texels, mult = 32/step


// ---------------------------------------------------------------- contrato GR_*
extern "C" {

extern "C" void d2_audio_pump(void);

// Troca a resolucao do N64: 1 = 640x240 (menus do PS1, que desenham em 640x512: toda a largura das letras), 0 = 320x240 (jogo).
// So troca se couber na RAM: libera as telas atuais primeiro e confere o heap antes de alocar as de 640x240;
// se nao couber, fica (e continua) em 320x240. Chamado no inicio do quadro e antes da carga da fase.
static bool s_hires, s_hiresFailed;
static inline bool ensure_slots(void);
extern "C" void d2_mixer_compact(void);
// filtro de borda da saida de video: so na tela de jogo do modo N64 (so mexe nos pixels que o RDP gravou com cobertura parcial)
static void d2_vi_mode(void)
{
#ifndef D2_NO_AA
    const bool aa = d2_zmode != 0;
    vi_set_aa_mode(aa ? VI_AA_MODE_RESAMPLE_FETCH_ALWAYS : VI_AA_MODE_RESAMPLE);
    vi_set_divot(aa);
#endif
}
extern "C" void d2_display_set(int hires)
{
#ifndef D2_NO_HIRES_FE   // 640x240 = 2 telas de 300 KB (512x480 nao cabe: precisa de 2 blocos contiguos de 480 KB)
    if ((hires != 0) == s_hires) return;
    if (hires && s_hiresFailed) return;
    ensure_slots();                                // o cache de texturas e alocado no 1o desenho: reservar antes das telas grandes
    rspq_wait();                                   // o RDP ainda pode estar desenhando nas telas atuais
    display_close();
    if (s_zbuf.buffer) surface_free(&s_zbuf);      // Z so existe na tela de jogo: nos menus a RAM vai para as telas de 640x480
    bool ok = false; int feH = 240;
    if (hires)
    {
        d2_mixer_compact();
        // as telas precisam de blocos CONTIGUOS (~480 KB cada): o total livre nao basta (heap fragmentado), entao testa
        // alocando de verdade (mais uma margem para o menu) e so chama display_init, que aborta sem memoria, se couber
        for (int h = 480; h >= 240 && !ok; h -= 240)
        {   // 640x480 entrelacado (letras inteiras, como no PS1) se couber; senao 640x240
            const int fb = 640 * h * 2;
            void *a = malloc_uncached_aligned(64, fb), *b = a ? malloc_uncached_aligned(64, fb) : NULL;
            void *m = b ? malloc(48 * 1024) : NULL;
            if (m) free(m);
            if (b) free_uncached(b);
            if (a) free_uncached(a);
            if (!m) continue;
            display_init(h == 480 ? RESOLUTION_640x480 : RESOLUTION_640x240, DEPTH_16_BPP, 2, GAMMA_NONE, FILTERS_RESAMPLE);
            ok = true; feH = h;
        }
        if (!ok) s_hiresFailed = true;
#ifdef D2_MEAS
        { struct mallinfo mi = mallinfo(); extern void *sbrk(int); debugf("[disp] h=%d livre_arena=%d arena=%d usado=%d topo=%p blocos=%d\n", feH, (int)mi.fordblks, (int)mi.arena, (int)mi.uordblks, sbrk(0), (int)mi.ordblks); }
#endif
    }
    if (!ok) { display_init(RESOLUTION_320x240, DEPTH_16_BPP, 2, GAMMA_NONE, FILTERS_RESAMPLE); d2_vi_mode(); }
#ifndef N64_OVERSCAN_X
#define N64_OVERSCAN_X 0
#endif
#ifndef N64_OVERSCAN_Y
#define N64_OVERSCAN_Y 0
#endif
    vi_set_borders((vi_borders_t){ N64_OVERSCAN_X, N64_OVERSCAN_X, N64_OVERSCAN_Y, N64_OVERSCAN_Y });
    s_hires = ok;
    s_scrW = ok ? 640 : 320; s_scrH = feH;
    s_dispLw = s_dispLh = -1;                      // recalcula a escala PS1 -> N64
    s_clipKey[0] = -2; s_batchKey = -1; s_modeKey = -1;
#if D2_LOG
    debugf("[disp] N64 %dx%d%s\n", s_scrW, s_scrH, hires && !ok ? " (sem RAM para 640x240)" : "");
#endif
#else
    (void)hires;
#endif
}
// cache de texturas (264 KB) reservado no comeco do main: fica embaixo no heap e nao parte ao meio o espaco das telas de 640x480
extern "C" void d2_tex_reserve(void) { ensure_slots(); }
// antes de um video: tela de 320x240 e sem Z; o proximo quadro do jogo reabre o que precisar
extern "C" void d2_video_ram_release(void)
{
    d2_display_set(0);
    if (s_zbuf.buffer) { rspq_wait(); surface_free(&s_zbuf); }
}

#if D2_LOG
// [fase]: por quadro (EndScene a EndScene), ticks exclusivos de cada fase; a cada 300 quadros mediana/p95/media
static unsigned int s_phFrame[D2PH_N + 1][300];
static int s_phN;
static void d2_ph_sort(unsigned int *a, int n) { for (int i = 1; i < n; i++) { unsigned int v = a[i]; int j = i - 1; while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }
static void d2_phase_frame(void)
{
    static unsigned int last[D2PH_N]; static int started;
    const unsigned int t = d2_ph_now();
    d2_ph_acc[d2_ph_stack[d2_ph_sp]] += t - d2_ph_t; d2_ph_t = t;
    if (!started) { started = 1; memcpy(last, d2_ph_acc, sizeof last); return; }
    unsigned int tot = 0;
    for (int i = 0; i < D2PH_N; i++) { const unsigned int d = d2_ph_acc[i] - last[i]; last[i] = d2_ph_acc[i]; s_phFrame[i][s_phN] = d; tot += d; }
    s_phFrame[D2PH_N][s_phN] = tot;
    if (++s_phN < 300) return;
    extern int CameraCnt;
    static const char *nm[D2PH_N + 1] = { "outros", "logica", "dispatch", "wait_rdp", "pace", "vblcb", "audio", "total" };
    char buf[512]; int o = snprintf(buf, sizeof buf, "[fase] cc=%d n=300", CameraCnt);
    for (int i = 0; i <= D2PH_N; i++)
    {
        unsigned long long sum = 0; for (int k = 0; k < 300; k++) sum += s_phFrame[i][k];
        d2_ph_sort(s_phFrame[i], 300);
        o += snprintf(buf + o, sizeof buf - o, " %s=%u/%u/%u", nm[i], s_phFrame[i][150], s_phFrame[i][285], (unsigned)(sum / 300));
    }
    debugf("%s (mediana/p95/media ticks)\n", buf);
    s_phN = 0;
}
#endif
#ifdef D2_DIAG_FRAMEWORK
extern "C" void d2_fw_frame(void);
#endif
char PsyX_BeginScene(void)
{
    if (s_scene) return 0;
    d2_ph_push(D2PH_AUDIO); d2_audio_pump(); d2_ph_pop();
    rdp_init_once();
    // menus do PS1 em alta resolucao (640x512) ganham a tela de 512x480; o resto volta para 320x240
    d2_display_set(activeDispEnv.disp.w >= 512 && activeDispEnv.disp.h >= 480);
    { const int cy = SCREEN_H == 480 && activeDispEnv.disp.h == 512 ? 16 : 0; if (cy != s_cropY) { s_cropY = cy; s_dispLw = s_dispLh = -1; } }
    d2_ph_push(D2PH_WAIT_RDP); s_fb = display_get(); d2_ph_pop();
#ifdef D2_RDPQ_VALIDATE
    {   // diagnostico do menu: despeja a lista de comandos do RDP de um quadro inteiro do frontend (640x512)
        static int feFrames, logging;
        if (logging) { rdpq_debug_log(false); logging = 0; debugf("[rdplog] fim\n"); }
        if (activeDispEnv.disp.w == 640 && activeDispEnv.disp.h == 512) { if (++feFrames == 120) { debugf("[rdplog] inicio\n"); rdpq_debug_log(true); logging = 1; } }
    }
#endif
    if (s_endStamp[d2_rdp_frames & 1] > s_doneCounter) s_doneCounter = s_endStamp[d2_rdp_frames & 1];   // o quadro de 2 EndScene atras ja foi exibido => RDP terminou
#ifdef D2_ZBUFFER
    // so a tela de jogo usa o modo N64: os menus em alta resolucao nao tem Z e o caminho do PS1 desenha os fundos mais rapido (som sem atraso)
    const int zm = d2_zmode != 0 && !s_hires;
    if (s_zmodeCur != zm)
    {   // troca de modo grafico: so entre quadros; o RSP e os caches de estado da CPU recomecam do zero
        s_zmodeCur = zm; s_d2gpuOvl = s_zmodeCur ? s_ovlN64 : s_ovlPs1;
        if (!s_hires) d2_vi_mode();
        s_rspOfx = -32768; s_rspOfy = -32768; s_rspAlpha = -1; s_palDead = true;
        for (ModeRaw &m : s_modeRaw) m.ok = false;       // o modo opaco muda com a nevoa
        if (!s_zmodeCur && s_zbuf.buffer) { rspq_wait(); surface_free(&s_zbuf); }
    }
    s_zOn = s_zmodeCur && s_fb->width == 320 && s_fb->height == 240;
    if (s_zOn && !s_zbuf.buffer) s_zbuf = surface_alloc(FMT_RGBA16, 320, 240);
    rdpq_attach(s_fb, s_zOn ? &s_zbuf : NULL);
#else
    rdpq_attach(s_fb, NULL);
#endif
    rdpq_set_blend_color(RGBA32(0, 0, 0, 1)); rdpq_set_prim_color(RGBA32(255, 255, 255, 128));   // limiar do teste de alfa e alfa de 50%: iguais em todos os modos
    rdpq_set_scissor(0, 0, SCREEN_W, SCREEN_H);
    s_scx0 = 0; s_scy0 = 0; s_scx1 = SCREEN_W; s_scy1 = SCREEN_H; s_clipKey[0] = -2; s_envDirty = true;
    s_busyPipe = 1; s_busyTmem = 1; s_busyTile = 0xFF;   // A1: conservador no comeco do quadro
    uint8_t r = 0, g = 0, b = 0;
    if (activeDrawEnv.isbg) { r = activeDrawEnv.r0; g = activeDrawEnv.g0; b = activeDrawEnv.b0; }
#ifdef D2_TEST_HOLES   // teste: fundo rosa, aparece onde a pista e os predios nao fecham
    r = 255; g = 0; b = 255;
#endif
    rdpq_set_mode_fill(RGBA32(r, g, b, 255));
    rdpq_fill_rectangle(0, 0, SCREEN_W, SCREEN_H);
    d2_drawn();
#ifdef D2_ZBUFFER
    if (s_zOn)
    {
        rdpq_clear_z(0xFFFC); d2_drawn();
        rdpq_set_fog_color(RGBA32((s_fogRGB >> 16) & 255, (s_fogRGB >> 8) & 255, s_fogRGB & 255, 255));
        track_ovl_switch(s_d2gpuOvl); rspq_write(s_d2gpuOvl, D2G_CMD_SET_FOG, 0, ((uint32_t)D2_FOG_END << 16) | D2_FOG_SHIFT); track_ovl_switch(0);
    }
#endif
    s_modeKey = -1;
    s_batchKey = -1;
    s_perspOn = false;
    s_scene = true;
    s_lastUp.slot = 0;
    s_leanTiles = false;
    s_tmemWin = false;
    s_winBase = -1;
    banks_invalidate();
    D2DBG("[rdp] BeginScene disp=%d,%d %dx%d clip=%d,%d %dx%d vbl=%d\n", activeDispEnv.disp.x, activeDispEnv.disp.y, activeDispEnv.disp.w, activeDispEnv.disp.h, activeDrawEnv.clip.x, activeDrawEnv.clip.y, activeDrawEnv.clip.w, activeDrawEnv.clip.h, d2_sys_vbl_count());
    return 1;
}

void PsyX_EndScene(void)
{
    if (!s_scene) { d2_sys_note_frame(); return; }
    s_scene = false;
    D2DBG("[rdp] EndScene f=%d vbl=%d tris=%d tex=%d\n", d2_rdp_frames, d2_sys_vbl_count(), s_triCount, s_texTriCount);
#ifndef D2_QUIET
    {   // telemetria: VBlanks entre apresentacoes (mediana, p95, proporcao > 2 VBlanks), heap e custo por regiao; janela de 300 quadros
        static int lastVbl = -1, prevD = 0; static unsigned int hist[8]; static unsigned int n, slow, jitter;
        const int v = d2_sys_vbl_count();
        if (lastVbl >= 0) { int d = v - lastVbl; if (d < 1) d = 1; if (d > 7) d = 7; hist[d]++; n++; if (d > 2) slow++; if (d != prevD) jitter++; prevD = d; }
        lastVbl = v;
        if (n >= 300)
        {
            unsigned int acc = 0, med = 0, p95 = 0;
            for (int i = 1; i < 8; i++) { acc += hist[i]; if (!med && acc * 2 >= n) med = i; if (!p95 && acc * 100 >= n * 95) p95 = i; }
            debugf("[frametime] n=%u mediana=%uVB p95=%uVB >2VB=%u.%u%% h=%u,%u,%u,%u,%u,%u,%u trocas=%u\n", n, med, p95, slow * 100 / n, (slow * 1000 / n) % 10, hist[1], hist[2], hist[3], hist[4], hist[5], hist[6], hist[7], jitter);
#if D2_LOG
            { struct mallinfo mi = mallinfo(); static int minFree = 0x7FFFFFFF; int fr = (int)(0x800000 - mi.uordblks); if (fr < minFree) minFree = fr;
              // maior bloco que ainda da para alocar (busca binaria com malloc/free; so na ROM de medicao, a cada 300 quadros):
              // mostra fragmentacao, que o total livre nao mostra
              int lo = 0;
#if D2_LOG
              { int hi = 4 << 20; while (hi - lo > 1024) { const int mid = (lo + hi) / 2; void *t = malloc((size_t)mid); if (t) { free(t); lo = mid; } else hi = mid; } }
#endif
              debugf("[heap] usado=%d livre_aprox=%d menor_livre=%d quadros=%d arena=%d livre_arena=%d maior_bloco=%d blocos_livres=%d\n", (int)mi.uordblks, fr, minFree, d2_rdp_frames, (int)mi.arena, (int)mi.fordblks, lo, (int)mi.ordblks); }
#else
            { struct mallinfo mi = mallinfo(); static int minFree = 0x7FFFFFFF; int fr = (int)(0x800000 - mi.uordblks); if (fr < minFree) minFree = fr; debugf("[heap] usado=%d livre_aprox=%d menor_livre=%d quadros=%d\n", (int)mi.uordblks, fr, minFree, d2_rdp_frames); }
#endif
            debugf("[janela] missPagina=%u missFaixa=%u w>32=%u h>32=%u (por quadro)\n", s_dbgMissPage / 300, s_dbgMissRange / 300, s_dbgBigW / 300, s_dbgBigH / 300); s_dbgMissPage = s_dbgMissRange = s_dbgBigW = s_dbgBigH = 0;
            debugf("[prims] chao n=%u tk=%u | ft4 n=%u tk=%u | direto n=%u tk=%u carro-persp n=%u (por quadro; tk=ticks)\n", s_nGround / 300, s_tkGround / 300, s_nFt4 / 300, s_tkFt4 / 300, s_nDirect / 300, s_tkDirect / 300, s_nCarQ / 300);
#if D2_LOG
            { char b[600]; int o = 0; for (int c = 0; c < 256 && o < 560; c++) if (s_codeHist[c] >= 300) { o += snprintf(b + o, 40, " %02x=%u", c, s_codeHist[c] / 300); } else if (s_codeHist[c]) { o += snprintf(b + o, 40, " %02x=<1", c); }
              debugf("[codes]%s\n", b); memset(s_codeHist, 0, sizeof s_codeHist);
              for (int i = 0; i < s_pksN; i++) { if (s_pks[i].n >= 300) { const char *fn = s_pks[i].f, *sl = strrchr(fn, '/'); debugf("[pks] %s:%d %02x=%u\n", sl ? sl + 1 : fn, s_pks[i].line, s_pks[i].c, s_pks[i].n / 300); } s_pks[i].n = 0; } }
#endif
            s_tkGround = s_tkFt4 = s_tkDirect = s_nGround = s_nFt4 = s_nDirect = s_nCarQ = 0;
            d2_lpk_report();
            debugf("[custo] carros=%u predios=%u tiles=%u ticks/quadro\n", d2_tk_cars / 300, d2_tk_blds / 300, d2_tk_tiles / 300); d2_tk_cars = d2_tk_blds = d2_tk_tiles = 0;
            memset(hist, 0, sizeof hist); n = slow = jitter = 0;
        }
    }
    if ((d2_rdp_frames % 30) == 0) { static unsigned int lastc; unsigned int cc; __asm__ volatile("mfc0 %0,$9" : "=r"(cc)); debugf("[cyc] %u ticks/frame\n", (cc - lastc) / 30); lastc = cc; }
    if ((d2_rdp_frames % 30) == 0) {  debugf("[fps] f=%d vbl=%d sub=%d calls=%d tris=%d tex=%d hit=%u miss=%u texels=%u stepped=%u pm=%u,%u,%u pt=%u,%u,%u\n", d2_rdp_frames, d2_sys_vbl_count(), s_subTri, s_calls, s_triCount, s_texTriCount, s_dbgHit, s_dbgMiss, s_dbgTex, s_dbgTexStep, s_dbgPM[0],s_dbgPM[1],s_dbgPM[2],s_dbgPT[0],s_dbgPT[1],s_dbgPT[2]); }
    s_dbgHit = s_dbgMiss = s_dbgTex = s_dbgTexStep = 0; memset(s_dbgPM,0,sizeof s_dbgPM); memset(s_dbgPT,0,sizeof s_dbgPT);
    if ((d2_rdp_frames % 30) == 0) { debugf("[wait] n=%u/%u/%u/%u/%u/%u c=%u/%u/%u/%u/%u/%u (por 30 quadros)\n", s_waitN[0], s_waitN[1], s_waitN[2], s_waitN[3], s_waitN[4], s_waitN[5], s_waitC[0], s_waitC[1], s_waitC[2], s_waitC[3], s_waitC[4], s_waitC[5]); for (int i = 0; i < 8; i++) s_waitN[i] = s_waitC[i] = 0; }
    if ((d2_rdp_frames % 30) == 0) debugf("[tex] ld_sombra=%u ld_regiao=%u ld_janela=%u janela_hit=%u/%u tlut=%u banco_hit=%u diretos=%u dticks=%u tcore=%u\n[tri] tris=%u clip=%u clipticks=%u upticks=%u sub=%u\n[up] palT=%u winHitT=%u winMissT=%u regT=%u vramWrites=%u\n", s_cLdSh, s_cLdReg, s_cLdWin, s_cWinHit, s_cCalls, s_cTlut, s_cBankHitX, s_dCntP, s_dTicks, s_tTicks, s_nTri, s_nClip, s_clipTicks, s_upTicks, s_nSub, s_palT, s_winHitT, s_winMissT, s_regT, s_vramWrites - s_vwFrame);
    s_cLdSh = s_cLdReg = s_cLdWin = s_cTlut = s_cWinHit = s_cCalls = 0; s_cBankHitX = 0; s_dCntP = s_dTicks = s_tTicks = s_nTri = s_nClip = s_clipTicks = s_upTicks = s_nSub = 0; s_palT = s_winHitT = s_winMissT = s_regT = s_nHitVw = 0; s_vwFrame = s_vramWrites; s_palT = s_winHitT = s_winMissT = s_regT = 0; s_vwFrame = s_vramWrites;
#endif
    s_benchTris = s_triCount; s_benchTex = s_texTriCount;
    s_triCount = s_texTriCount = s_subTri = s_calls = 0;
#ifndef D2_QUIET
    if ((d2_rdp_frames % 30) == 0) {
        debugf("[rsp_ovl] ovl_id=0x%lx f3=%u f4=%u ft4_rsp=%u ft4_cpu=%u ft4_tot=%u ft3=%u dir_ft4=%u ovl_sw=%u\n",
            (unsigned long)s_d2gpuOvl, s_rspF3Count, s_rspF4Count, s_ft4Rsp, s_ft4Cpu, s_ft4Total, s_ft3Total, s_directFt4Total, s_ovlSwitches);
        debugf("[ft4_stat] rsp=%u cpu=%u ci4_elig=%u rej_dim=%u rej_fmt=%u rej_clip=%u rej_scale=%u rej_up=%u win_hit=%u win_miss=%u tlut_up=%u\n",
            s_ft4Rsp, s_ft4Cpu, s_ft4Ci4Eligible, s_ft4RejDim, s_ft4RejFmt, s_ft4RejClip, s_ft4RejScale, s_ft4RejUp, s_cWinHit, s_cLdWin, s_cTlut);
        s_ft4Rsp = s_ft4Cpu = s_ft4Total = s_ft3Total = s_directFt4Total = s_ft4Ci4Eligible = 0;
        s_ft4RejDim = s_ft4RejFmt = s_ft4RejClip = s_ft4RejScale = s_ft4RejUp = 0;
        s_ovlSwitches = 0;
#if D2_LOG
        debugf("[estado] sync_emit=%u sync_evit=%u set_mode=%u (por 30 quadros)\n", s_syEmit, s_sySkip, d2_cntSetMode);
        s_syEmit = s_sySkip = 0; d2_cntSetMode = 0;
        
#ifdef D2_TEX_STATS
        { static int dumpN; if (++dumpN % 40 == 0) d2_atlas_dump(); }
#endif

#endif
#if D2_LOG
        {   // as 8 linhas que mais trocaram de overlay nestes 30 quadros
            char b[256]; int o = snprintf(b, sizeof b, "[ovl_site]");
            for (int k = 0; k < 8; k++) { int best = -1; for (int i = 0; i < 4096; i++) if (s_ovlSite[i] && (best < 0 || s_ovlSite[i] > s_ovlSite[best])) best = i; if (best < 0) break; o += snprintf(b + o, sizeof b - o, " L%d=%u", best, s_ovlSite[best]); s_ovlSite[best] = 0; }
            memset(s_ovlSite, 0, sizeof s_ovlSite); debugf("%s\n", b);
        }
#endif
    }
#endif
    if (s_d2gpuOvl) {
        track_ovl_switch(s_d2gpuOvl);
        rspq_write(s_d2gpuOvl, D2G_CMD_DRAW_END);
    }
#if D2_LOG || D2_DPC_HUD || defined(D2_FPS)   // ROM de jogar: sem contador de FPS, a menos que se peca (-DD2_FPS)
    {   // contador de FPS (media de 8 quadros) em sete segmentos com retangulos de preenchimento (texto da rdpq custava ~6% do quadro)
        static unsigned t0f, nf, fps10; static bool fpsOn = true, comboPrev;
        {   // L + R + Start liga/desliga o contador (ligado por padrao; desligado nao custa nada)
            const joypad_buttons_t bt = joypad_get_buttons_held(JOYPAD_PORT_1);
            const bool combo = bt.l && bt.r && bt.start;
            if (combo && !comboPrev) fpsOn = !fpsOn;
            comboPrev = combo;
        }
        if (nf == 0) t0f = t0f ? t0f : get_ticks();
        if (++nf == 8) { const unsigned t = get_ticks(); fps10 = (unsigned)((8ull * 46875000ull * 10ull) / (unsigned)(t - t0f)); t0f = t; nf = 0; }
#if D2_DPC_HUD
        // A5: contadores de hardware do RDP (so no console real; o Ares nao os mede). Cada quadro: le e zera relogio, pipeline
        // ocupada e TMEM ocupada; a cada 30 quadros mostra % de pipeline e de TMEM sobre o relogio, e % do quadro que a CPU
        // trabalhou (do fim do quadro anterior ate o pedido de apresentacao, sem a espera do ritmo).
        static unsigned long long aClk, aPipe, aTmem, aCpu, aFrm; static unsigned hN, hPipe, hTmem, hCpu;
        {
            volatile uint32_t *dpc = (volatile uint32_t *)0xA4100000;
            aClk += dpc[4] & 0xFFFFFF; aPipe += dpc[6] & 0xFFFFFF; aTmem += dpc[7] & 0xFFFFFF;
            dpc[3] = (1u << 6) | (1u << 7) | (1u << 8) | (1u << 9);
            aCpu += d2_hud_cpu_ticks; aFrm += d2_hud_frame_ticks;
            if (++hN == 30)
            {
                hPipe = aClk ? (unsigned)(aPipe * 100 / aClk) : 0; hTmem = aClk ? (unsigned)(aTmem * 100 / aClk) : 0;
                hCpu = aFrm ? (unsigned)(aCpu * 100 / aFrm) : 0;
                aClk = aPipe = aTmem = aCpu = aFrm = 0; hN = 0;
            }
        }
#endif
        static const unsigned char seg[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };   // bits a..g
        static const signed char sr[7][4] = { {1,0,7,2}, {6,1,8,7}, {6,7,8,13}, {1,12,7,14}, {0,7,2,13}, {0,1,2,7}, {1,6,7,8} };
        if (fpsOn) {
        track_ovl_switch(0);
        rdpq_set_mode_fill(RGBA32(0, 0, 0, 255));
        s_modeKey = -1; s_batchKey = -1;
#if D2_DPC_HUD
        // linhas 5-8 (diagnostico de lentidao progressiva): minutos desde que o console ligou, procurado (felony em %),
        // viaturas ativas, carros ativos no total
        const unsigned minutos = (unsigned)d2_sys_vbl_count() / 3600u;
        const unsigned felPct = d2_hud_felony > 0 ? (unsigned)(d2_hud_felony * 100 / 4096) : 0;
        const int nLines = 8; const unsigned vals[8] = { fps10 > 999 ? 999 : fps10, hPipe > 999 ? 999 : hPipe, hTmem > 999 ? 999 : hTmem, hCpu > 999 ? 999 : hCpu,
            minutos > 999 ? 999 : minutos, felPct > 999 ? 999 : felPct, (unsigned)d2_hud_cops, (unsigned)d2_hud_cars };
#else
        const int nLines = 1; const unsigned vals[1] = { fps10 > 999 ? 999 : fps10 };
#endif
        for (int ln = 0; ln < nLines; ln++)
        {
            const unsigned v = vals[ln];
            const int x0 = 20, y0 = nLines == 1 ? SCREEN_H - 34 : 24 + ln * 20;   // um numero so: canto de baixo, sem cobrir o painel
            rdpq_set_fill_color(RGBA32(0, 0, 0, 255));
            rdpq_fill_rectangle(x0 - 2, y0 - 2, x0 + 40, y0 + 16);
            d2_drawn();
            rdpq_set_fill_color(RGBA32(255, 255, 255, 255));
            int dx = x0;
            const int digs[3] = { (int)(v / 100), (int)((v / 10) % 10), (int)(v % 10) };
            for (int d = 0; d < 3; d++)
            {
                if (d == 2 && ln == 0) { d2_drawn(); rdpq_fill_rectangle(dx, y0 + 12, dx + 2, y0 + 14); dx += 4; }   // so o FPS tem casa decimal
                if (d == 0 && digs[0] == 0) continue;
                for (int k = 0; k < 7; k++)
                    if (seg[digs[d]] & (1 << k)) { d2_drawn(); rdpq_fill_rectangle(dx + sr[k][0], y0 + sr[k][1], dx + sr[k][2], y0 + sr[k][3]); }
                dx += 11;
            }
        }
        }
    }
#endif
    track_ovl_switch(0);
#ifndef D2_FRAME_PACE
#define D2_FRAME_PACE 3
#endif
#if D2_DPC_HUD
    {   // A5: trabalho de CPU do quadro (fim do anterior ate aqui) e duracao total do quadro
        static unsigned lastEndH; const unsigned nowH = (unsigned)get_ticks();
        if (lastEndH) d2_hud_cpu_ticks = nowH - lastEndH;
        d2_hud_end_mark = &lastEndH;
    }
#endif
#if D2_FRAME_PACE
    {   // ritmo de apresentacao (opcional; medido no Ares: menos troca de intervalo entre quadros, porem FPS medio menor).
        // D2_FRAME_PACE=1: adaptativo. Entrega a cada N VBlanks (N = 2..5): N sobe na hora quando 2 dos ultimos 8 quadros
        //   passaram de N; desce depois de 45 quadros seguidos cabendo em N-1; carregamento (> 8 VBlanks) volta para N = 2.
        // D2_FRAME_PACE=2..5: intervalo minimo fixo de N VBlanks (ex.: 3 = no maximo 20 FPS, sem picos de 30).
        // Como a logica anda 1 passo por quadro, ritmo constante tambem e velocidade de jogo constante.
        static int paceN = D2_FRAME_PACE > 1 ? D2_FRAME_PACE : 2, lastShow = -1, lateBits = 0, calm = 0;
        int now = d2_sys_vbl_count();
        if (lastShow >= 0) {
            const int d = now - lastShow;                       // VBlanks que este quadro levou para ficar pronto
#if D2_FRAME_PACE == 1
            if (d > 8) { paceN = 2; lateBits = 0; calm = 0; }
            lateBits = ((lateBits << 1) | (d > paceN && d <= 8)) & 0xFF;
            if (__builtin_popcount(lateBits) >= 2) { paceN = d > 5 ? 5 : d; lateBits = 0; calm = 0; }
            else if (d <= paceN - 1 && paceN > 2) { if (++calm >= 45) { paceN--; calm = 0; } }
            else calm = 0;
#endif
            if (d < paceN) { d2_ph_push(D2PH_PACE); d2_sys_wait_vbl_until(lastShow + paceN); d2_ph_pop(); }
            now = d2_sys_vbl_count();
        }
        lastShow = now;
    }
#endif
#ifdef D2_FE_DUMP
    {   // diagnostico visual (so ROM de medicao): despeja o quadro desenhado (RGBA16 320x240, hexadecimal) a cada
        // D2_FE_DUMP quadros apresentados, ate 150 despejos, para ver menus e logos fora do console
        static unsigned feN, feShot; surface_t *fbd = s_fb;
        if (++feN % D2_FE_DUMP == 0 && feShot < 150 && fbd)
        {
            rspq_wait();
            static const char hx[] = "0123456789abcdef";
            static char line[16 + 320 * 4 + 2];
            const unsigned id = 100 + feShot++;
            debugf("[fedump] id=%u quadro=%u vbl=%d\n", id, feN, d2_sys_vbl_count());
            for (int y = 0; y < 240; y++)
            {
                int o = snprintf(line, sizeof line, "[fb%u] %03d ", id, y);
                const uint16_t *row = (const uint16_t *)((uint8_t *)fbd->buffer + y * fbd->stride);
                for (int x = 0; x < 320; x++) { const uint16_t v = ((volatile const uint16_t *)UncachedAddr(row))[x]; line[o++] = hx[v >> 12]; line[o++] = hx[(v >> 8) & 15]; line[o++] = hx[(v >> 4) & 15]; line[o++] = hx[v & 15]; }
                line[o++] = '\n'; line[o] = 0;
                debugf("%s", line);
            }
        }
    }
#endif
    rdpq_detach_show();
#ifdef D2_DIAG_FRAMEWORK
    d2_fw_frame();
#endif
#if D2_DPC_HUD
    { static unsigned prevShow; const unsigned t = (unsigned)get_ticks(); if (prevShow) d2_hud_frame_ticks = t - prevShow; prevShow = t; if (d2_hud_end_mark) *d2_hud_end_mark = t; }
#endif
    d2_ph_push(D2PH_AUDIO); d2_audio_pump(); d2_ph_pop();
#if D2_LOG
    d2_phase_frame();
#endif
#ifndef D2_QUIET
    {   // medicao alinhada ao jogo: janelas de 32 passos de CameraCnt (media, p95, pior quadro, atrasos e posicao)
        extern int CameraCnt;
        extern VECTOR camera_position;
        extern int LoadedArea;
        static int lastCC = -1, prevFrameCC = -1, prevVbl = 0, winVbl0 = 0;
        static unsigned int t0 = 0, prevT = 0, winTrisSum = 0, winTexSum = 0;
        static unsigned int winDt[64];
        static int winN = 0, winLate2 = 0, winLate3 = 0;
        unsigned int now; __asm__ volatile("mfc0 %0,$9" : "=r"(now));
        const int curVbl = d2_sys_vbl_count();
        if (CameraCnt < lastCC || lastCC < 0 || CameraCnt == 0) {
            lastCC = CameraCnt; prevFrameCC = CameraCnt;
            t0 = prevT = now; winVbl0 = prevVbl = curVbl;
            winN = winLate2 = winLate3 = 0; winTrisSum = winTexSum = 0;
        } else if (CameraCnt > prevFrameCC) {
            unsigned int dt = now - prevT;
            int dvbl = curVbl - prevVbl;
            prevT = now; prevVbl = curVbl; prevFrameCC = CameraCnt;
            if (winN < 64) winDt[winN++] = dt;
            if (dvbl > 2) winLate2++;
            if (dvbl > 3) winLate3++;
            winTrisSum += (unsigned)s_benchTris;
            winTexSum += (unsigned)s_benchTex;
            if ((CameraCnt >> 5) != (lastCC >> 5)) {
                unsigned int sorted[64];
                for (int i = 0; i < winN; i++) {
                    unsigned int v = winDt[i];
                    int j = i - 1;
                    while (j >= 0 && sorted[j] > v) { sorted[j + 1] = sorted[j]; j--; }
                    sorted[j + 1] = v;
                }
                unsigned int p95 = winN > 0 ? sorted[(winN * 95) / 100 < winN ? (winN * 95) / 100 : winN - 1] : 0;
                unsigned int wmax = winN > 0 ? sorted[winN - 1] : 0;
                int wvbl = curVbl - winVbl0;
                unsigned int fps100 = wvbl > 0 ? (unsigned)((CameraCnt - lastCC) * 6000 + (wvbl >> 1)) / (unsigned)wvbl : 0;
                unsigned int dCC = (unsigned)(CameraCnt - lastCC);
                debugf("[bench] cc=%d ticks=%u p95=%u max=%u vbl=%d fps100=%u late2=%d late3=%d tris=%d tex=%d avg_tris=%u pos=%d,%d area=%d\n",
                       CameraCnt & ~31, (now - t0) / dCC, p95, wmax, wvbl, fps100, winLate2, winLate3,
                       s_benchTris, s_benchTex, winN > 0 ? winTrisSum / (unsigned)winN : 0,
                       camera_position.vx, camera_position.vz, LoadedArea);
                lastCC = CameraCnt; t0 = now; winVbl0 = curVbl;
                winN = winLate2 = winLate3 = 0; winTrisSum = winTexSum = 0;
            }
        }
    }
#endif
    s_endStamp[d2_rdp_frames & 1] = s_useCounter;
    d2_rdp_frames++;
    d2_sys_note_frame();
}

// aborta o quadro em andamento (usado antes de mostrar texto de diagnostico)
void d2_rdp_abort_scene(void)
{
    if (!s_scene) return;
    s_scene = false;
    rdpq_detach();
}

void GR_Clear(int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b)
{
    if (!s_scene) return;
    int rx = x - activeDispEnv.disp.x, ry = y - D2_DISPY;
    int x0 = rx < 0 ? 0 : rx, y0 = ry < 0 ? 0 : ry;
    int x1 = rx + w > SCREEN_W ? SCREEN_W : rx + w, y1 = ry + h > SCREEN_H ? SCREEN_H : ry + h;
    if (x1 <= x0 || y1 <= y0) return;
    rdpq_set_mode_fill(RGBA32(r, g, b, 255));
    rdpq_fill_rectangle(x0, y0, x1, y1);
    d2_drawn();
    s_modeKey = -1;
    s_batchKey = -1;
}

void GR_SwapWindow() {}
void GR_StoreFrameBuffer(int, int, int, int) {}
void GR_SaveVRAM(const char *, int, int, int, int, int) {}

TextureID GR_CreateRGBATexture(int, int, u_char *) { return 3; }
void GR_DestroyTexture(TextureID) {}
void GR_SetTexture(TextureID id, TexFormat fmt)
{
    s_textured = id == g_vramTexture;
    s_texFormat = fmt;
}
void GR_SetBlendMode(BlendMode b) { s_blend = b; }
void GR_SetPolygonOffset(float) {}
void GR_SetStencilMode(int) {}
void GR_EnableDepth(int) {}
void GR_SetScissorState(int) {}
void GR_SetOffscreenState(const RECT16 *, int enable) { s_offscreen = enable != 0; }
void GR_SetupClipMode(const RECT16 *r, int enable)
{
    {
        const int k[6] = { enable ? r->x : -1, enable ? r->y : -1, enable ? r->w : -1, enable ? r->h : -1, activeDispEnv.disp.x | (activeDispEnv.disp.w << 16), activeDispEnv.disp.y | (activeDispEnv.disp.h << 16) };
        if (s_scene && memcmp(k, s_clipKey, sizeof k) == 0) return;
        memcpy(s_clipKey, k, sizeof k);
    }
    int x0 = 0, y0 = 0, x1 = SCREEN_W, y1 = SCREEN_H;
    if (enable)
    {
        const float fx = activeDispEnv.disp.w > 0 ? (float)SCREEN_W / (float)activeDispEnv.disp.w : 1.0f;
        const float fy = activeDispEnv.disp.h > 0 ? (float)SCREEN_H / (float)activeDispEnv.disp.h : 1.0f;
        x0 = (int)((r->x - activeDispEnv.disp.x) * fx); y0 = (int)((r->y - D2_DISPY) * fy);
        x1 = x0 + (int)(r->w * fx + 0.5f); y1 = y0 + (int)(r->h * fy + 0.5f);
        if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > SCREEN_W) x1 = SCREEN_W; if (y1 > SCREEN_H) y1 = SCREEN_H;
        if (x1 <= x0 || y1 <= y0) { x0 = y0 = 0; x1 = y1 = 1; }
    }
    s_scx0 = x0; s_scy0 = y0; s_scx1 = x1; s_scy1 = y1;
    s_ctxCx0 = x0 * 4; s_ctxCy0 = y0 * 4; s_ctxCx1 = x1 * 4; s_ctxCy1 = y1 * 4;
    if (s_scene) rdpq_set_scissor(x0, y0, x1, y1);
}
void GR_SetViewPort(int, int, int, int) {}
void GR_SetOverrideTextureSize(int, int) {}
void GR_SetWireframe(int) {}
void GR_PushDebugLabel(const char *) {}
void GR_PopDebugLabel() {}

// ---------------------------------------------------------------- nucleo por triangulo (usado pelo caminho antigo e pelo direto)
// PV: vertice ja em coordenadas do RDP (1/4 de pixel), cor RGBA pronta e UV da pagina
struct PV { int X4, Y4; uint32_t rgba; int s32, t32; };
static bool s_subq;                           // true enquanto desenha pedacos de um quad subdividido
static int s_subTu, s_subTv;                  // bloco de textura (alinhado) do pedaco atual
#define D2_SUBQ_EDGE(a) s_subq   // s32/t32 = u/v em 1/32 de texel (permite subdividir quads)
static bool s_ctxTex;                         // contexto do lote atual (definido por begin_batch)
static int s_ctxTileW, s_ctxTileH;
static int s_ctxSx16 = 65536, s_ctxSy16 = 65536;

static inline bool ensure_slots(void)
{
    if (__builtin_expect(s_slots != NULL, 1)) return true;
    s_slots = (TexSlot *)malloc(sizeof(TexSlot) * TEX_SLOTS);
    assertf(s_slots != NULL, "FALHA CRITICA: Memoria insuficiente no Heap para o cache de texturas (%d bytes)!\n", (int)(sizeof(TexSlot) * TEX_SLOTS));
    memset(s_slots, 0, sizeof(TexSlot) * TEX_SLOTS);
    s_lastUp.clut = -1;
    return true;
}

#ifdef D2_ZBUF_CPU
static inline void begin_batch(bool tex, BlendMode bm, bool z = false)
{
    z = z && s_zOn;
    const int bkey = (tex ? (1 + (int)s_texFormat) * 8 + (int)bm : (int)bm) | (z ? 0x1000 : 0);
    if (__builtin_expect(bkey == s_batchKey, 1)) return;
    s_batchKey = bkey;
    s_zCur = z;
#else
static inline void begin_batch(bool tex, BlendMode bm)
{
    const int bkey = (tex ? (1 + (int)s_texFormat) * 8 + (int)bm : (int)bm) | (s_addCI ? 0x800 : 0);
    if (__builtin_expect(bkey == s_batchKey, 1)) return;
    s_batchKey = bkey;
#endif
    set_mode(tex, (int)s_texFormat, bm);
    s_ctxTex = tex;
    if (tex && (bm == BM_ADD || bm == BM_ADD_QUATER_SOURCE || bm == BM_SUBTRACT))
    {
        s_ctxTileW = 32; s_ctxTileH = 32;
    }
    else
    {
        s_ctxTileW = 64; s_ctxTileH = s_texFormat == TF_4_BIT ? 64 : s_texFormat == TF_8_BIT ? 32 : 16;
    }
    s_ctxCx0 = s_scx0 * 4; s_ctxCx1 = s_scx1 * 4; s_ctxCy0 = s_scy0 * 4; s_ctxCy1 = s_scy1 * 4;
    // escala tela do PS1 -> tela do N64: so recalcula quando o tamanho de uma das duas muda (divisoes em float custam caro)
    int &lw = s_dispLw, &lh = s_dispLh;
    if (__builtin_expect(activeDispEnv.disp.w != lw || activeDispEnv.disp.h != lh, 0))
    {
        lw = activeDispEnv.disp.w; lh = activeDispEnv.disp.h;
#if D2_LOG
        {   // medicao para os menus em alta resolucao: RAM livre quando a tela do PS1 muda de tamanho
            heap_stats_t hs; sys_get_heap_stats(&hs);
            debugf("[disp] PS1 %dx%d heap livre=%d KB (total %d KB)\n", lw, lh, (hs.total - hs.used) / 1024, hs.total / 1024);
        }
#endif
        const float sx = lw > 0 ? (float)SCREEN_W / (float)lw : 1.0f;
        const float sy = s_cropY || lh <= 0 ? 1.0f : (float)SCREEN_H / (float)lh;
        s_ctxSx16 = (int)(sx * 65536.0f + 0.5f); s_ctxSy16 = (int)(sy * 65536.0f + 0.5f);
    }
}

static inline void check_clip(void)
{
    const RECT16 &c = activeDrawEnv.clip;
    if (__builtin_expect(c.x != s_clipKey[0] || c.y != s_clipKey[1] || c.w != s_clipKey[2] || c.h != s_clipKey[3] ||
        (activeDispEnv.disp.x | (activeDispEnv.disp.w << 16)) != s_clipKey[4] || (activeDispEnv.disp.y | (activeDispEnv.disp.h << 16)) != s_clipKey[5], 0))
        GR_SetupClipMode(&c, 1);
}

// 1f: o recorte/tela so mudam por PutDrawEnv/PutDispEnv (antes do DrawOTag) ou por pacote DR_* dentro da OT;
// a validacao completa so roda quando um desses aconteceu, nao a cada primitiva
static inline void check_clip_fast(void) { if (__builtin_expect(s_envDirty, 0)) { check_clip(); s_envDirty = false; } }
static bool s_noSizeLimit = false;

static void tri_core(const PV *A, const PV *B, const PV *C, int page, int clut)
{
    track_ovl_switch(0);
    const PV *v[3] = { A, B, C };
    int X4[3] = { A->X4, B->X4, C->X4 }, Y4[3] = { A->Y4, B->Y4, C->Y4 };
    uint32_t rgba[3] = { A->rgba, B->rgba, C->rgba };
    int mnx = X4[0], mxx = X4[0], mny = Y4[0], mxy = Y4[0];
    if (X4[1] < mnx) mnx = X4[1]; if (X4[1] > mxx) mxx = X4[1]; if (Y4[1] < mny) mny = Y4[1]; if (Y4[1] > mxy) mxy = Y4[1];
    if (X4[2] < mnx) mnx = X4[2]; if (X4[2] > mxx) mxx = X4[2]; if (Y4[2] < mny) mny = Y4[2]; if (Y4[2] > mxy) mxy = Y4[2];
    // fora do scissor?
    if (mxx < s_ctxCx0 || mnx >= s_ctxCx1 || mxy < s_ctxCy0 || mny >= s_ctxCy1)
    {
        return;
    }

    // Descarte de triangulos de area zero (degenerados), como a GPU do PS1
    long long dx01 = (long long)X4[1] - X4[0], dy01 = (long long)Y4[1] - Y4[0];
    long long dx02 = (long long)X4[2] - X4[0], dy02 = (long long)Y4[2] - Y4[0];
    if (dx01 * dy02 - dx02 * dy01 == 0LL)
    {
        return;
    }


    // Regra da GPU do PS1: descarta o triangulo quando a largura for > 1023 ou a altura > 511 em coordenadas PSX
    if (!s_noSizeLimit)
    {
        const int dX4 = mxx - mnx;
        const int dY4 = mxy - mny;
        if ((long long)dX4 * 16384LL > 1023LL * (long long)s_ctxSx16 ||
            (long long)dY4 * 16384LL > 511LL * (long long)s_ctxSy16)
        {
            return;
        }
    }

    // Se o triangulo ultrapassa o range do RDP 12-bit ou tem dimensao extrema (>4000px),
    // recorta contra o viewport estendido para evitar que predios desaparecam ou gerem artefatos gigantes
    if (mnx < -256 || mxx > (SCREEN_W + 64) * 4 || mny < -256 || mxy > (SCREEN_H + 64) * 4 || mxx - mnx > 16000 || mxy - mny > 16000)
    {
        DV pin[3], ptmp1[8], ptmp2[8];
        for (int i = 0; i < 3; i++) {
            pin[i].x = X4[i] * 0.25f; pin[i].y = Y4[i] * 0.25f;
            pin[i].u = v[i]->s32 * (1.0f / 32.0f); pin[i].v = v[i]->t32 * (1.0f / 32.0f);
            pin[i].r = ((rgba[i] >> 24) & 255) / 255.0f;
            pin[i].g = ((rgba[i] >> 16) & 255) / 255.0f;
            pin[i].b = ((rgba[i] >> 8) & 255) / 255.0f;
            pin[i].a = (rgba[i] & 255) / 255.0f;
        }
        int np = 3;
        np = clip_poly_screen(pin, np, ptmp1, 0, -64.0f, true);
        if (np < 3) {
            return;
        }
        np = clip_poly_screen(ptmp1, np, ptmp2, 0, (float)(SCREEN_W + 64), false);
        if (np < 3) {
            return;
        }
        np = clip_poly_screen(ptmp2, np, ptmp1, 1, -64.0f, true);
        if (np < 3) {
            return;
        }
        np = clip_poly_screen(ptmp1, np, ptmp2, 1, (float)(SCREEN_H + 64), false);
        if (np < 3) {
            return;
        }

        for (int i = 1; i + 1 < np; i++) {
            PV sub[3];
            const DV *d[3] = { &ptmp2[0], &ptmp2[i], &ptmp2[i + 1] };
            for (int k = 0; k < 3; k++) {
                float kx = d[k]->x, ky = d[k]->y;
                if (kx < -64.0f) kx = -64.0f; else if (kx > (float)(SCREEN_W + 64)) kx = (float)(SCREEN_W + 64);
                if (ky < -64.0f) ky = -64.0f; else if (ky > (float)(SCREEN_H + 64)) ky = (float)(SCREEN_H + 64);
                sub[k].X4 = fl4(kx);
                sub[k].Y4 = fl4(ky);
                if (sub[k].X4 < -256) sub[k].X4 = -256; else if (sub[k].X4 > (SCREEN_W + 64) * 4) sub[k].X4 = (SCREEN_W + 64) * 4;
                if (sub[k].Y4 < -256) sub[k].Y4 = -256; else if (sub[k].Y4 > 1216) sub[k].Y4 = 1216;
                sub[k].rgba = ((uint32_t)(d[k]->r * 255.0f) << 24) |
                              ((uint32_t)(d[k]->g * 255.0f) << 16) |
                              ((uint32_t)(d[k]->b * 255.0f) << 8)  |
                              ((uint32_t)(d[k]->a * 255.0f) & 255);
                sub[k].s32 = (int)(d[k]->u * 32.0f + 0.5f);
                sub[k].t32 = (int)(d[k]->v * 32.0f + 0.5f);
            }
            int dx01 = sub[1].X4 - sub[0].X4, dy01 = sub[1].Y4 - sub[0].Y4;
            int dx02 = sub[2].X4 - sub[0].X4, dy02 = sub[2].Y4 - sub[0].Y4;
            if (dx01 * dy02 - dx02 * dy01 == 0) {
                continue;
            }
            tri_core(&sub[0], &sub[1], &sub[2], page, clut);
        }
        return;
    }

    s_triCount++;
    if (!s_ctxTex)
    {
        uint32_t res = AUTOSYNC_PIPE;
        __rdpq_autosync_use(res);
        for (int i = 0; i < 3; i++)
            rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 32 * i, ((uint32_t)(int16_t)X4[i] << 16) | ((uint32_t)Y4[i] & 0xFFFF), 0, rgba[i], 0, 0, 0);
        rdpq_write(12, RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE, 0xC000 | ((RDPQ_CMD_TRI | 4) << 8));
        d2_drawn();
        return;
    }
    s_texTriCount++;

    int smin = A->s32, smax = smin, tmin = A->t32, tmax = tmin;
    for (int i = 1; i < 3; i++)
    {
        if (v[i]->s32 < smin) smin = v[i]->s32; if (v[i]->s32 > smax) smax = v[i]->s32;
        if (v[i]->t32 < tmin) tmin = v[i]->t32; if (v[i]->t32 > tmax) tmax = v[i]->t32;
    }
    // texels usados: de floor(min) ate o texel que contem max (coordenada inteira = o proprio texel)
    const int umin = smin >> 5, vmin = tmin >> 5;
    int umax = (smax & 31) ? (smax >> 5) : (smax >> 5) - ((smax > smin) && D2_SUBQ_EDGE(A) ? 1 : 0), vmax = (tmax & 31) ? (tmax >> 5) : (tmax >> 5) - ((tmax > tmin) && D2_SUBQ_EDGE(A) ? 1 : 0);
    if (umax < umin) umax = umin; if (vmax < vmin) vmax = vmin;
    if (umax > 255) umax = 255;
    if (vmax > 255) vmax = 255;
    const int uw = umax - umin + 1, vh = vmax - vmin + 1;
    const int tileW = s_ctxTileW, tileH = s_ctxTileH;

    // quanto da tela cobre vs. quanto de textura: define o passo (como um "mip" por amostragem de ponto)
    int sarea = ((mxx - mnx) * (mxy - mny)) >> 4;
    if (sarea < 1) sarea = 1;
    const int tarea = uw * vh;
    int step = 1;
    if (tarea > tileW * tileH) { if (tarea >= 64 * sarea) step = 8; else if (tarea >= 16 * sarea) step = 4; else if (tarea >= 4 * sarea) step = 2; }

    if (s_subq)
    {
        // pedaco de quad subdividido: usa o bloco alinhado inteiro (a mesma regiao para todos os pedacos do bloco = acerto no cache)
        const int w = s_subTu + tileW > 256 ? 256 - s_subTu : tileW, h = s_subTv + tileH > 256 ? 256 - s_subTv : tileH;
        if (!upload_region(page, clut, s_subTu, s_subTv, w, h, 1))
        {
            return;
        }
        __rdpq_autosync_use(AUTOSYNC_PIPE | AUTOSYNC_TILE(0) | AUTOSYNC_TMEM(0));
        for (int i = 0; i < 3; i++)
        {
            const int s = v[i]->s32 - s_upOu * 32, t = v[i]->t32 - s_upOv * 32;
            rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 32 * i, ((uint32_t)(int16_t)X4[i] << 16) | ((uint32_t)Y4[i] & 0xFFFF), 0, rgba[i], ((uint32_t)(int16_t)s << 16) | ((uint32_t)t & 0xFFFF), 0x10000, 0x10000);
        }
        rdpq_write(20, RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE, 0xC000 | ((RDPQ_CMD_TRI | 6) << 8));
        d2_drawn();
        return;
    }
    if (uw <= tileW * step && vh <= tileH * step)
    {
        // cabe em um bloco so
        int w = uw + 1, h = vh + 1;
        if (umin + w > 256) w = 256 - umin;
        if (vmin + h > 256) h = 256 - vmin;
        if (!upload_region(page, clut, umin, vmin, w, h, step))
        {
            w = uw; h = vh;      // a margem de +1 estoura a TMEM em blocos de 64x64 (4 bits): tenta sem ela
            if (!upload_region(page, clut, umin, vmin, w, h, step))
            {
                return;
            }
        }
        const int ou = step == 1 ? s_upOu : umin, ov = step == 1 ? s_upOv : vmin, mult = 32 / step;
        __rdpq_autosync_use(AUTOSYNC_PIPE | AUTOSYNC_TILE(0) | AUTOSYNC_TMEM(0));
        for (int i = 0; i < 3; i++)
        {
            const int s = step == 1 ? v[i]->s32 - ou * 32 : (v[i]->s32 - ou * 32) * mult / 32, t = step == 1 ? v[i]->t32 - ov * 32 : (v[i]->t32 - ov * 32) * mult / 32;
            rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 32 * i, ((uint32_t)(int16_t)X4[i] << 16) | ((uint32_t)Y4[i] & 0xFFFF), 0, rgba[i], ((uint32_t)(int16_t)s << 16) | ((uint32_t)t & 0xFFFF), 0x10000, 0x10000);
        }
        rdpq_write(20, RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE, 0xC000 | ((RDPQ_CMD_TRI | 6) << 8));
        d2_drawn();
        return;
    }
    // grande demais: recorta o triangulo em blocos alinhados da textura (coordenadas ja na escala do RDP)
    DV p[3];
    for (int i = 0; i < 3; i++)
    {
        p[i].x = X4[i] * 0.25f; p[i].y = Y4[i] * 0.25f; p[i].u = v[i]->s32 * (1.0f / 32); p[i].v = v[i]->t32 * (1.0f / 32);
        p[i].r = ((rgba[i] >> 24) + 0.5f) / 255.0f; p[i].g = (((rgba[i] >> 16) & 255) + 0.5f) / 255.0f; p[i].b = (((rgba[i] >> 8) & 255) + 0.5f) / 255.0f; p[i].a = ((rgba[i] & 255) + 0.5f) / 255.0f;
    }
    const int bw = tileW * step, bh = tileH * step;
    const int tu0 = (umin / bw) * bw, tv0 = (vmin / bh) * bh;
    for (int tv = tv0; tv <= vmax && tv < 256; tv += bh)
        for (int tu = tu0; tu <= umax && tu < 256; tu += bw)
        {
            DV a[10], b[10];
            int n = 3;
            memcpy(a, p, sizeof(p));
            n = clip_poly(a, n, b, 0, (float)tu, true);          if (n < 3) {
                continue;
            }
            n = clip_poly(b, n, a, 0, (float)(tu + bw), false);  if (n < 3) {
                continue;
            }
            n = clip_poly(a, n, b, 1, (float)tv, true);          if (n < 3) {
                continue;
            }
            n = clip_poly(b, n, a, 1, (float)(tv + bh), false);  if (n < 3) {
                continue;
            }
            int w = bw, h = bh;
            if (tu + w > 256) w = 256 - tu;
            if (tv + h > 256) h = 256 - tv;
            if (w <= 0 || h <= 0) continue;
            bool up_ok = upload_region(page, clut, tu, tv, w, h, step);
            if (!up_ok) {
                continue;
            }
            for (int i = 1; i + 1 < n; i++) {
                emit_tri(true, a[0], a[i], a[i + 1], (float)(step == 1 ? s_upOu : tu), (float)(step == 1 ? s_upOv : tv), 1.0f / step, 1.0f, 1.0f);
                s_nSub++;
            }
        }
}

static const uint8_t s_shadeLut[256] = {
      0,   1,   3,   5,   7,   9,  11,  13,  15,  17,  19,  21,  23,  25,  27,  29,
     31,  33,  35,  37,  39,  41,  43,  45,  47,  49,  51,  53,  55,  57,  59,  61,
     63,  65,  67,  69,  71,  73,  75,  77,  79,  81,  83,  85,  87,  89,  91,  93,
     95,  97,  99, 101, 103, 105, 107, 109, 111, 113, 115, 117, 119, 121, 123, 125,
    127, 129, 131, 133, 135, 137, 139, 141, 143, 145, 147, 149, 151, 153, 155, 157,
    159, 161, 163, 165, 167, 169, 171, 173, 175, 177, 179, 181, 183, 185, 187, 189,
    191, 193, 195, 197, 199, 201, 203, 205, 207, 209, 211, 213, 215, 217, 219, 221,
    223, 225, 227, 229, 231, 233, 235, 237, 239, 241, 243, 245, 247, 249, 251, 253,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255
};
static inline uint32_t shade_rgba(unsigned r, unsigned g, unsigned b)
{
    return ((uint32_t)s_shadeLut[r & 255] << 24) |
           ((uint32_t)s_shadeLut[g & 255] << 16) |
           ((uint32_t)s_shadeLut[b & 255] << 8)  | 255;
}

static inline uint32_t calc_vertex_color_raw(unsigned r, unsigned g, unsigned b, BlendMode blend, bool textured)
{
    const uint32_t sr = textured ? s_shadeLut[r & 255] : (r & 255);
    const uint32_t sg = textured ? s_shadeLut[g & 255] : (g & 255);
    const uint32_t sb = textured ? s_shadeLut[b & 255] : (b & 255);

    if (blend == BM_ADD || blend == BM_ADD_QUATER_SOURCE || blend == BM_SUBTRACT)
    {
        uint32_t a_s = sr > sg ? (sr > sb ? sr : sb) : (sg > sb ? sg : sb);
        if (a_s == 0) return 0;
        uint32_t r_norm = (sr * 255) / a_s;
        uint32_t g_norm = (sg * 255) / a_s;
        uint32_t b_norm = (sb * 255) / a_s;
        if (r_norm > 255) r_norm = 255;
        if (g_norm > 255) g_norm = 255;
        if (b_norm > 255) b_norm = 255;
        uint32_t alpha = (blend == BM_ADD_QUATER_SOURCE) ? (a_s >> 2) : a_s;
        return (r_norm << 24) | (g_norm << 16) | (b_norm << 8) | alpha;
    }
    return (sr << 24) | (sg << 16) | (sb << 8) | 255;
}

static inline uint32_t calc_vertex_color(unsigned r, unsigned g, unsigned b, BlendMode blend, bool textured)
{
    return calc_vertex_color_raw(r, g, b, blend, textured);
}

static inline void calc_primitive_colors(uint32_t *outRgba, int count, const uint8_t *cr, const uint8_t *cg, const uint8_t *cb, BlendMode bm, bool textured)
{
    if (bm == BM_ADD || bm == BM_ADD_QUATER_SOURCE)
    {
        uint32_t sr[4], sg[4], sb[4], as[4];
        uint32_t max_as = 0;
        int max_i = 0;
        for (int i = 0; i < count; i++)
        {
            const uint32_t r = cr ? cr[i] : 128;
            const uint32_t g = cg ? cg[i] : 128;
            const uint32_t b = cb ? cb[i] : 128;
            sr[i] = textured ? s_shadeLut[r & 255] : (r & 255);
            sg[i] = textured ? s_shadeLut[g & 255] : (g & 255);
            sb[i] = textured ? s_shadeLut[b & 255] : (b & 255);
            uint32_t a_s = sr[i] > sg[i] ? (sr[i] > sb[i] ? sr[i] : sb[i]) : (sg[i] > sb[i] ? sg[i] : sb[i]);
            as[i] = a_s;
            if (a_s > max_as)
            {
                max_as = a_s;
                max_i = i;
            }
        }
        uint32_t unif_rgb = 0;
        if (max_as > 0)
        {
            uint32_t r_norm = (sr[max_i] * 255) / max_as;
            uint32_t g_norm = (sg[max_i] * 255) / max_as;
            uint32_t b_norm = (sb[max_i] * 255) / max_as;
            if (r_norm > 255) r_norm = 255;
            if (g_norm > 255) g_norm = 255;
            if (b_norm > 255) b_norm = 255;
            unif_rgb = (r_norm << 24) | (g_norm << 16) | (b_norm << 8);
        }
        for (int i = 0; i < count; i++)
        {
            uint32_t alpha = (bm == BM_ADD_QUATER_SOURCE) ? (as[i] >> 2) : as[i];
            outRgba[i] = unif_rgb | alpha;
        }
    }
    else
    {
        for (int i = 0; i < count; i++)
        {
            const uint32_t r = cr ? cr[i] : 128;
            const uint32_t g = cg ? cg[i] : 128;
            const uint32_t b = cb ? cb[i] : 128;
            outRgba[i] = calc_vertex_color(r, g, b, bm, textured);
        }
    }
}




// Quad texturizado cujo UV (retangulo alinhado aos eixos) nao cabe na TMEM (ex.: ceu 128x84): divide o quad nas linhas dos blocos
// de textura (multiplos de tileW/tileH na pagina), interpolando posicao/cor. Substitui o recorte de poligonos em float.
static int bounds_list(int a32, int b32, int tile, int *out)
{
    // fracoes em ponto fixo 16.16 (0..65536) ao longo de a->b onde a coordenada cruza um multiplo de 'tile' texels (inclui 0 e 1)
    int n = 0; out[n++] = 0;
    const int lo = a32 < b32 ? a32 : b32, hi = a32 < b32 ? b32 : a32, step32 = tile * 32;
    if (hi > lo)
    {
        int tmp[16]; int m = 0;
        for (int b = (lo / step32 + 1) * step32; b < hi && m < 16; b += step32) tmp[m++] = (int)(((long long)(b - a32) << 16) / (b32 - a32));
        if (a32 > b32) for (int i = m - 1; i >= 0; i--) out[n++] = tmp[i]; else for (int i = 0; i < m; i++) out[n++] = tmp[i];
    }
    out[n++] = 65536;
    return n;
}
static inline int lerp16(int a, int b, int f) { return a + (int)(((long long)(b - a) * f) >> 16); }
static inline uint32_t lerp_rgba(uint32_t a, uint32_t b, int f)
{
    if (a == b) return a;
    uint32_t r = 0;
    for (int sh = 0; sh < 32; sh += 8) r |= (uint32_t)lerp16((a >> sh) & 255, (b >> sh) & 255, f) << sh;
    return r;
}
static inline PV bilerp(const PV *q, int fs, int ft)
{
    PV r;
    const int x0 = lerp16(q[0].X4, q[1].X4, fs), x1 = lerp16(q[2].X4, q[3].X4, fs);
    const int y0 = lerp16(q[0].Y4, q[1].Y4, fs), y1 = lerp16(q[2].Y4, q[3].Y4, fs);
    const int s0 = lerp16(q[0].s32, q[1].s32, fs), s1 = lerp16(q[2].s32, q[3].s32, fs);
    const int t0 = lerp16(q[0].t32, q[1].t32, fs), t1 = lerp16(q[2].t32, q[3].t32, fs);
    r.X4 = lerp16(x0, x1, ft); r.Y4 = lerp16(y0, y1, ft); r.s32 = lerp16(s0, s1, ft); r.t32 = lerp16(t0, t1, ft);
    r.rgba = lerp_rgba(lerp_rgba(q[0].rgba, q[1].rgba, fs), lerp_rgba(q[2].rgba, q[3].rgba, fs), ft);
    return r;
}
static bool subdiv_quad(const PV *q, int page, int clut)
{
    const int tw = s_ctxTileW, th = s_ctxTileH;
    // retangulo alinhado: caso A (u varia com s = 0->1, v com t = 0->2) ou caso B (u com t, v com s)
    const bool A = q[0].s32 == q[2].s32 && q[1].s32 == q[3].s32 && q[0].t32 == q[1].t32 && q[2].t32 == q[3].t32;
    const bool B = q[0].s32 == q[1].s32 && q[2].s32 == q[3].s32 && q[0].t32 == q[2].t32 && q[1].t32 == q[3].t32;
    if (!A && !B) return false;
    const int us0 = q[0].s32, us1 = A ? q[1].s32 : q[2].s32;     // u ao longo do eixo que varia
    const int vs0 = q[0].t32, vs1 = A ? q[2].t32 : q[1].t32;
    const int uspan = (us1 > us0 ? us1 - us0 : us0 - us1) >> 5, vspan = (vs1 > vs0 ? vs1 - vs0 : vs0 - vs1) >> 5;
    if (uspan + 2 <= tw && vspan + 2 <= th) return false;        // ja cabe
    int fu[18], fv[18];
    const int nu = bounds_list(us0, us1, tw, fu), nv = bounds_list(vs0, vs1, th, fv);
    s_subq = true;
    for (int j = 0; j + 1 < nv; j++)
        for (int i = 0; i + 1 < nu; i++)
        {
            // fracoes (s ao longo de 0->1, t ao longo de 0->2) do sub-quad
            int s0, s1, t0, t1;
            if (A) { s0 = fu[i]; s1 = fu[i + 1]; t0 = fv[j]; t1 = fv[j + 1]; }
            else   { s0 = fv[j]; s1 = fv[j + 1]; t0 = fu[i]; t1 = fu[i + 1]; }
            PV p[4] = { bilerp(q, s0, t0), bilerp(q, s1, t0), bilerp(q, s0, t1), bilerp(q, s1, t1) };
            {   // bloco alinhado que contem o pedaco (pelo centro do pedaco)
                const int cs = (p[0].s32 + p[1].s32 + p[2].s32 + p[3].s32) >> 7, ct = (p[0].t32 + p[1].t32 + p[2].t32 + p[3].t32) >> 7;
                s_subTu = (cs / tw) * tw; s_subTv = (ct / th) * th;
            }
            tri_core(&p[0], &p[1], &p[2], page, clut);
            tri_core(&p[1], &p[3], &p[2], page, clut);
        }
    s_subq = false;
    return true;
}

// ---------------------------------------------------------------- caminho direto: poligono do PS1 (OT) -> RDP, sem GrVertex/lotes
// Chamado por ProcessFlatPoly/ProcessGouraudPoly (PsyX_GPU.cpp). Devolve o tamanho do primitivo (em palavras) ou 0 para o caminho antigo.
static unsigned int s_dCnt;
int d2_direct_poly_i(P_TAG *tag);
int d2_direct_poly(P_TAG *tag);
int d2_direct_poly_c(P_TAG *tag, int code);
// quad texturizado de 4 bits (pagina em x >= 512): o RSP monta os dois triangulos, com 7 palavras de comando em vez de ~30 escritas pela CPU
static uint32_t s_fat;   // bit 14 da pagina no quad atual do caminho generico (ver D2_FAT)
static bool rsp_ft4(const short *xs, const short *ys, const unsigned char *us, const unsigned char *vs, int tpage, int clut, uint32_t col, int ofx, int ofy, int alpha = 255);
// Quads com extensao de UV > 64 texels nao cabem na janela CI4 64x64: divide em grade bilinear (ns x nt) em que cada celula cabe
// na janela e envia cada uma ao RSP (antes iam todos para o caminho da CPU: tri_core + rdpq_triangle_rsp). Vertices compartilhados
// sao calculados uma vez so (sem frestas). Se alguma celula ainda nao couber, nada e enviado e o quad cai no caminho da CPU.
static int d2_ext(int a, int b, int c, int d) { int m = a > b ? a : b; if (c > m) m = c; if (d > m) m = d; return m; }
static int d2_ab(int v) { return v < 0 ? -v : v; }
static __attribute__((noinline, cold)) bool rsp_ft4_split(const short *xs, const short *ys, const unsigned char *us, const unsigned char *vs, int tpage, int clut, uint32_t col, int ofx, int ofy, int alpha)
{
    const int es = d2_ext(d2_ab(us[1] - us[0]), d2_ab(us[3] - us[2]), d2_ab(vs[1] - vs[0]), d2_ab(vs[3] - vs[2]));
    const int et = d2_ext(d2_ab(us[2] - us[0]), d2_ab(us[3] - us[1]), d2_ab(vs[2] - vs[0]), d2_ab(vs[3] - vs[1]));
    int ns = (es + 61) / 62, nt = (et + 61) / 62;
    if (ns < 1) ns = 1;
    if (nt < 1) nt = 1;
    if (ns > 5 || nt > 5 || ns * nt > 16) return false;
    short gx[6][6], gy[6][6]; unsigned char gu[6][6], gv[6][6];
    const int den = ns * nt;
    // divisao por den (1..16) como multiplicacao pelo inverso: numeradores sempre >= 0 e < 2^20, e ((n * m) >> 32) == n / den
    // para todo n < 2^22 (verificado exaustivamente para den 2..16); divu custava ~37 ciclos, 4 por ponto da grade
    const uint32_t dm = den > 1 ? (uint32_t)((1ull << 32) / (uint32_t)den) + 1u : 0u;
    auto dv = [dm](int n) -> int { return dm ? (int)(((uint64_t)(uint32_t)n * dm) >> 32) : n; };
    for (int j = 0; j <= nt; j++)
        for (int i = 0; i <= ns; i++)
        {
            const int w0 = (ns - i) * (nt - j), w1 = i * (nt - j), w2 = (ns - i) * j, w3 = i * j;
            const int bx = 32768, hd = den >> 1;
            gx[j][i] = (short)(dv(w0 * (xs[0] + bx) + w1 * (xs[1] + bx) + w2 * (xs[2] + bx) + w3 * (xs[3] + bx) + hd) - bx);
            gy[j][i] = (short)(dv(w0 * (ys[0] + bx) + w1 * (ys[1] + bx) + w2 * (ys[2] + bx) + w3 * (ys[3] + bx) + hd) - bx);
            gu[j][i] = (unsigned char)dv(w0 * us[0] + w1 * us[1] + w2 * us[2] + w3 * us[3] + hd);
            gv[j][i] = (unsigned char)dv(w0 * vs[0] + w1 * vs[1] + w2 * vs[2] + w3 * vs[3] + hd);
        }
    for (int j = 0; j < nt; j++)
        for (int i = 0; i < ns; i++)
        {
            int umn = 255, umx = 0, vmn = 255, vmx = 0;
            for (int k = 0; k < 4; k++)
            {
                const int uu = gu[j + (k >> 1)][i + (k & 1)], vv = gv[j + (k >> 1)][i + (k & 1)];
                if (uu < umn) umn = uu; if (uu > umx) umx = uu; if (vv < vmn) vmn = vv; if (vv > vmx) vmx = vv;
            }
            if (umx - umn > 64 || vmx - vmn > 64) return false;
        }
    for (int j = 0; j < nt; j++)
        for (int i = 0; i < ns; i++)
        {
            const short qx[4] = { gx[j][i], gx[j][i + 1], gx[j + 1][i], gx[j + 1][i + 1] };
            const short qy[4] = { gy[j][i], gy[j][i + 1], gy[j + 1][i], gy[j + 1][i + 1] };
            const unsigned char qu[4] = { gu[j][i], gu[j][i + 1], gu[j + 1][i], gu[j + 1][i + 1] };
            const unsigned char qv[4] = { gv[j][i], gv[j][i + 1], gv[j + 1][i], gv[j + 1][i + 1] };
            if (!rsp_ft4(qx, qy, qu, qv, tpage, clut, col, ofx, ofy, alpha)) return false;   // so ocorre por falha de carga de janela (nada enviado antes: raro)
        }
    return true;
}
static bool rsp_ft4(const short *xs, const short *ys, const unsigned char *us, const unsigned char *vs, int tpage, int clut, uint32_t col, int ofx, int ofy, int alpha)
{
    if (!s_d2gpuOvl || s_ctxSx16 != 65536 || s_ctxSy16 != 65536) { s_ft4RejScale++; return false; }
    if (s_texFormat != TF_4_BIT) { s_ft4RejFmt++; return false; }
    short minx = xs[0], maxx = xs[0], miny = ys[0], maxy = ys[0];
    int umin = us[0], umax = us[0], vmin = vs[0], vmax = vs[0];
    for (int i = 1; i < 4; i++)
    {
        if (xs[i] < minx) minx = xs[i]; if (xs[i] > maxx) maxx = xs[i];
        if (ys[i] < miny) miny = ys[i]; if (ys[i] > maxy) maxy = ys[i];
        if (us[i] < umin) umin = us[i]; if (us[i] > umax) umax = us[i];
        if (vs[i] < vmin) vmin = vs[i]; if (vs[i] > vmax) vmax = vs[i];
    }
    const int sx0 = (minx + ofx) << 2, sx1 = (maxx + ofx) << 2, sy0 = (miny + ofy) << 2, sy1 = (maxy + ofy) << 2;
    if (sx1 < s_ctxCx0 || sx0 >= s_ctxCx1 || sy1 < s_ctxCy0 || sy0 >= s_ctxCy1) return true;     // fora do recorte: nada a desenhar
    if (sx0 < -4096 || sx1 > 4095 || sy0 < -4096 || sy1 > 4095 || sx1 - sx0 > 16000 || sy1 - sy0 > 16000) { s_ft4RejClip++; return false; }
    const int uw = (umax > umin) ? (umax - umin) : 1, vh = (vmax > vmin) ? (vmax - vmin) : 1;
    int ns = 0, nt = 0;
#ifdef D2_ZBUFFER
    if (s_zmodeCur && (uw > 64 || vh > 64)) { if (rsp_ft4_split(xs, ys, us, vs, tpage, clut, col, ofx, ofy, alpha)) return true; s_ft4RejDim++; return false; }
#endif
    if (uw > 64 || vh > 64)
    {
        // UV retangular (direta ou girada 90 graus): o RSP divide o quad em grade (D2G_Cmd_SplitW); o resto continua na CPU
        int es, et;
        if (us[0] == us[2] && us[1] == us[3] && vs[0] == vs[1] && vs[2] == vs[3]) { es = d2_ab(us[1] - us[0]); et = d2_ab(vs[2] - vs[0]); }
        else if (us[0] == us[1] && us[2] == us[3] && vs[0] == vs[2] && vs[1] == vs[3]) { es = d2_ab(vs[1] - vs[0]); et = d2_ab(us[2] - us[0]); }
        else { if (rsp_ft4_split(xs, ys, us, vs, tpage, clut, col, ofx, ofy, alpha)) return true; s_ft4RejDim++; return false; }
        ns = es > 186 ? (es > 248 ? 5 : 4) : es > 124 ? 3 : es > 62 ? 2 : 1;
        nt = et > 186 ? (et > 248 ? 5 : 4) : et > 124 ? 3 : et > 62 ? 2 : 1;
    }
    d2w_ready();
    track_ovl_switch(s_d2gpuOvl);
    if (s_rspOfx != ofx || s_rspOfy != ofy)
    {
        s_rspOfx = ofx; s_rspOfy = ofy;
        rspq_write(s_d2gpuOvl, D2G_CMD_SET_OFFSET, 0, ((uint32_t)(int16_t)ofx << 16) | ((uint32_t)(int16_t)ofy & 0xFFFF));
    }
    if (alpha != s_rspAlpha) { s_rspAlpha = alpha; rspq_write(s_d2gpuOvl, D2G_CMD_SET_ALPHA, 0, (uint32_t)alpha); }
#define D2_XYW(i) (((uint32_t)(uint16_t)xs[i] << 16) | (uint16_t)ys[i])
#define D2_UVW(i, lo) (((uint32_t)us[i] << 24) | ((uint32_t)vs[i] << 16) | (uint32_t)(lo))
    if (ns)
    {
        static const unsigned short step[6] = { 0, 32767, 16383, 10922, 8191, 6553 };
#define D2_XY8(i) (((uint32_t)(uint16_t)(xs[i] << 3) << 16) | (uint16_t)(ys[i] << 3))
#define D2_UV8(i) (((uint32_t)us[i] << 19) | ((uint32_t)vs[i] << 3))
        rspq_write(s_d2gpuOvl, D2G_CMD_SPLITW, col, ((uint32_t)((tpage & 31) | s_fat) << 16) | d2_pal_key(clut), ((uint32_t)step[ns] << 16) | step[nt],
                   D2_XY8(0), D2_UV8(0), D2_XY8(1), D2_UV8(1), D2_XY8(2), D2_UV8(2), D2_XY8(3), D2_UV8(3), 0);
    }
    else
    rspq_write(s_d2gpuOvl, D2G_CMD_POLY_FT4W, col, D2_XYW(0), D2_UVW(0, d2_pal_key(clut)), D2_XYW(1), D2_UVW(1, (tpage & 0x1FF) | s_fat),
               D2_XYW(2), D2_UVW(2, (umin << 8) | vmin), D2_XYW(3), D2_UVW(3, (uw << 8) | vh));
    d2w_done(false);
    d2_drawn();
    s_rspFT4Count++;
    s_triCount += 2;
    s_texTriCount += 2;
    return true;
}
// triangulo texturizado de 4 bits com cor por vertice (gouraud), montado pelo RSP
static bool rsp_gt3(const short *xs, const short *ys, const unsigned char *us, const unsigned char *vs, int tpage, int clut, const uint32_t *col, int ofx, int ofy)
{
    if (!s_d2gpuOvl || s_texFormat != TF_4_BIT || s_ctxSx16 != 65536 || s_ctxSy16 != 65536) return false;
    short minx = xs[0], maxx = xs[0], miny = ys[0], maxy = ys[0];
    int umin = us[0], umax = us[0], vmin = vs[0], vmax = vs[0];
    for (int i = 1; i < 3; i++)
    {
        if (xs[i] < minx) minx = xs[i]; if (xs[i] > maxx) maxx = xs[i];
        if (ys[i] < miny) miny = ys[i]; if (ys[i] > maxy) maxy = ys[i];
        if (us[i] < umin) umin = us[i]; if (us[i] > umax) umax = us[i];
        if (vs[i] < vmin) vmin = vs[i]; if (vs[i] > vmax) vmax = vs[i];
    }
    const int sx0 = (minx + ofx) << 2, sx1 = (maxx + ofx) << 2, sy0 = (miny + ofy) << 2, sy1 = (maxy + ofy) << 2;
    if (sx1 < s_ctxCx0 || sx0 >= s_ctxCx1 || sy1 < s_ctxCy0 || sy0 >= s_ctxCy1) return true;
    if (sx0 < -4096 || sx1 > 4095 || sy0 < -4096 || sy1 > 4095 || sx1 - sx0 > 16000 || sy1 - sy0 > 16000) return false;
    const int uw = (umax > umin) ? (umax - umin) : 1, vh = (vmax > vmin) ? (vmax - vmin) : 1;
    if (uw > 64 || vh > 64) return false;
    d2w_ready();
    track_ovl_switch(s_d2gpuOvl);
    if (s_rspOfx != ofx || s_rspOfy != ofy)
    {
        s_rspOfx = ofx; s_rspOfy = ofy;
        rspq_write(s_d2gpuOvl, D2G_CMD_SET_OFFSET, 0, ((uint32_t)(int16_t)ofx << 16) | ((uint32_t)(int16_t)ofy & 0xFFFF));
    }
    rspq_write(s_d2gpuOvl, D2G_CMD_POLY_GT3W, col[0], D2_XYW(0), D2_UVW(0, d2_pal_key(clut)), ((uint32_t)uw << 24) | col[1], D2_XYW(1), D2_UVW(1, tpage & 0xFFFF),
               ((uint32_t)vh << 24) | col[2], D2_XYW(2), D2_UVW(2, (umin << 8) | vmin));
    d2w_done(false);
    d2_drawn();
    s_rspFT4Count++;
    s_triCount++;
    s_texTriCount++;
    return true;
}
// triangulo gouraud de carro com perspectiva e vertices em 1/4 de pixel (D2_CAR_PERSP), montado pelo RSP (D2G_Cmd_PolyGT3P)
static bool rsp_gt3p(const D2CarGT3 *q, int ofx, int ofy) { (void)q; (void)ofx; (void)ofy; return false; }
#define D2_MM(lo, hi, v) do { const int vv_ = (v); if (vv_ < lo) lo = vv_; if (vv_ > hi) hi = vv_; } while (0)
#ifdef D2_ZBUFFER
static bool draw_ground_perspective(const POLY_FT4 *p, const unsigned short *depth, int ofx, int ofy, bool q);
// quad com textura maior que a janela de 64 texels: grade com interpolacao correta em perspectiva, cada celula com o seu Z
static __attribute__((noinline)) bool ground_split_z(const POLY_FT4 *p, const unsigned short *depth, int ofx, int ofy)
{
    const int us[4] = { p->u0, p->u1, p->u2, p->u3 }, vs[4] = { p->v0, p->v1, p->v2, p->v3 };
    const int es = d2_ext(d2_ab(us[1] - us[0]), d2_ab(us[3] - us[2]), d2_ab(vs[1] - vs[0]), d2_ab(vs[3] - vs[2]));
    const int et = d2_ext(d2_ab(us[2] - us[0]), d2_ab(us[3] - us[1]), d2_ab(vs[2] - vs[0]), d2_ab(vs[3] - vs[1]));
    int ns = (es + 61) / 62, nt = (et + 61) / 62;
    if (ns < 1) ns = 1; if (nt < 1) nt = 1;
    if (ns > 5 || nt > 5) return false;
    const float px[4] = { (float)p->x0, (float)p->x1, (float)p->x2, (float)p->x3 }, py[4] = { (float)p->y0, (float)p->y1, (float)p->y2, (float)p->y3 };
    const float dq[4] = { (float)depth[0], (float)depth[1], (float)depth[2], (float)depth[3] };
    struct GP { uint32_t xy, uv, iw; unsigned short d; short x, y; } g[6][6];
    const float is = 1.0f / ns, it = 1.0f / nt;
    for (int j = 0; j <= nt; j++)
    {
        const float t = j * it, t1 = 1.0f - t;
        // bordas esquerda e direita ja multiplicadas pela profundidade; ao longo da linha tudo e linear
        const float dl = dq[0] * t1, dl2 = dq[2] * t, dr = dq[1] * t1, dr2 = dq[3] * t;
        float d = dl + dl2, x = dl * px[0] + dl2 * px[2], y = dl * py[0] + dl2 * py[2];
        const float dd = (dr + dr2 - d) * is, dx = (dr * px[1] + dr2 * px[3] - x) * is, dy = (dr * py[1] + dr2 * py[3] - y) * is;
        const int ul = (us[0] * (nt - j) + us[2] * j) * ns, ur = (us[1] * (nt - j) + us[3] * j) * ns, vl = (vs[0] * (nt - j) + vs[2] * j) * ns, vr = (vs[1] * (nt - j) + vs[3] * j) * ns;
        const int den = ns * nt * ns, hd = den >> 1;
        for (int i = 0; i <= ns; i++)
        {
            const float r = 1.0f / d;
            GP &q = g[j][i];
            q.x = (short)((int)(x * r + 4096.5f) - 4096); q.y = (short)((int)(y * r + 4096.5f) - 4096);
            q.d = (unsigned short)(int)d; q.iw = (uint32_t)(int)(16777216.0f * r);
            q.xy = ((uint32_t)(uint16_t)q.x << 16) | (uint16_t)q.y;
            const int u = (ul * (ns - i) + ur * i + hd) / den, v = (vl * (ns - i) + vr * i + hd) / den;
            q.uv = ((uint32_t)u << 24) | ((uint32_t)v << 16);
            d += dd; x += dx; y += dy;
        }
    }
    d2w_ready();
    track_ovl_switch(s_d2gpuOvl);
    if (s_rspOfx != ofx || s_rspOfy != ofy)
    { s_rspOfx = ofx; s_rspOfy = ofy; rspq_write(s_d2gpuOvl, D2G_CMD_SET_OFFSET, 0, ((uint32_t)(int16_t)ofx << 16) | ((uint32_t)(int16_t)ofy & 0xFFFF)); }
    const uint32_t col = ((uint32_t)s_shadeLut[p->r0] << 16) | ((uint32_t)s_shadeLut[p->g0] << 8) | s_shadeLut[p->b0], key = d2_pal_key(p->clut), tp = p->tpage;
    for (int j = 0; j < nt; j++) for (int i = 0; i < ns; i++)
    {
        const GP &a = g[j][i], &b = g[j][i + 1], &c = g[j + 1][i], &e = g[j + 1][i + 1];
        int x0 = a.x, x1 = x0, y0 = a.y, y1 = y0; D2_MM(x0, x1, b.x); D2_MM(x0, x1, c.x); D2_MM(x0, x1, e.x); D2_MM(y0, y1, b.y); D2_MM(y0, y1, c.y); D2_MM(y0, y1, e.y);
        if (((x1 + ofx) << 2) < s_ctxCx0 || ((x0 + ofx) << 2) >= s_ctxCx1 || ((y1 + ofy) << 2) < s_ctxCy0 || ((y0 + ofy) << 2) >= s_ctxCy1) continue;
        int u0 = a.uv >> 24, u1 = u0, v0 = (a.uv >> 16) & 255, v1 = v0;
        D2_MM(u0, u1, (int)(b.uv >> 24)); D2_MM(u0, u1, (int)(c.uv >> 24)); D2_MM(u0, u1, (int)(e.uv >> 24));
        D2_MM(v0, v1, (int)((b.uv >> 16) & 255)); D2_MM(v0, v1, (int)((c.uv >> 16) & 255)); D2_MM(v0, v1, (int)((e.uv >> 16) & 255));
        const int uw = u1 - u0 + 1, vh = v1 - v0 + 1;
        if (uw > 64 || vh > 64) continue;
        rspq_write(s_d2gpuOvl, D2G_CMD_GROUNDW, col, a.xy, a.uv | key, b.xy, b.uv | tp, c.xy, c.uv | (uint32_t)((u0 << 8) | v0), e.xy, e.uv | (uint32_t)((uw << 8) | vh),
                   a.iw, b.iw, c.iw, e.iw, ((uint32_t)a.d << 16) | b.d, ((uint32_t)c.d << 16) | e.d);
        s_triCount += 2; s_texTriCount += 2;
    }
    d2w_done(true);
    d2_drawn();
    return true;
}
#endif
static bool draw_ground_perspective(const POLY_FT4 *p, const unsigned short *depth, int ofx, int ofy, bool q)
{
    if (s_texFormat != TF_4_BIT)
        return false;

    const short x[] = {p->x0, p->x1, p->x2, p->x3};
    const short y[] = {p->y0, p->y1, p->y2, p->y3};
    const unsigned char u[] = {p->u0, p->u1, p->u2, p->u3};
    const unsigned char v[] = {p->v0, p->v1, p->v2, p->v3};
    int umin = u[0], umax = u[0], vmin = v[0], vmax = v[0];
    for (int i = 1; i < 4; ++i) {
        if (u[i] < umin) umin = u[i];
        if (u[i] > umax) umax = u[i];
        if (v[i] < vmin) vmin = v[i];
        if (v[i] > vmax) vmax = v[i];
    }
    int X4[4], Y4[4];                 // posicoes em 1/4 de pixel (s13.2), como o rdpq espera
    if (__builtin_expect(s_ctxSx16 == 65536 && s_ctxSy16 == 65536, 1))
    {   // escala 1 (o caso normal): conta inteira exata, sem float (floor((x+ofx)*4) == (x+ofx)<<2)
        int l, r, t, b;
        if (q) { for (int i = 0; i < 4; ++i) { X4[i] = x[i] + (ofx << 2); Y4[i] = y[i] + (ofy << 2); } }   // D2_SUBPIXEL: x,y ja em 1/4 de pixel
        else for (int i = 0; i < 4; ++i) { X4[i] = (x[i] + ofx) << 2; Y4[i] = (y[i] + ofy) << 2; }
        l = r = X4[0]; t = b = Y4[0];
        for (int i = 1; i < 4; ++i) {
            if (X4[i] < l) l = X4[i]; if (X4[i] > r) r = X4[i];
            if (Y4[i] < t) t = Y4[i]; if (Y4[i] > b) b = Y4[i];
        }
        if (r < s_ctxCx0 || l >= s_ctxCx1 || b < s_ctxCy0 || t >= s_ctxCy1)
            return true;
    }
    else
    {
        const float sx = s_ctxSx16 * (1.0f / 65536), sy = s_ctxSy16 * (1.0f / 65536);
        const float qs = q ? 0.25f : 1.0f;   // D2_SUBPIXEL: x,y em 1/4 de pixel
        float left = (x[0] * qs + ofx) * sx, right = left;
        float top = (y[0] * qs + ofy) * sy, bottom = top;
        for (int i = 1; i < 4; ++i) {
            const float px = (x[i] * qs + ofx) * sx, py = (y[i] * qs + ofy) * sy;
            if (px < left) left = px;
            if (px > right) right = px;
            if (py < top) top = py;
            if (py > bottom) bottom = py;
        }
        if (right * 4 < s_ctxCx0 || left * 4 >= s_ctxCx1 ||
            bottom * 4 < s_ctxCy0 || top * 4 >= s_ctxCy1)
            return true;
        for (int i = 0; i < 4; ++i) { X4[i] = fl4((x[i] * qs + ofx) * sx); Y4[i] = fl4((y[i] * qs + ofy) * sy); }
    }

    const int width = umax - umin + 1, height = vmax - vmin + 1;
#ifdef D2_ZBUFFER
    if (width > 64 || height > 64) return s_zmodeCur && ground_split_z(p, depth, ofx, ofy);
#else
    if (width > 64 || height > 64) return false;
#endif
#ifndef D2_ZBUF_CPU
    if (__builtin_expect(!q && s_d2gpuOvl && s_ctxSx16 == 65536 && s_ctxSy16 == 65536, 1))
    {   // o RSP liga a perspectiva, escolhe janela e paleta e monta os dois triangulos (D2G_Cmd_GroundW)
        d2w_ready();
        track_ovl_switch(s_d2gpuOvl);
        if (s_rspOfx != ofx || s_rspOfy != ofy)
        {
            s_rspOfx = ofx; s_rspOfy = ofy;
            rspq_write(s_d2gpuOvl, D2G_CMD_SET_OFFSET, 0, ((uint32_t)(int16_t)ofx << 16) | ((uint32_t)(int16_t)ofy & 0xFFFF));
        }
        uint32_t iw[4];
        for (int i = 0; i < 4; ++i) { const unsigned d = depth[i] ? depth[i] : 1u; iw[i] = D2_IWONE / d; }
        const uint32_t col = ((uint32_t)s_shadeLut[p->r0] << 16) | ((uint32_t)s_shadeLut[p->g0] << 8) | s_shadeLut[p->b0];
        const uint32_t *pw = (const uint32_t *)&p->r0;
        rspq_write(s_d2gpuOvl, D2G_CMD_GROUNDW, col, pw[1], (pw[2] & 0xFFFF0000u) | d2_pal_key(p->clut), pw[3], pw[4], pw[5], (pw[6] & 0xFFFF0000u) | (uint32_t)((umin << 8) | vmin),
                   pw[7], (pw[8] & 0xFFFF0000u) | (uint32_t)((width << 8) | height), iw[0], iw[1], iw[2], iw[3],
                   ((uint32_t)depth[0] << 16) | depth[1], ((uint32_t)depth[2] << 16) | depth[3]);
        d2w_done(true);
        d2_drawn();
        s_triCount += 2;
        s_texTriCount += 2;
        return true;
    }
#endif
    if (!upload_region(p->tpage, p->clut, umin, vmin, width, height, 1))
        return false;

    if (!s_perspOn) { d2_set_persp(true); s_perspOn = true; }   // fica ligado entre quads de chao seguidos
    __rdpq_autosync_use(AUTOSYNC_PIPE | AUTOSYNC_TILE(0) | AUTOSYNC_TMEM(0));
    // triangulos com perspectiva montados direto (sem floorf/divisao por triangulo de rdpq_triangle): mesmos dados que
    // rdpq_triangle_rsp enviaria (x,y s13.2; cor; s,t s10.5; w e 1/w em s16.16), 4 vertices computados uma vez para os 2 triangulos
    const uint32_t rgbaG = ((uint32_t)s_shadeLut[p->r0] << 24) | ((uint32_t)s_shadeLut[p->g0] << 16) | ((uint32_t)s_shadeLut[p->b0] << 8) | 255u;
    #ifdef D2_ZBUF_CPU
    struct GV { int16_t x, y; int16_t s, t; int32_t w, iw; uint32_t z; } gv[4];
#define D2_GVZ(g) (g).z
#else
    struct GV { int16_t x, y; int16_t s, t; int32_t w, iw; } gv[4];
#define D2_GVZ(g) 0
#endif
    for (int i = 0; i < 4; ++i) {
        gv[i].x = (int16_t)X4[i];
        gv[i].y = (int16_t)Y4[i];
        gv[i].s = (int16_t)((u[i] - s_upOu) * 32);
        gv[i].t = (int16_t)((v[i] - s_upOv) * 32);
        const unsigned d = depth[i] ? depth[i] : 1u;
        gv[i].w = d >= 32768u ? 0x7FFFFFFF : (int32_t)(d << 16);
        gv[i].iw = (int32_t)(65536u / d);
#ifdef D2_ZBUF_CPU
        gv[i].z = s_zCur ? d2_zfromiw((uint32_t)gv[i].iw) << 16 : 0;
#endif
    }
    static const unsigned char tri[2][3] = { { 0, 1, 2 }, { 1, 3, 2 } };
    for (int k = 0; k < 2; ++k)
    {
        for (int m = 0; m < 3; ++m)
        {
            const GV &g = gv[tri[k][m]];
            rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 32 * m, ((uint32_t)(uint16_t)g.x << 16) | (uint16_t)g.y, D2_GVZ(g), rgbaG,
                       ((uint32_t)(uint16_t)g.s << 16) | (uint16_t)g.t, (uint32_t)g.w, (uint32_t)g.iw);
        }
#ifdef D2_ZBUF_CPU
        rdpq_write(20, RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE, 0xC000 | ((RDPQ_CMD_TRI | (s_zCur ? 7 : 6)) << 8));
#else
        rdpq_write(20, RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE, 0xC000 | ((RDPQ_CMD_TRI | 6) << 8));
#endif
        d2_drawn();
    }
    s_triCount += 2;
    s_texTriCount += 2;
    return true;
}

static __attribute__((noinline, cold)) int d2_ft4_cpu(POLY_FT4 *p)
{
    const int ofx = activeDrawEnv.ofs[0] - activeDispEnv.disp.x;
    const int ofy = activeDrawEnv.ofs[1] - D2_DISPY;
    s_ft4Cpu++;
    const short *xy[4] = { &p->x0, &p->x1, &p->x2, &p->x3 };
    const unsigned char *uv[4] = { &p->u0, &p->u1, &p->u2, &p->u3 };
    const uint32_t col = calc_vertex_color(p->r0, p->g0, p->b0, BM_NONE, true);
    PV q[4];
    if (__builtin_expect(s_ctxSx16 == 65536 && s_ctxSy16 == 65536, 1))
    {
        for (int i = 0; i < 4; i++)
        {
            q[i].X4 = (xy[i][0] + ofx) << 2;
            q[i].Y4 = (xy[i][1] + ofy) << 2;
            q[i].rgba = col; q[i].s32 = uv[i][0] << 5; q[i].t32 = uv[i][1] << 5;
        }
    }
    else
    {
        for (int i = 0; i < 4; i++)
        {
            q[i].X4 = ((xy[i][0] + ofx) * s_ctxSx16) >> 14;
            q[i].Y4 = ((xy[i][1] + ofy) * s_ctxSy16) >> 14;
            q[i].rgba = col; q[i].s32 = uv[i][0] << 5; q[i].t32 = uv[i][1] << 5;
        }
    }
    tri_core(&q[0], &q[1], &q[2], p->tpage, p->clut);
    tri_core(&q[1], &q[3], &q[2], p->tpage, p->clut);
    return 9;
}
static int d2_native_ft4_inner(POLY_FT4 *p, const unsigned short *depth, bool q = false)
{
    if (!activeDrawEnv.dfe || !s_scene) return 9;
    if (!ensure_slots()) return 9;
    check_clip_fast();
    activeDrawEnv.tpage = p->tpage;
    s_texFormat = (TexFormat)((p->tpage >> 7) & 3);
#ifdef D2_ZBUF_CPU
    begin_batch(s_texFormat != TF_32_BIT_RGBA, BM_NONE, depth != nullptr && s_texFormat == TF_4_BIT);
#else
    begin_batch(s_texFormat != TF_32_BIT_RGBA, BM_NONE);
#endif
    const int ofx = activeDrawEnv.ofs[0] - activeDispEnv.disp.x;
    const int ofy = activeDrawEnv.ofs[1] - D2_DISPY;

    s_ft4Total++;
    if (depth && draw_ground_perspective(p, depth, ofx, ofy, q)) return 9;
#ifdef D2_ZBUF_CPU
    if (s_zCur) begin_batch(s_texFormat != TF_32_BIT_RGBA, BM_NONE, false);   // nao coube no caminho com Z: volta ao modo sem Z
#endif
    POLY_FT4 pint;
    if (__builtin_expect(q, 0))
    {   // D2_SUBPIXEL: quad que nao seguiu pelo caminho com perspectiva volta para coordenadas inteiras do PS1
        pint = *p;
        pint.x0 = (p->x0 + 2) >> 2; pint.y0 = (p->y0 + 2) >> 2; pint.x1 = (p->x1 + 2) >> 2; pint.y1 = (p->y1 + 2) >> 2;
        pint.x2 = (p->x2 + 2) >> 2; pint.y2 = (p->y2 + 2) >> 2; pint.x3 = (p->x3 + 2) >> 2; pint.y3 = (p->y3 + 2) >> 2;
        p = &pint;
    }
    if (__builtin_expect(s_perspOn, 0)) persp_off();     // quad de chao que nao coube na janela: segue pelo caminho sem perspectiva
    {
        const short xs[4] = { p->x0, p->x1, p->x2, p->x3 }, ys[4] = { p->y0, p->y1, p->y2, p->y3 };
        const unsigned char us[4] = { p->u0, p->u1, p->u2, p->u3 }, vs[4] = { p->v0, p->v1, p->v2, p->v3 };
        const uint32_t col = ((uint32_t)s_shadeLut[p->r0] << 16) | ((uint32_t)s_shadeLut[p->g0] << 8) | s_shadeLut[p->b0];
        if (rsp_ft4(xs, ys, us, vs, p->tpage, p->clut, col, ofx, ofy)) { s_ft4Rsp++; return 9; }
    }
    return d2_ft4_cpu(p);
}
int d2_native_ft4(POLY_FT4 *p)
{
    return d2_native_ft4_inner(p, nullptr);
}
int d2_native_rect(P_TAG *tag)
{
    const int code = tag->code, kind = code & 0xFD;
    const bool tex = kind == 0x64 || kind == 0x74 || kind == 0x7C;
    
    int w, h, len;
    if (kind == 0x60) { TILE *p = (TILE *)tag; w = p->w; h = p->h; len = 3; }
    else if (kind == 0x64) { SPRT *p = (SPRT *)tag; w = p->w; h = p->h; len = 4; }
    else if (kind == 0x68) { w = h = 1; len = 2; }
    else if (kind == 0x70 || kind == 0x74) { w = h = 8; len = kind == 0x74 ? 3 : 2; }
    else if (kind == 0x78 || kind == 0x7C) { w = h = 16; len = kind == 0x7C ? 3 : 2; }
    else return 0;
    if (!activeDrawEnv.dfe || !s_scene || w <= 0 || h <= 0) return len;
    if (!ensure_slots()) return len;
    check_clip_fast();
    BlendMode bm = fe_semi((code & 2) ? (BlendMode)(((activeDrawEnv.tpage >> 5) & 3) + 1) : BM_NONE, tex);
    if (tex) s_texFormat = (TexFormat)((activeDrawEnv.tpage >> 7) & 3);
#ifndef D2_ZBUF_CPU
    if (tex && bm != BM_NONE) bm = stp_blend(bm, ((SPRT *)tag)->clut);
#endif
    begin_batch(tex && s_texFormat != TF_32_BIT_RGBA, bm);
    const bool mix = s_addCI; s_addCI = false;
    TILE *base = (TILE *)tag;
    const int ofx = activeDrawEnv.ofs[0] - activeDispEnv.disp.x, ofy = activeDrawEnv.ofs[1] - D2_DISPY;
    int x[4] = { base->x0, base->x0 + w, base->x0, base->x0 + w };
    int y[4] = { base->y0, base->y0, base->y0 + h, base->y0 + h };
    int u0 = 0, v0 = 0, clut = 0;
    if (tex) { SPRT *s = (SPRT *)tag; u0 = s->u0; v0 = s->v0; clut = s->clut; }
    const uint32_t col = (code & 1) ? calc_vertex_color(128, 128, 128, bm, tex) : calc_vertex_color(base->r0, base->g0, base->b0, bm, tex);
    if (tex && s_texFormat == TF_4_BIT && (bm == BM_NONE || bm == BM_AVERAGE) && u0 + w <= 255 && v0 + h <= 255)
    {   // sprite de 4 bits (texto, painel) pelo RSP
        const short xs[4] = { (short)x[0], (short)x[1], (short)x[2], (short)x[3] }, ys[4] = { (short)y[0], (short)y[1], (short)y[2], (short)y[3] };
        const unsigned char us[4] = { (unsigned char)u0, (unsigned char)(u0 + w), (unsigned char)u0, (unsigned char)(u0 + w) };
        const unsigned char vs[4] = { (unsigned char)v0, (unsigned char)v0, (unsigned char)(v0 + h), (unsigned char)(v0 + h) };
        // 1 para 1: amostra o centro do texel. Sem o meio texel, o arredondamento da inclinacao repetia ou pulava colunas das letras
        if (s_d2gpuOvl) { track_ovl_switch(s_d2gpuOvl); rspq_write(s_d2gpuOvl, D2G_CMD_SET_BIAS, 0, 0x00100010u); }
        const bool done = rsp_ft4(xs, ys, us, vs, activeDrawEnv.tpage, clut, col >> 8, ofx, ofy);
        if (s_d2gpuOvl) { track_ovl_switch(s_d2gpuOvl); rspq_write(s_d2gpuOvl, D2G_CMD_SET_BIAS, 0, 0u); }
        if (done) return len;
    }
    (void)mix;
    PV q[4];
    for (int i = 0; i < 4; i++)
    {
        q[i].X4 = ((x[i] + ofx) * s_ctxSx16) >> 14; q[i].Y4 = ((y[i] + ofy) * s_ctxSy16) >> 14;
        q[i].rgba = col; q[i].s32 = ((u0 + ((i & 1) ? w : 0)) << 5) + 16; q[i].t32 = ((v0 + ((i & 2) ? h : 0)) << 5) + 16;
    }
    s_noSizeLimit = true;
    tri_core(&q[0], &q[1], &q[2], activeDrawEnv.tpage, clut);
    tri_core(&q[1], &q[3], &q[2], activeDrawEnv.tpage, clut);
    s_noSizeLimit = false;
    return len;
}
static void d2_line_segment(short ax, short ay, short bx, short by, uint32_t ca, uint32_t cb, BlendMode bm)
{
    if (ax > bx || (ax == bx && ay > by)) { short t=ax; ax=bx; bx=t; t=ay; ay=by; by=t; uint32_t c=ca; ca=cb; cb=c; }
    const int ox=activeDrawEnv.ofs[0]-activeDispEnv.disp.x, oy=activeDrawEnv.ofs[1]-D2_DISPY;
    int x[4]={ax,bx,bx,ax}, y[4]={ay,by,by,ay};
    if (bx-ax > (by>ay ? by-ay : ay-by)) { x[1]++; x[2]++; y[2]++; y[3]++; }
    else { y[1]++; y[2]++; x[2]++; x[3]++; }
    PV q[4];
    for(int i=0;i<4;i++){ q[i].X4=((x[i]+ox)*s_ctxSx16)>>14; q[i].Y4=((y[i]+oy)*s_ctxSy16)>>14; q[i].rgba=(i==0||i==3)?ca:cb; q[i].s32=q[i].t32=0; }
    begin_batch(false,bm);
    s_noSizeLimit = true;
    tri_core(&q[0],&q[1],&q[3],0,0);
    tri_core(&q[1],&q[2],&q[3],0,0);
    s_noSizeLimit = false;
}
int d2_native_line(P_TAG *tag)
{
    const int type=tag->code&0xF0, sub=tag->code&0x0C;
    if (type!=0x40 && type!=0x50) return 0;
    /* G3/G4 nao eram desenhadas pelo PsyCross; preserve o consumo do pacote sem voltar ao fallback. */
    if(type==0x50 && sub!=0) return sub==8 ? 7 : sub==12 ? 9 : 0;
    const int len=type==0x50?4:(sub==0?3:sub==8?5:6);
    if (!activeDrawEnv.dfe || !s_scene || !ensure_slots()) return len;
    check_clip_fast();
    const BlendMode bm=(tag->code&2)?(BlendMode)(((activeDrawEnv.tpage>>5)&3)+1):BM_NONE;
    if(type==0x50){
        LINE_G2 *p=(LINE_G2*)tag;
        uint8_t cr[2] = { p->r0, p->r1 }, cg[2] = { p->g0, p->g1 }, cb[2] = { p->b0, p->b1 };
        uint32_t rgba[2];
        calc_primitive_colors(rgba, 2, cr, cg, cb, bm, false);
        d2_line_segment(p->x0,p->y0,p->x1,p->y1,rgba[0],rgba[1],bm);
    }
    else if(sub==0){ LINE_F2 *p=(LINE_F2*)tag; uint32_t c=calc_vertex_color(p->r0,p->g0,p->b0,bm,false); d2_line_segment(p->x0,p->y0,p->x1,p->y1,c,c,bm); }
    else if(sub==8){ LINE_F3 *p=(LINE_F3*)tag; uint32_t c=calc_vertex_color(p->r0,p->g0,p->b0,bm,false); d2_line_segment(p->x0,p->y0,p->x1,p->y1,c,c,bm); d2_line_segment(p->x1,p->y1,p->x2,p->y2,c,c,bm); }
    else { LINE_F4 *p=(LINE_F4*)tag; uint32_t c=calc_vertex_color(p->r0,p->g0,p->b0,bm,false); d2_line_segment(p->x0,p->y0,p->x1,p->y1,c,c,bm); d2_line_segment(p->x1,p->y1,p->x2,p->y2,c,c,bm); d2_line_segment(p->x2,p->y2,p->x3,p->y3,c,c,bm); }
    return len;
}
int d2_native_drawenv(P_TAG *tag)
{
    const unsigned int *words=(const unsigned int *)&tag->pad0;
    int done=0;
    for(int i=0;i<tag->len;i++) {
        const unsigned int code=PSX_LEW(words[i]);
        switch((code>>24)&15) {
        case 1: activeDrawEnv.tpage=code&0x1ff; activeDrawEnv.dtd=(code>>9)&1; activeDrawEnv.dfe=(code>>10)&1; break;
        case 2: activeDrawEnv.tw.w=code&31; activeDrawEnv.tw.h=(code>>5)&31; activeDrawEnv.tw.x=(code>>10)&31; activeDrawEnv.tw.y=(code>>15)&31; break;
        case 3: s_envDirty=true; activeDrawEnv.clip.x=code&1023; activeDrawEnv.clip.y=(code>>10)&1023; break;
        case 4: s_envDirty=true; activeDrawEnv.clip.w=(code&1023)-activeDrawEnv.clip.x; activeDrawEnv.clip.h=((code>>10)&1023)-activeDrawEnv.clip.y; break;
        case 5: s_envDirty=true; activeDrawEnv.ofs[0]=code&2047; activeDrawEnv.ofs[1]=(code>>11)&2047; break;
        case 6: break; /* mask bit ainda nao e suportado pelo renderer atual */
        case 0: return done;
        default: break;
        }
        done++;
    }
    return done;
}
int d2_native_psyx(P_TAG *tag)
{
    /* Pacotes B1/B2 sao extensoes do port para PC, nao comandos do GPU do PS1. */
    const int sub=tag->code&15;
    if(sub==1) return 2;
    if(sub==2) return 2; /* marcador textual de debug */
    return 0;
}
int d2_native_vram_packet(P_TAG *tag)
{
    const int type=tag->code&0xF0;
    if(type==0 && (tag->code&15)==0) return 3;
    
    if(type==0xA0) {
        DR_LOAD *p=(DR_LOAD*)tag;
        RECT16 r; *(unsigned int*)&r.x=*(unsigned int*)&p->code[1]; *(unsigned int*)&r.w=*(unsigned int*)&p->code[2];
        GR_CopyVRAM((unsigned short*)p->p,0,0,r.w,r.h,r.x,r.y);
        return getlen(tag);
    }
    if(type==0 && (tag->code&15)==1) {
        DR_MOVE *p=(DR_MOVE*)tag;
        RECT16 r; *(unsigned int*)&r.x=*(unsigned int*)&p->code[2]; *(unsigned int*)&r.w=*(unsigned int*)&p->code[4];
        GR_CopyVRAM(NULL,r.x,r.y,r.w,r.h,p->code[3]&0xffff,(p->code[3]>>16)&0xffff);
        return 5;
    }
    return 0;
}
extern "C" int d2_native_dispatch(P_TAG *tag);
static inline bool d2_gt3_fast(POLY_GT3 *p);
static bool s_gt3Skip;
// pacote de triangulo de carro com perspectiva (0xB6): mesmo preambulo do caminho rapido do GT3 (0x34)
#ifdef D2_ZBUFFER
static __attribute__((noinline)) bool d2w_gt3z(const D2CarGT3 *q);
#endif
static __attribute__((noinline)) int d2_car_persp_draw(D2CarGT3 *q)
{
#ifdef D2_ZBUFFER
    if (d2w_gt3z(q)) return D2_GROUND_WORDS;
    { POLY_GT3 *g = &q->prim; g->code = 0x34; d2_native_dispatch((P_TAG *)g); return D2_GROUND_WORDS; }
#endif
    POLY_GT3 *p = &q->prim;
    const int tpage = p->tpage;
    activeDrawEnv.tpage = tpage;
    if (__builtin_expect(activeDrawEnv.dfe && s_scene && ensure_slots(), 1))
    {
        check_clip_fast();
        s_texFormat = (TexFormat)((tpage >> 7) & 3);
#ifdef D2_ZBUF_CPU
        begin_batch(s_texFormat != TF_32_BIT_RGBA, BM_NONE, s_texFormat == TF_4_BIT);
#else
        begin_batch(s_texFormat != TF_32_BIT_RGBA, BM_NONE);
#endif
        s_dCnt++;
        const int ofx = activeDrawEnv.ofs[0] - activeDispEnv.disp.x, ofy = activeDrawEnv.ofs[1] - D2_DISPY;
        if (s_texFormat != TF_32_BIT_RGBA && rsp_gt3p(q, ofx, ofy)) { s_nCarQ++; return D2_GROUND_WORDS; }
    }
    // sem caminho com perspectiva (textura que nao e de 4 bits, janela grande, etc.): volta para os inteiros do PS1
    p->x0 >>= 2; p->y0 >>= 2; p->x1 >>= 2; p->y1 >>= 2; p->x2 >>= 2; p->y2 >>= 2;
    p->code = 0x34;
    persp_off();
    d2_native_dispatch((P_TAG *)p);
    return D2_GROUND_WORDS;
}
static __attribute__((noinline)) void persp_off(void)
{ d2_set_persp(false); s_perspOn = false; s_batchKey = -1; }
// D2-B5: DR_TPAGE (0xA6) e DR_ENV (0xA4) com campos proprios (SetDrawEnv/setDrawTPage em PsyCross): mesma mudanca de estado de d2_native_drawenv, sem decodificar palavras GP0
static int d2_native_drawenv_own(P_TAG *tag)
{
    const unsigned char *b = (const unsigned char *)tag;
    const int isEnv = b[11] == 0xA4;
    if (isEnv)
    {
        const short *s = (const short *)(b + 12);
        s_envDirty = true;
        activeDrawEnv.clip.x = s[0]; activeDrawEnv.clip.y = s[1];
        activeDrawEnv.clip.w = s[2] - activeDrawEnv.clip.x; activeDrawEnv.clip.h = s[3] - activeDrawEnv.clip.y;
        activeDrawEnv.ofs[0] = s[4]; activeDrawEnv.ofs[1] = s[5];
        activeDrawEnv.tw.w = b[24]; activeDrawEnv.tw.h = b[25]; activeDrawEnv.tw.x = b[26]; activeDrawEnv.tw.y = b[27];
    }
    activeDrawEnv.tpage = *(const unsigned short *)(b + 8);
    activeDrawEnv.dtd = b[10] & 1; activeDrawEnv.dfe = (b[10] >> 1) & 1;
    return isEnv ? 5 : 1;
}
// D2-B8: DR_AREA (0xA1), DR_MODE (0xA2), DR_MOVE (0xA3), DR_LOAD (0xA5) com campos proprios, sem palavras de comando GP0
static int d2_native_dr_own(P_TAG *tag)
{
    const unsigned char *b = (const unsigned char *)tag;
    const unsigned short *h = (const unsigned short *)b;
    switch (b[11])
    {
    case 0xA1:   // area: x0 @8, x1 baixo @10, y0|x1alto<<10 @12, y1 @14
    {
        const int x0 = h[4] & 0x3FF, x1 = b[10] | (((h[6] >> 10) & 3) << 8), y0 = h[6] & 0x3FF, y1 = h[7] & 0x3FF;
        s_envDirty = true;
        activeDrawEnv.clip.x = x0; activeDrawEnv.clip.y = y0; activeDrawEnv.clip.w = x1 - x0; activeDrawEnv.clip.h = y1 - y0;
        return 2;
    }
    case 0xA2:   // modo: tpage @8, flags @10 (bit0 dtd, bit1 dfe, bit2 sem janela de textura), janela w,h,x,y @12..15
        activeDrawEnv.tpage = h[4] & 0x1FF; activeDrawEnv.dtd = b[10] & 1; activeDrawEnv.dfe = (b[10] >> 1) & 1;
        if (!(b[10] & 4)) { activeDrawEnv.tw.w = b[12]; activeDrawEnv.tw.h = b[13]; activeDrawEnv.tw.x = b[14]; activeDrawEnv.tw.y = b[15]; }
        return 2;
    case 0xA3:   // copia VRAM->VRAM: origem x,y,w,h @12..18, destino x,y @20,22
        GR_CopyVRAM(NULL, (short)h[6], (short)h[7], (short)h[8], (short)h[9], (short)h[10], (short)h[11]);
        return 5;
    default:     // 0xA5, carga: retangulo x,y,w,h @12..18 e dados a partir de @20
    {
        const DR_LOAD *p = (const DR_LOAD *)tag;
        GR_CopyVRAM((unsigned short *)p->p, 0, 0, (short)h[8], (short)h[9], (short)h[6], (short)h[7]);
        return getlen(tag);
    }
    }
}
// Pacote de 4 bits opaco no caso comum: limites de XY e UV direto das palavras do pacote e um unico comando para o RSP
static inline __attribute__((always_inline)) bool d2w_state_ok(int tpage)
{
    if (__builtin_expect((tpage & 0x180) | s_envDirty | s_perspOn | (s_ctxSx16 ^ 65536) | (s_ctxSy16 ^ 65536) | !activeDrawEnv.dfe | !s_scene | !s_d2gpuOvl | !s_slots | d2_fe_safe, 0)) return false;
    activeDrawEnv.tpage = tpage; s_texFormat = TF_4_BIT;
    if (__builtin_expect(s_batchKey != 8, 0)) begin_batch(true, BM_NONE);
    return true;
}
static inline __attribute__((always_inline)) bool d2w_poly(const uint32_t *w, const bool quad, const bool semi = false, const uint32_t scol = 0, const int salpha = 255)
{   // devolve false se o poligono precisa do caminho geral (coordenada fora do alcance do RSP ou UV maior que a janela)
    const int st = quad ? 2 : 3;           // palavras entre vertices: FT4 (cor, xy, uv, xy, uv...) e GT3 (cor, xy, uv, cor, xy, uv...)
    const uint32_t a0 = w[1], a1 = w[1 + st], a2 = w[1 + 2 * st], a3 = quad ? w[7] : a2;
    const uint32_t t0 = w[2], t1 = w[2 + st], t2 = w[2 + 2 * st], t3 = quad ? w[8] : t2;
    int x0 = (int32_t)a0 >> 16, x1 = x0, y0 = (int16_t)a0, y1 = y0;
    D2_MM(x0, x1, (int32_t)a1 >> 16); D2_MM(x0, x1, (int32_t)a2 >> 16); D2_MM(y0, y1, (int16_t)a1); D2_MM(y0, y1, (int16_t)a2);
    if (quad) { D2_MM(x0, x1, (int32_t)a3 >> 16); D2_MM(y0, y1, (int16_t)a3); }
    const int ofx = activeDrawEnv.ofs[0] - activeDispEnv.disp.x, ofy = activeDrawEnv.ofs[1] - D2_DISPY;
    const int sx0 = (x0 + ofx) << 2, sx1 = (x1 + ofx) << 2, sy0 = (y0 + ofy) << 2, sy1 = (y1 + ofy) << 2;
    if (sx1 < s_ctxCx0 || sx0 >= s_ctxCx1 || sy1 < s_ctxCy0 || sy0 >= s_ctxCy1) return true;
    if (sx0 < -4096 || sx1 > 4095 || sy0 < -4096 || sy1 > 4095) return false;
    int u0 = t0 >> 24, u1 = u0, v0 = (t0 >> 16) & 255, v1 = v0;
    D2_MM(u0, u1, (int)(t1 >> 24)); D2_MM(u0, u1, (int)(t2 >> 24)); D2_MM(v0, v1, (int)((t1 >> 16) & 255)); D2_MM(v0, v1, (int)((t2 >> 16) & 255));
    if (quad) { D2_MM(u0, u1, (int)(t3 >> 24)); D2_MM(v0, v1, (int)((t3 >> 16) & 255)); }
    const int uw = u1 > u0 ? u1 - u0 : 1, vh = v1 > v0 ? v1 - v0 : 1;
    int step = 0;
    if (__builtin_expect(uw > 64 || vh > 64, 0))
    {
#ifdef D2_ZBUFFER
        if (s_zmodeCur) return false;
#endif
        if (!quad) return false;
        const uint32_t q0 = t0 >> 16, q1 = t1 >> 16, q2 = t2 >> 16, q3 = t3 >> 16;      // (u << 8) | v de cada vertice
        int es, et;
        if (!(((q0 ^ q2) | (q1 ^ q3)) & 0xFF00) && !(((q0 ^ q1) | (q2 ^ q3)) & 0xFF)) { es = uw; et = vh; }
        else if (!(((q0 ^ q1) | (q2 ^ q3)) & 0xFF00) && !(((q0 ^ q2) | (q1 ^ q3)) & 0xFF)) { es = vh; et = uw; }
        else return false;
        static const unsigned short st[5] = { 32767, 16383, 10922, 8191, 6553 };
        step = (st[es > 186 ? (es > 248 ? 4 : 3) : es > 124 ? 2 : es > 62 ? 1 : 0] << 16) | st[et > 186 ? (et > 248 ? 4 : 3) : et > 124 ? 2 : et > 62 ? 1 : 0];
    }
    d2w_ready();
    track_ovl_switch(s_d2gpuOvl);
    if (s_rspOfx != ofx || s_rspOfy != ofy)
    { s_rspOfx = ofx; s_rspOfy = ofy; rspq_write(s_d2gpuOvl, D2G_CMD_SET_OFFSET, 0, ((uint32_t)(int16_t)ofx << 16) | ((uint32_t)(int16_t)ofy & 0xFFFF)); }
#define D2_SHW(c) (((uint32_t)s_shadeLut[(c) >> 24] << 16) | ((uint32_t)s_shadeLut[((c) >> 16) & 255] << 8) | s_shadeLut[((c) >> 8) & 255])
    const uint32_t c0 = w[0], col = semi ? scol : D2_SHW(c0), uvc = (t0 & 0xFFFF0000u) | d2_pal_key(t0 & 0xFFFF), mn = (uint32_t)((u0 << 8) | v0);
    // peca do cenario (chao, calcadas, predios): bit 14 da pagina (D2_FAT, d2_ground.h). O RSP leva as bordas da direita e de baixo um pixel
    // para fora e fecha as frestas entre pecas vizinhas; transparente nao, porque a sobreposicao apareceria
    const uint32_t t1f = semi ? t1 & ~(uint32_t)D2_FAT : t1;
    if (quad)
    {
        if (s_rspAlpha != salpha) { s_rspAlpha = salpha; rspq_write(s_d2gpuOvl, D2G_CMD_SET_ALPHA, 0, (uint32_t)salpha); }
        if (__builtin_expect(step != 0, 0))
        {
#define D2_X8(a) (((a) & 0x1FFF0000u) << 3 | (((a) & 0x1FFFu) << 3))
#define D2_T8(t) ((((t) >> 24) << 19) | ((((t) >> 16) & 255) << 3))
            rspq_write(s_d2gpuOvl, D2G_CMD_SPLITW, col, ((uint32_t)(t1f & (31 | D2_FAT)) << 16) | (uvc & 0xFFFF), (uint32_t)step,
                       D2_X8(a0), D2_T8(t0), D2_X8(a1), D2_T8(t1), D2_X8(a2), D2_T8(t2), D2_X8(a3), D2_T8(t3), 0);
        }
        else rspq_write(s_d2gpuOvl, D2G_CMD_POLY_FT4W, col, a0, uvc, a1, t1f, a2, (t2 & 0xFFFF0000u) | mn, a3, (t3 & 0xFFFF0000u) | (uint32_t)((uw << 8) | vh));
        s_triCount += 2; s_texTriCount += 2;
    }
    else
    {
        const uint32_t c1 = w[3], c2 = w[6];
        rspq_write(s_d2gpuOvl, D2G_CMD_POLY_GT3W, col, a0, uvc, ((uint32_t)uw << 24) | D2_SHW(c1), a1, t1, ((uint32_t)vh << 24) | D2_SHW(c2), a2, (t2 & 0xFFFF0000u) | mn);
        s_triCount++; s_texTriCount++;
    }
    d2w_done(false);
    d2_drawn();
    return true;
}
static __attribute__((noinline)) bool d2w_ft4(const POLY_FT4 *p) { return d2w_state_ok(p->tpage) && d2w_poly((const uint32_t *)&p->r0, true); }
#ifndef D2_ZBUF_CPU
// Quad do chao com perspectiva: o pacote ja tem tudo o que o comando GROUNDW pede (mesmos limites de draw_ground_perspective)
static __attribute__((noinline)) bool d2w_ground(const D2GroundQuad *g)
{
    if (!d2w_state_ok(g->prim.tpage)) return false;
    const uint32_t *w = (const uint32_t *)&g->prim.r0;
    const uint32_t a0 = w[1], a1 = w[3], a2 = w[5], a3 = w[7], t0 = w[2], t1 = w[4], t2 = w[6], t3 = w[8];
    int x0 = (int32_t)a0 >> 16, x1 = x0, y0 = (int16_t)a0, y1 = y0;
    D2_MM(x0, x1, (int32_t)a1 >> 16); D2_MM(x0, x1, (int32_t)a2 >> 16); D2_MM(x0, x1, (int32_t)a3 >> 16);
    D2_MM(y0, y1, (int16_t)a1); D2_MM(y0, y1, (int16_t)a2); D2_MM(y0, y1, (int16_t)a3);
    const int ofx = activeDrawEnv.ofs[0] - activeDispEnv.disp.x, ofy = activeDrawEnv.ofs[1] - D2_DISPY;
    if (((x1 + ofx) << 2) < s_ctxCx0 || ((x0 + ofx) << 2) >= s_ctxCx1 || ((y1 + ofy) << 2) < s_ctxCy0 || ((y0 + ofy) << 2) >= s_ctxCy1) return true;
    int u0 = t0 >> 24, u1 = u0, v0 = (t0 >> 16) & 255, v1 = v0;
    D2_MM(u0, u1, (int)(t1 >> 24)); D2_MM(u0, u1, (int)(t2 >> 24)); D2_MM(u0, u1, (int)(t3 >> 24));
    D2_MM(v0, v1, (int)((t1 >> 16) & 255)); D2_MM(v0, v1, (int)((t2 >> 16) & 255)); D2_MM(v0, v1, (int)((t3 >> 16) & 255));
    const int uw = u1 - u0 + 1, vh = v1 - v0 + 1;
    if (uw > 64 || vh > 64) return false;
    d2w_ready();
    track_ovl_switch(s_d2gpuOvl);
    if (s_rspOfx != ofx || s_rspOfy != ofy)
    { s_rspOfx = ofx; s_rspOfy = ofy; rspq_write(s_d2gpuOvl, D2G_CMD_SET_OFFSET, 0, ((uint32_t)(int16_t)ofx << 16) | ((uint32_t)(int16_t)ofy & 0xFFFF)); }
    uint32_t iw[4]; unsigned pd = 0; uint32_t pi = 0;
    for (int i = 0; i < 4; ++i) { const unsigned d = g->depth[i] ? g->depth[i] : 1u; if (d != pd) { pd = d; pi = D2_IWONE / d; } iw[i] = pi; }
    const uint32_t c0 = w[0];
    rspq_write(s_d2gpuOvl, D2G_CMD_GROUNDW, D2_SHW(c0), a0, (t0 & 0xFFFF0000u) | d2_pal_key(t0 & 0xFFFF), a1, t1, a2, (t2 & 0xFFFF0000u) | (uint32_t)((u0 << 8) | v0),
               a3, (t3 & 0xFFFF0000u) | (uint32_t)((uw << 8) | vh), iw[0], iw[1], iw[2], iw[3],
               ((uint32_t)g->depth[0] << 16) | g->depth[1], ((uint32_t)g->depth[2] << 16) | g->depth[3]);
    d2w_done(true);
    d2_drawn();
    s_triCount += 2; s_texTriCount += 2;
    return true;
}
#endif
#ifdef D2_ZBUFFER
// triangulo de carro com perspectiva e Z (D2G_Cmd_PolyGT3Z)
static __attribute__((noinline)) bool d2w_gt3z(const D2CarGT3 *q)
{
    const uint32_t *w = (const uint32_t *)&q->prim.r0;
    if (!d2w_state_ok(q->prim.tpage)) return false;
    const uint32_t a0 = w[1], a1 = w[4], a2 = w[7], t0 = w[2], t1 = w[5], t2 = w[8];
    int x0 = (int32_t)a0 >> 16, x1 = x0, y0 = (int16_t)a0, y1 = y0;
    D2_MM(x0, x1, (int32_t)a1 >> 16); D2_MM(x0, x1, (int32_t)a2 >> 16); D2_MM(y0, y1, (int16_t)a1); D2_MM(y0, y1, (int16_t)a2);
    const int ofx = activeDrawEnv.ofs[0] - activeDispEnv.disp.x, ofy = activeDrawEnv.ofs[1] - D2_DISPY;
    const int sx0 = (x0 + ofx) << 2, sx1 = (x1 + ofx) << 2, sy0 = (y0 + ofy) << 2, sy1 = (y1 + ofy) << 2;
    if (sx1 < s_ctxCx0 || sx0 >= s_ctxCx1 || sy1 < s_ctxCy0 || sy0 >= s_ctxCy1) return true;
    if (sx0 < -4096 || sx1 > 4095 || sy0 < -4096 || sy1 > 4095) return false;
    int u0 = t0 >> 24, u1 = u0, v0 = (t0 >> 16) & 255, v1 = v0;
    D2_MM(u0, u1, (int)(t1 >> 24)); D2_MM(u0, u1, (int)(t2 >> 24)); D2_MM(v0, v1, (int)((t1 >> 16) & 255)); D2_MM(v0, v1, (int)((t2 >> 16) & 255));
    const int uw = u1 > u0 ? u1 - u0 : 1, vh = v1 > v0 ? v1 - v0 : 1;
    if (uw > 64 || vh > 64) return false;
    d2w_ready();
    track_ovl_switch(s_d2gpuOvl);
    if (s_rspOfx != ofx || s_rspOfy != ofy)
    { s_rspOfx = ofx; s_rspOfy = ofy; rspq_write(s_d2gpuOvl, D2G_CMD_SET_OFFSET, 0, ((uint32_t)(int16_t)ofx << 16) | ((uint32_t)(int16_t)ofy & 0xFFFF)); }
    uint32_t iw[3]; unsigned pd = 0; uint32_t pi = 0;
    for (int i = 0; i < 3; ++i) { const unsigned d = q->depth[i] ? q->depth[i] : 1u; if (d != pd) { pd = d; pi = D2_IWONE / d; } iw[i] = pi; }
    const uint32_t c0 = w[0], c1 = w[3], c2 = w[6];
    rspq_write(s_d2gpuOvl, 10, D2_SHW(c0), a0, (t0 & 0xFFFF0000u) | d2_pal_key(t0 & 0xFFFF), ((uint32_t)uw << 24) | D2_SHW(c1), a1, t1, ((uint32_t)vh << 24) | D2_SHW(c2), a2,
               (t2 & 0xFFFF0000u) | (uint32_t)((u0 << 8) | v0), iw[0], iw[1], iw[2], ((uint32_t)q->depth[0] << 16) | q->depth[1], (uint32_t)q->depth[2] << 16);
    d2w_done(true);
    d2_drawn();
    s_triCount++; s_texTriCount++;
    return true;
}
#endif
static __attribute__((noinline)) bool d2w_gt3(const POLY_GT3 *p) { return d2w_state_ok(p->tpage) && d2w_poly((const uint32_t *)&p->r0, false); }
// GT4 opaco de 4 bits (paredes e chao perto de luz dinamica: fogo, explosao, farol): dois triangulos do RSP em vez de dois tri_core da CPU
static __attribute__((noinline)) bool d2w_gt4(const POLY_GT4 *p)
{
    const uint32_t *w = (const uint32_t *)&p->r0;                       // (cor, xy, uv) x 4
    if (p->tpage & 0x180) return false;
    int x0 = 32767, x1 = -32768, y0 = 32767, y1 = -32768, u0 = 255, u1 = 0, v0 = 255, v1 = 0;
    for (int i = 0; i < 4; i++)
    {
        const uint32_t a = w[1 + 3 * i], t = w[2 + 3 * i]; const int x = (int32_t)a >> 16, y = (int16_t)a, u = t >> 24, v = (t >> 16) & 255;
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
        if (u < u0) u0 = u; if (u > u1) u1 = u; if (v < v0) v0 = v; if (v > v1) v1 = v;
    }
    const int uw = u1 > u0 ? u1 - u0 : 1, vh = v1 > v0 ? v1 - v0 : 1;
    if (uw > 64 || vh > 64 || !d2w_state_ok(p->tpage)) return false;
    const int ofx = activeDrawEnv.ofs[0] - activeDispEnv.disp.x, ofy = activeDrawEnv.ofs[1] - D2_DISPY;
    const int sx0 = (x0 + ofx) << 2, sx1 = (x1 + ofx) << 2, sy0 = (y0 + ofy) << 2, sy1 = (y1 + ofy) << 2;
    if (sx1 < s_ctxCx0 || sx0 >= s_ctxCx1 || sy1 < s_ctxCy0 || sy0 >= s_ctxCy1) return true;
    if (sx0 < -4096 || sx1 > 4095 || sy0 < -4096 || sy1 > 4095) return false;
    d2w_ready();
    track_ovl_switch(s_d2gpuOvl);
    if (s_rspOfx != ofx || s_rspOfy != ofy)
    { s_rspOfx = ofx; s_rspOfy = ofy; rspq_write(s_d2gpuOvl, D2G_CMD_SET_OFFSET, 0, ((uint32_t)(int16_t)ofx << 16) | ((uint32_t)(int16_t)ofy & 0xFFFF)); }
    const uint32_t key = d2_pal_key(w[2] & 0xFFFF), tp = p->tpage, mn = (uint32_t)((u0 << 8) | v0);
    const uint32_t c0 = D2_SHW(w[0]), c1 = D2_SHW(w[3]), c2 = D2_SHW(w[6]), c3 = D2_SHW(w[9]);
    const uint32_t t0 = w[2] & 0xFFFF0000u, t1 = w[5] & 0xFFFF0000u, t2 = w[8] & 0xFFFF0000u, t3 = w[11] & 0xFFFF0000u;
    rspq_write(s_d2gpuOvl, D2G_CMD_POLY_GT3W, c0, w[1], t0 | key, ((uint32_t)uw << 24) | c1, w[4], t1 | tp, ((uint32_t)vh << 24) | c2, w[7], t2 | mn);
    rspq_write(s_d2gpuOvl, D2G_CMD_POLY_GT3W, c1, w[4], t1 | key, ((uint32_t)uw << 24) | c3, w[10], t3 | tp, ((uint32_t)vh << 24) | c2, w[7], t2 | mn);
    s_triCount += 2; s_texTriCount += 2;
    d2w_done(false);
    d2_drawn();
    return true;
}
#ifndef D2_ZBUF_CPU
// FT4 semitransparente de 4 bits (marcas de pneu, sombras, luzes, fumaca) direto do pacote: mesmas cores de d2_direct_poly_c(0x2E)
static __attribute__((noinline)) bool d2w_ft4s(const POLY_FT4 *p)
{
    const int tpage = p->tpage;
    if (__builtin_expect((tpage & 0x180) | s_envDirty | s_perspOn | (s_ctxSx16 ^ 65536) | (s_ctxSy16 ^ 65536) | !activeDrawEnv.dfe | !s_scene | !s_d2gpuOvl | !s_slots | d2_fe_safe, 0)) return false;
    const BlendMode bm = (BlendMode)(((tpage >> 5) & 3) + 1);
    const uint32_t *w = (const uint32_t *)&p->r0;
    uint32_t col = 0; int alpha = 255;
    activeDrawEnv.tpage = tpage; s_texFormat = TF_4_BIT;
    const BlendMode ebm = stp_blend(bm, p->clut);
    if (ebm != bm || s_addCI) { s_addCI = false; return false; }        // paleta mista ou opaca: rota geral
    if (bm == BM_AVERAGE) { const uint32_t c0 = w[0]; col = D2_SHW(c0); }
    else
    {
        const uint32_t r = s_shadeLut[p->r0], g = s_shadeLut[p->g0], b = s_shadeLut[p->b0];
        const uint32_t a = r > g ? (r > b ? r : b) : (g > b ? g : b);
        alpha = (int)(bm == BM_ADD_QUATER_SOURCE ? a >> 2 : a);
        if (bm != BM_SUBTRACT)        // (o SUBTRACT nao usa a cor)
        {
            if (s_palTabVw != s_vramWrites || s_palTabN != d2_clut_n) pal_tab_refresh();
            const unsigned h = (unsigned)p->clut - 1u;
            const uint32_t hue = h < (unsigned)d2_clut_n ? s_palHue[h] : 0;
            if (!hue) return false;
            static uint32_t lc = 0xFFFFFFFFu, lh, lr;
            const uint32_t kc = w[0] >> 8;
            if (kc != lc || hue != lh)
            {
                lc = kc; lh = hue; lr = 0;
                if (a) lr = ((r * 255 / a) * (hue >> 16) / 255) << 16 | ((g * 255 / a) * ((hue >> 8) & 255) / 255) << 8 | ((b * 255 / a) * (hue & 255) / 255);
            }
            col = lr;
            s_addCI = true;
        }
    }
    begin_batch(true, bm);
    s_addCI = false;
    return d2w_poly(w, true, true, col, alpha);
}
#endif
#ifdef D2_ZBUFFER
// Horizonte e cor da nevoa deste quadro (DrawSkyDome, sky.c). m = matriz do mundo para a camera (4.12)
extern "C" void d2_fog_sky(int city, int tod, int weather, int r, int g, int b, const short *m)
{
    // cor do ceu logo acima da linha dos predios em DATA/SKYn.RAW: dia, noite, chuva, amanhecer, entardecer
    static const uint32_t tab[4][5] = {
        { 0xBCC6D0, 0x2A2C34, 0x767C86, 0xBEB8BE, 0x705038 },    // Chicago
        { 0xC4D0DA, 0x282D33, 0x545450, 0xBCBABA, 0x70523A },    // Havana
        { 0xDAE4EC, 0x1C2030, 0xCDC0B0, 0x968D8B, 0x6C6461 },    // Las Vegas
        { 0xC4CED8, 0x232B34, 0x464E58, 0x76645C, 0x5C422E } };  // Rio
    const int k = tod == 3 ? 1 : (weather == 1 || weather == 2) ? 2 : tod == 0 ? 3 : tod == 2 ? 4 : 0;
    const uint32_t c = tab[city & 3][k];
    s_fogRGB = (((c >> 16) * s_shadeLut[r & 255] / 255) << 16) | ((((c >> 8) & 255) * s_shadeLut[g & 255] / 255) << 8) | ((c & 255) * s_shadeLut[b & 255] / 255);
    // a segunda linha da matriz traz a proporcao da tela (s): a altura usa y / s^2
    const int s2 = (m[3] * m[3] + m[4] * m[4] + m[5] * m[5]) >> 12;
    s_hzA = -m[1]; s_hzB = s2 ? -m[4] * 4096 / s2 : -m[4];
    s_hzC = -m[7] * (int)d2xvp.h - s_hzA * (d2xvp.ofx >> 16) - s_hzB * (d2xvp.ofy >> 16);
}
static inline int fog_sky_depth(uint32_t xy)
{
    int e = (s_hzA * ((int32_t)xy >> 16) + s_hzB * (int16_t)xy + s_hzC) >> 12;
    if (e < 0) e = -4 * e;                                       // abaixo do horizonte (reflexo) some mais rapido
    if (e > D2_FOG_SKY) e = D2_FOG_SKY;
    return D2_FOG_END - (e * D2_FOG_SPAN) / D2_FOG_SKY;
}
// Pedaco do ceu (bit 13 da pagina): mesmo comando do chao, com profundidade falsa por vertice so para a nevoa e Z fixo em D2_FOG_ZSKY
enum { SKY_KEY = 0x9008 };
static __attribute__((noinline)) bool d2w_sky(POLY_FT4 *p)
{
    p->tpage &= ~D2_SKYBIT;
    if (!s_zOn) return false;
    const uint32_t *w = (const uint32_t *)&p->r0;
    const int d0 = fog_sky_depth(w[1]), d1 = fog_sky_depth(w[3]), d2 = fog_sky_depth(w[5]), d3 = fog_sky_depth(w[7]);
    if (s_batchKey == SKY_KEY) s_batchKey = 8;
    if (!d2w_state_ok(p->tpage)) { s_batchKey = -1; s_modeKey = -1; return false; }
    if (!s_skyMode)
    {   // o ceu e um fundo so: sem anti-aliasing, para as emendas dos pedacos nao virarem bordas. Uma troca na entrada e outra na saida
        track_ovl_switch(0); rdpq_set_other_modes_raw(s_somCur ^ (SOM_AA_ENABLE | SOM_COVERAGE_DEST_ZAP | SOM_COVERAGE_DEST_WRAP));   // invertido: o RSP desliga ao ligar o Z
        s_skyMode = true;
    }
    s_batchKey = SKY_KEY; s_modeKey = -1;     // o proximo poligono que nao for do ceu refaz o modo
    const int ofx = activeDrawEnv.ofs[0] - activeDispEnv.disp.x, ofy = activeDrawEnv.ofs[1] - D2_DISPY;
    int x0 = (int32_t)w[1] >> 16, x1 = x0, y0 = (int16_t)w[1], y1 = y0;
    for (int i = 3; i < 8; i += 2) { D2_MM(x0, x1, (int32_t)w[i] >> 16); D2_MM(y0, y1, (int16_t)w[i]); }
    const int sx0 = (x0 + ofx) << 2, sx1 = (x1 + ofx) << 2, sy0 = (y0 + ofy) << 2, sy1 = (y1 + ofy) << 2;
    if (sx1 < s_ctxCx0 || sx0 >= s_ctxCx1 || sy1 < s_ctxCy0 || sy0 >= s_ctxCy1) return true;
    if (sx0 < -4096 || sx1 > 4095 || sy0 < -4096 || sy1 > 4095) return false;
    const int u0 = p->u0 < p->u1 ? p->u0 : p->u1, v0 = p->v0 < p->v2 ? p->v0 : p->v2, uw = d2_ab(p->u1 - p->u0) + 1, vh = d2_ab(p->v2 - p->v0) + 1;
    if (uw > 64 || vh > 64) return false;
    d2w_ready();
    track_ovl_switch(s_d2gpuOvl);
    if (s_rspOfx != ofx || s_rspOfy != ofy)
    { s_rspOfx = ofx; s_rspOfy = ofy; rspq_write(s_d2gpuOvl, D2G_CMD_SET_OFFSET, 0, ((uint32_t)(int16_t)ofx << 16) | ((uint32_t)(int16_t)ofy & 0xFFFF)); }
    const uint32_t c0 = w[0], iw = 16777216u / D2_FOG_ZSKY;
    rspq_write(s_d2gpuOvl, D2G_CMD_GROUNDW, D2_SHW(c0), w[1], (w[2] & 0xFFFF0000u) | d2_pal_key(w[2] & 0xFFFF), w[3], w[4] | 0x8000u, w[5], (w[6] & 0xFFFF0000u) | (uint32_t)((u0 << 8) | v0),
               w[7], (w[8] & 0xFFFF0000u) | (uint32_t)((uw << 8) | vh), iw, iw, iw, iw, ((uint32_t)d0 << 16) | (uint32_t)d1, ((uint32_t)d2 << 16) | (uint32_t)d3);
    d2w_done(true);
    d2_drawn();
    s_triCount += 2; s_texTriCount += 2;
    return true;
}
#endif
extern "C" int d2_native_dispatch(P_TAG *tag)
{
#if D2_LOG
    s_codeHist[tag->code]++;
#endif
    if (__builtin_expect(tag->code == D2_CARQ_CODE, 0) && getlen(tag) == D2_GROUND_WORDS) return d2_car_persp_draw((D2CarGT3 *)tag);
    if (__builtin_expect(s_perspOn, 0) && !((tag->code == D2_GROUND_CODE || tag->code == D2_GROUNDQ_CODE) && getlen(tag) == D2_GROUND_WORDS)) persp_off();
    if (__builtin_expect(tag->code == 0xB3 || tag->code == D2_FT4_CODE || tag->code == 0x2C, 1)) { s_nFt4++; if (__builtin_expect(((POLY_FT4 *)tag)->tpage & D2_SKYBIT, 0) && d2w_sky((POLY_FT4 *)tag)) return 9; if (d2w_ft4((const POLY_FT4 *)tag)) return 9; s_fat = ((const POLY_FT4 *)tag)->tpage & D2_FAT; const int r_ = d2_native_ft4((POLY_FT4*)tag); s_fat = 0; return r_; }
    if (__builtin_expect(tag->code == D2_CARGT3_CODE, 1)) {   // triangulo gouraud de carro (pacote proprio, 0xB7)
        s_nDirect++;
        if (d2w_gt3((const POLY_GT3 *)tag)) return 9;
        if (!d2_gt3_fast((POLY_GT3 *)tag)) { tag->code = 0x34; s_gt3Skip = true; return d2_direct_poly(tag); }
        return 9;
    }
    if ((tag->code == D2_GROUND_CODE || tag->code == D2_GROUNDQ_CODE) && getlen(tag) == D2_GROUND_WORDS) {
        D2GroundQuad *quad = (D2GroundQuad *)tag;
#ifndef D2_ZBUF_CPU
        if (__builtin_expect(tag->code == D2_GROUND_CODE, 1) && d2w_ground(quad)) return D2_GROUND_WORDS;
#endif
        d2_native_ft4_inner(&quad->prim, quad->depth, tag->code == D2_GROUNDQ_CODE);
        s_nGround++;
        return D2_GROUND_WORDS;
    }
    if (tag->code == D2_FT4S_CODE) { s_nDirect++;
#ifndef D2_ZBUF_CPU
        if (d2w_ft4s((const POLY_FT4 *)tag)) return 9;
#endif
        return d2_direct_poly_c(tag, 0x2E); }   // FT4 semitransparente (setSemiTrans liga o bit 1 de 0xBC)
    if (tag->code == D2_CARFT3_CODE) { s_nDirect++; return d2_direct_poly_c(tag, 0x24); }
    if (tag->code == D2_CARF3_CODE) { s_nDirect++; return d2_direct_poly_c(tag, 0x20); }
    if (tag->code >= 0xC0 && tag->code < 0xE0)   // D2-B5: tile/sprite proprio (0xC0..0xDF = 0x60..0x7F do PS1), o pacote fica como nasceu
    { const int c = tag->code; tag->code = (uint8_t)(c - 0x60); const int n = d2_native_rect(tag); tag->code = (uint8_t)c; return n; }
    if (tag->code >= 0x80 && tag->code < 0xA0)   // D2-B5: linha propria (0x80..0x9F = 0x40..0x5F)
    { const int c = tag->code; tag->code = (uint8_t)(c - 0x40); const int n = d2_native_line(tag); tag->code = (uint8_t)c; return n; }
    if (tag->code == 0xA4 || tag->code == 0xA6) return d2_native_drawenv_own(tag);
    if (tag->code == 0xA1 || tag->code == 0xA2 || tag->code == 0xA3 || tag->code == 0xA5) return d2_native_dr_own(tag);   // D2-B8: DR_AREA/DR_MODE/DR_MOVE/DR_LOAD com campos proprios
    if (tag->code >= 0xA8 && tag->code <= 0xAF) { s_nDirect++; return d2_direct_poly_c(tag, tag->code - 0x88); }   // D2-B7: F3/FT3 proprios (codigo PS1 + 0x88)
    if (tag->code >= 0xF0 || tag->code == 0xE8 || tag->code == 0xEA)   // D2-B5: F4/G3/GT3/G4/GT4 proprios (codigo PS1 + 0xC0)
    { s_nDirect++; if (tag->code == 0xFC && d2w_gt4((const POLY_GT4 *)tag)) return 12; return d2_direct_poly_c(tag, tag->code - 0xC0); }
    const int type = tag->code & 0xF0;
    if (__builtin_expect(type == 0x20 || type == 0x30, 1)) { s_nDirect++; return d2_direct_poly(tag); }
    if (type == 0xE0) return d2_native_drawenv(tag);
    if (type == 0x40 || type == 0x50) return d2_native_line(tag);
    if (type == 0x60 || type == 0x70) return d2_native_rect(tag);
    if (type == 0x00 || type == 0xA0) return d2_native_vram_packet(tag);
    if (type == 0xB0) return d2_native_psyx(tag);
    return 0;
}
extern "C" int d2_native_draw_prim(P_TAG *tag)
{
    s_envDirty = true;
    const int n = d2_native_dispatch(tag);
    if (__builtin_expect(n <= 0, 0)) debugf("[native-gpu] primitiva isolada desconhecida code=%02x\n", tag ? tag->code : 0);
    return n;
}
// ---- OT nativo (Etapa 3): vetor de baldes por slot, sem lista ligada entre slots e sem terminador ----
struct D2OtReg { uintptr_t base; int n; };
static D2OtReg s_otReg[8];
static int s_otRegN = 0, s_otRegRR = 0;
extern "C" void d2_ot_register(void *ot, int n)
{
    const uintptr_t b = (uintptr_t)ot;
    for (int i = 0; i < s_otRegN; i++) if (s_otReg[i].base == b) { s_otReg[i].n = n; return; }
    if (s_otRegN < 8) { s_otReg[s_otRegN].base = b; s_otReg[s_otRegN].n = n; s_otRegN++; return; }
    s_otReg[s_otRegRR].base = b; s_otReg[s_otRegRR].n = n; s_otRegRR = (s_otRegRR + 1) & 7;
}
static inline int d2_hibit(unsigned m)       // indice do bit mais alto (m != 0), sem o clz de software da libgcc
{
    int r = 0;
    if (m >> 16) { m >>= 16; r = 16; }
    if (m >> 8) { m >>= 8; r += 8; }
    if (m >> 4) { m >>= 4; r += 4; }
    static const signed char t[16] = { 0, 0, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3 };
    return r + t[m];
}
// baldes ocupados: addPrim marca 1 bit por balde (indice = endereco fisico/8); o desenho percorre so os marcados e o clear zera so eles
extern "C" { unsigned int d2_otbits[D2_OT_SPAN / 256 + 1]; }
// o OT [b, b + n) esta dentro do pool coberto pelo bitmap?
static inline bool d2_ot_covered(uintptr_t b, int n) { const uintptr_t o = b - (uintptr_t)d2_ot_pool; return o < D2_OT_SPAN && o + (uintptr_t)n * 8u <= D2_OT_SPAN; }
extern "C" void d2_ot_clear(void *ot, int n)
{
    const uintptr_t b = (uintptr_t)ot;
    bool known = false;
    for (int i = 0; i < s_otRegN; i++) if (s_otReg[i].base == b && s_otReg[i].n == n) { known = true; break; }
    d2_ot_register(ot, n);
    const bool cov = d2_ot_covered(b, n);
    const unsigned lo = (unsigned)((b - (uintptr_t)d2_ot_pool) >> 3), hi = lo + (unsigned)n - 1;
    if (!known || !cov)
    {
        memset(ot, 0, (size_t)n * sizeof(OT_TAG));
        if (cov) for (unsigned w = lo >> 5; w <= (hi >> 5); w++) d2_otbits[w] = 0;
        return;
    }
    unsigned int *bk = (unsigned int *)ot;
    for (unsigned w = lo >> 5; w <= (hi >> 5); w++)
    {
        unsigned m = d2_otbits[w];
        if (!m) continue;
        unsigned keep = 0;
        if (w == (lo >> 5)) keep |= (1u << (lo & 31)) - 1;
        if (w == (hi >> 5) && (hi & 31) != 31) keep |= ~((2u << (hi & 31)) - 1);
        d2_otbits[w] = m & keep;
        m &= ~keep;
        while (m)
        {
            const int bt = d2_hibit(m); m &= ~(1u << bt);
            const unsigned i = ((w << 5) + bt) - lo;
            bk[2 * i] = 0; bk[2 * i + 1] = 0;
        }
    }
}
static const D2OtReg *d2_ot_find(uintptr_t p)
{
    for (int i = 0; i < s_otRegN; i++)
        if (p >= s_otReg[i].base && p < s_otReg[i].base + (uintptr_t)s_otReg[i].n * sizeof(OT_TAG)) return &s_otReg[i];
    return 0;
}
// desenha um no da lista de comandos (um pacote, ou varios em sequencia dentro do mesmo tag)
#ifdef D2_STATE_HASH
// prova de ORDEM de desenho (D2-B6): hash FNV da sequencia (balde, codigo, tamanho, 1a palavra de cor, xy0) de todos os pacotes
// na ordem em que o DrawOTag os despacha, por quadro; mais o numero de pacotes e os bytes de pacote realmente usados
static unsigned s_ordH, s_ordN, s_ordB, s_ordPk; static int s_ordBk;
#ifdef D2_ORD_CODE
static unsigned s_ordCH[256], s_ordCN[256]; static unsigned s_ordDumpCc = 0xFFFFFFFFu, s_ordDumpCode = 0xFFFFFFFFu;
#endif
#define D2_ORD_BK(v) (s_ordBk = (v))
#else
#define D2_ORD_BK(v) ((void)0)
#endif
static inline int bucketIdx_(int sl, int top) { return top - sl; }
static inline void d2_ot_node(P_TAG *base)
{
        const unsigned words = getlen(base);
#ifdef D2_STATE_HASH
        { const unsigned *pw = (const unsigned *)base + P_LEN;
          unsigned h = s_ordH; h = (h ^ (unsigned)s_ordBk) * 16777619u; h = (h ^ words) * 16777619u;
          h = (h ^ pw[0]) * 16777619u; if (words > 1) h = (h ^ pw[1]) * 16777619u; s_ordH = h; s_ordN++; s_ordB += (words + P_LEN) * 4;
#ifdef D2_ORD_CODE
          { extern int CameraCnt; const unsigned c = pw[0] >> 24; unsigned g = s_ordCH[c] ? s_ordCH[c] : 2166136261u;
            g = (g ^ (unsigned)s_ordBk) * 16777619u; g = (g ^ words) * 16777619u; g = (g ^ pw[0]) * 16777619u; if (words > 1) g = (g ^ pw[1]) * 16777619u;
            s_ordCH[c] = g; s_ordCN[c]++;
            if ((unsigned)CameraCnt == s_ordDumpCc) { debugf("[PKT] cc=%d bk=%d w=%u", CameraCnt, s_ordBk, words); for (unsigned i = 0; i < words && i < 14; i++) debugf(" %08x", pw[i]); debugf("\n"); } }
#endif
        }
#endif
        if (__builtin_expect(words != 0, 1)) {
            uintptr_t cur = (uintptr_t)base, end = cur + (words + P_LEN) * sizeof(u_int);
            while (cur < end) {
                P_TAG *tag = (P_TAG*)cur;
                int n = d2_native_dispatch(tag);
                uintptr_t next = cur + (n + P_LEN) * sizeof(u_int);
                if (__builtin_expect(n <= 0 || next <= cur || next > end, 0)) {
                    cur = end;
                    break;
                }
                cur = next;
            }
        }
}

extern "C" void d2_audio_mix(void);

static void d2_native_draw_ot_inner(u_long *ot);
extern "C" void d2_native_draw_ot(u_long *ot)
{
    s_envDirty = true;   // o jogo pode ter chamado PutDrawEnv/PutDispEnv desde o ultimo desenho
    d2_ph_push(D2PH_DISPATCH); d2_native_draw_ot_inner(ot); d2_ph_pop();
}
static void d2_native_draw_ot_inner(u_long *ot)
{
    if (!ot) return;
#ifdef D2_STATE_HASH
    s_ordH = 2166136261u; s_ordN = 0; s_ordB = 0; s_ordBk = -1;
#endif
    bool t3d_drawn = false;
    bool t3d_ordered = d2_t3d_begin_ordered_world() != 0;
    uintptr_t uot_top = (uintptr_t)ot;
    // Extended PsyCross OT entries contain both pointer and length (8 bytes
    // on N64). u_long is only 4 bytes and misidentifies every depth bucket.
    static_assert(sizeof(OT_TAG) == P_LEN * sizeof(u_int), "Unexpected OT tag layout");
    uintptr_t uot_base = uot_top - (0x1080 - 1) * sizeof(OT_TAG);
    const D2OtReg *rg = d2_ot_find((uintptr_t)ot);
    if (rg && !d2_ot_covered(rg->base, rg->n)) {
        // OT registrado fora do pool (ex.: OT de 1 entrada na pilha): sem bitmap, percorre os baldes do topo para a base
        const int top = (int)(((uintptr_t)ot - rg->base) / sizeof(OT_TAG));
        const OT_TAG *slots = (const OT_TAG*)rg->base;
        for (int sl = top; sl >= 0; --sl)
            { D2_ORD_BK(sl); for (P_TAG *pk = (P_TAG*)slots[sl].addr; pk; pk = (P_TAG*)nextPrim(pk)) d2_ot_node(pk); }
    } else if (rg) {
        const int top = (int)(((uintptr_t)ot - rg->base) / sizeof(OT_TAG));
        const OT_TAG *slots = (const OT_TAG*)rg->base;
        int nextOrd = t3d_ordered ? d2_t3d_order_peek_bucket() : -1;
        const unsigned lo = (unsigned)((rg->base - (uintptr_t)d2_ot_pool) >> 3), hi = lo + (unsigned)top;
        int lastBlk = -1;
        for (int w = (int)(hi >> 5); w >= (int)(lo >> 5); --w) {
            unsigned m = d2_otbits[w];
            if (w == (int)(hi >> 5) && (hi & 31) != 31) m &= (2u << (hi & 31)) - 1;
            if (w == (int)(lo >> 5)) m &= ~((1u << (lo & 31)) - 1);
            while (m) {
                const int bt = d2_hibit(m); m &= ~(1u << bt);
                const int sl = (int)(((unsigned)w << 5) + bt - lo);
                if ((sl >> 6) != lastBlk) { lastBlk = sl >> 6; d2_ph_push(D2PH_AUDIO); d2_audio_mix(); d2_ph_pop(); }   // o quadro leva ~90 ms: sem isso o buffer de audio esvazia no meio do desenho
                {
                    const int bucket = 0x107F - (top - sl);
                    if (t3d_ordered) {
                        if (nextOrd >= bucket && bucket >= 0 && bucket <= 0x107F) { d2_t3d_draw_world_until(bucket); nextOrd = d2_t3d_order_peek_bucket(); }
                    } else if (!t3d_drawn && bucket >= 0 && bucket < 0x1070) {
                        t3d_drawn = true;
                        d2_t3d_draw_queued_buildings();
                    }
                }
                D2_ORD_BK(bucketIdx_(sl, top));
                for (P_TAG *pk = (P_TAG*)slots[sl].addr; pk; pk = (P_TAG*)nextPrim(pk)) d2_ot_node(pk);
            }
        }
    } else {
    // cadeia avulsa (ex.: texto de debug do FntFlush): lista de pacotes terminada em 0
    P_TAG *base = (P_TAG*)ot;
    unsigned nodes = 0;
    for (;;) {
        if (t3d_ordered) {
            uintptr_t ubase=(uintptr_t)base;
            if(ubase>=uot_base && ubase<=uot_top && (ubase-uot_base)%sizeof(OT_TAG)==0)
                d2_t3d_draw_world_until((int)((ubase-uot_base)/sizeof(OT_TAG)));
        } else if (!t3d_drawn) {
            uintptr_t ubase = (uintptr_t)base;
            if (ubase >= uot_base && ubase <= uot_top) {
                int bucket = (int)((ubase - uot_base) / sizeof(OT_TAG));
                if (bucket < 0x1070) {
                    t3d_drawn = true;
                    d2_t3d_draw_queued_buildings();
                }
            }
        }
        if (__builtin_expect(++nodes > 65536, 0)) { debugf("[native-ot] ciclo ou OT invalida\n"); break; }
        d2_ot_node(base);
        if (isendprim(base)) break;
        P_TAG *next = (P_TAG*)nextPrim(base);
        if (__builtin_expect(!next || next == base, 0)) break;
        base = next;
    }
    }
    if(t3d_ordered) {
        d2_t3d_end_ordered_world();
    } else if (!t3d_drawn) {
        d2_t3d_draw_queued_buildings();
    }
    if (s_d2gpuOvl) rspq_write(s_d2gpuOvl, D2G_CMD_DRAW_END);
#ifdef D2_STATE_HASH
    { static unsigned peak; if (s_ordB > peak) peak = s_ordB; extern int CameraCnt; debugf("[ORD] cc=%d h=%08x n=%u b=%u peak=%u\n", CameraCnt, s_ordH, s_ordN, s_ordB, peak); }
#ifdef D2_ORD_CODE
    { extern int CameraCnt; debugf("[ORC] cc=%d", CameraCnt); for (int c = 0; c < 256; c++) if (s_ordCN[c]) { debugf(" %02x:%08x/%u", c, s_ordCH[c], s_ordCN[c]); s_ordCH[c] = 0; s_ordCN[c] = 0; } debugf("\n"); }
#endif
#endif
}

// triangulo gouraud de carro: true = desenhado (ou descartado); false = precisa do caminho generico (textura que nao e de 4 bits)
static inline bool d2_gt3_fast(POLY_GT3 *p)
{
    const int tpage = p->tpage;
    const int clut = p->clut;
    activeDrawEnv.tpage = tpage;
    if (__builtin_expect(!activeDrawEnv.dfe || !s_scene, 0)) return true;
    if (!ensure_slots()) return true;
    check_clip_fast();
    s_texFormat = (TexFormat)((tpage >> 7) & 3);
    const bool texOk = (s_texFormat != TF_32_BIT_RGBA);
    begin_batch(texOk, BM_NONE);
    s_dCnt++;
    const int ofx = activeDrawEnv.ofs[0] - activeDispEnv.disp.x, ofy = activeDrawEnv.ofs[1] - D2_DISPY;
    if (texOk)
    {
        const short xs[3] = { p->x0, p->x1, p->x2 };
        const short ys[3] = { p->y0, p->y1, p->y2 };
        const unsigned char us[3] = { p->u0, p->u1, p->u2 };
        const unsigned char vs[3] = { p->v0, p->v1, p->v2 };
        const uint32_t col[3] = {
            ((uint32_t)s_shadeLut[p->r0] << 16) | ((uint32_t)s_shadeLut[p->g0] << 8) | s_shadeLut[p->b0],
            ((uint32_t)s_shadeLut[p->r1] << 16) | ((uint32_t)s_shadeLut[p->g1] << 8) | s_shadeLut[p->b1],
            ((uint32_t)s_shadeLut[p->r2] << 16) | ((uint32_t)s_shadeLut[p->g2] << 8) | s_shadeLut[p->b2]
        };
        if (rsp_gt3(xs, ys, us, vs, tpage, clut, col, ofx, ofy)) return true;
    }
    return false;
}
int d2_direct_poly(P_TAG *tag) { return d2_direct_poly_c(tag, tag->code); }
// code = comando equivalente do PS1 (os pacotes proprios 0xB8/0xB9 entram com o comando de FT3/F3 opaco, sem bit de semitransparencia)
int d2_direct_poly_c(P_TAG *tag, int code)
{

    // Fast-path dedicado para POLY_GT3 (carros: triangulos sombreados gouraud texturizados de 4 bits); pacote do PS1 (0x34), ver d2_gt3_fast
    if (__builtin_expect(code == 0x34, 1))
    {
        if (s_gt3Skip) s_gt3Skip = false;   // vindo do 0xB7: o caminho rapido ja rodou
        else if (d2_gt3_fast((POLY_GT3 *)tag)) return 9;
    }
    // Fast-path dedicado para POLY_FT4 semi-transparente (marcas de pneu e sombras: quads SUBTRACT texturizados)
    else if (__builtin_expect(code == 0x2E, 0))
    {
        POLY_FT4 *p = (POLY_FT4 *)tag;
        const int tpage = p->tpage;
        const int clut = p->clut;
        activeDrawEnv.tpage = tpage;
        if (__builtin_expect(!activeDrawEnv.dfe || !s_scene, 0)) return 9;
        if (!ensure_slots()) return 9;
        check_clip_fast();
        s_directFt4Total++;
        s_texFormat = (TexFormat)((tpage >> 7) & 3);
        BlendMode bm = (BlendMode)(((activeDrawEnv.tpage >> 5) & 3) + 1);
#ifndef D2_ZBUF_CPU
        bm = stp_blend(bm, clut);
#endif
        const bool texOk = (s_texFormat != TF_32_BIT_RGBA);
        unsigned hue = 0xFFFFFFu;
#ifndef D2_ZBUF_CPU
        if ((bm == BM_ADD || bm == BM_ADD_QUATER_SOURCE) && s_texFormat == TF_4_BIT)
        {
            if (s_palTabVw != s_vramWrites || s_palTabN != d2_clut_n) pal_tab_refresh();
            const unsigned h = (unsigned)(clut & 0xFFFF) - 1u;
            hue = h < (unsigned)d2_clut_n ? s_palHue[h] : 0;
            s_addCI = hue != 0;
        }
#endif
        begin_batch(texOk, bm);
        s_dCnt++;
        const int ofx = activeDrawEnv.ofs[0] - activeDispEnv.disp.x, ofy = activeDrawEnv.ofs[1] - D2_DISPY;
        if ((bm == BM_SUBTRACT || bm == BM_AVERAGE || s_addCI) && texOk)
        {
            const short xs[4] = { p->x0, p->x1, p->x2, p->x3 };
            const short ys[4] = { p->y0, p->y1, p->y2, p->y3 };
            const unsigned char us[4] = { p->u0, p->u1, p->u2, p->u3 };
            const unsigned char vs[4] = { p->v0, p->v1, p->v2, p->v3 };
            const uint8_t cr[4] = { p->r0, p->r0, p->r0, p->r0 };
            const uint8_t cg[4] = { p->g0, p->g0, p->g0, p->g0 };
            const uint8_t cb[4] = { p->b0, p->b0, p->b0, p->b0 };
            uint32_t rg0;
            calc_primitive_colors(&rg0, 1, cr, cg, cb, bm, true);
            uint32_t rgb = rg0 >> 8;
            if (hue != 0xFFFFFFu)
                rgb = ((((rgb >> 16) & 255) * (hue >> 16) / 255) << 16) | ((((rgb >> 8) & 255) * ((hue >> 8) & 255) / 255) << 8) | ((rgb & 255) * (hue & 255) / 255);
            const bool ok = rsp_ft4(xs, ys, us, vs, tpage, clut, rgb, ofx, ofy, (int)(rg0 & 255));
            s_addCI = false;     // o proximo primitivo refaz o modo se for outro (chave do lote)
            if (ok) return 9;
        }
    }

    const bool tex = (code & 0x04) != 0, quad = (code & 0x08) != 0, gour = (code & 0x10) != 0;
    const bool semi = (code & 0x02) != 0, shadeOn = (code & 0x01) == 0;
    const int len = gour ? (tex ? (quad ? 12 : 9) : (quad ? 8 : 6)) : (tex ? (quad ? 9 : 7) : (quad ? 5 : 4));
    

    // decodifica os vertices (o layout muda com gouraud/textura)
    const unsigned int *w = (const unsigned int *)tag + P_LEN;     // primeira palavra = cor0 + code
    const int nv = quad ? 4 : 3;
    const int stride = (gour ? 1 : 0) + 1 + (tex ? 1 : 0);          // palavras por vertice
    int clut = 0, tpage = 0;
    short xs[4], ys[4]; unsigned char us[4] = {0,0,0,0}, vs[4] = {0,0,0,0}, cr[4], cg[4], cb[4];
    for (int i = 0; i < nv; i++)
    {
        const unsigned char *c = (const unsigned char *)(gour ? (w + i * stride) : w);
        const unsigned int *xy = gour ? (w + i * stride + 1) : (w + 1 + i * stride);
        const short *pxy = (const short *)xy;
        xs[i] = pxy[0]; ys[i] = pxy[1];
        cr[i] = c[0]; cg[i] = c[1]; cb[i] = c[2];
        if (tex)
        {
            const unsigned char *uvp = (const unsigned char *)(xy + 1);
            us[i] = uvp[0]; vs[i] = uvp[1];
            if (i == 0) clut = ((const unsigned short *)uvp)[1];
            if (i == 1) tpage = ((const unsigned short *)uvp)[1];
        }
    }
    if (tex)
    {
        if (!quad && !gour) s_ft3Total++;
        else if (quad && !gour) s_directFt4Total++;
        activeDrawEnv.tpage = tpage;
        // POLY_FT3 nulo: so troca a tpage (truque oficial da SCE)
        if (!quad && !gour && xs[0] == -1 && ys[0] == -1 && xs[1] == -1 && ys[1] == -1 && xs[2] == -1 && ys[2] == -1) return len;
    }
    if (!activeDrawEnv.dfe || !s_scene) return len;             // fora da tela: o caminho antigo tambem descarta
    if (!ensure_slots()) return len;


    // recorte (clip) do ambiente de desenho
    check_clip_fast();
    s_texFormat = tex ? (TexFormat)((tpage >> 7) & 3) : s_texFormat;
    BlendMode bm = fe_semi(semi ? (BlendMode)(((activeDrawEnv.tpage >> 5) & 3) + 1) : BM_NONE, tex);
    const bool texOk = tex && s_texFormat != TF_32_BIT_RGBA;
#ifndef D2_ZBUF_CPU
    if (tex && bm != BM_NONE) bm = stp_blend(bm, clut);
#endif
    begin_batch(texOk, bm);
    s_addCI = false;
    s_dCnt++;

    const int ofx = activeDrawEnv.ofs[0] - activeDispEnv.disp.x, ofy = activeDrawEnv.ofs[1] - D2_DISPY;
    if (tex && quad && !gour && bm == BM_NONE && texOk)
    {
        const uint32_t col = shadeOn ? ((uint32_t)s_shadeLut[cr[0]] << 16) | ((uint32_t)s_shadeLut[cg[0]] << 8) | s_shadeLut[cb[0]]
                                     : ((uint32_t)s_shadeLut[128] << 16) | ((uint32_t)s_shadeLut[128] << 8) | s_shadeLut[128];
        if (rsp_ft4(xs, ys, us, vs, tpage, clut, col, ofx, ofy)) return len;
    }
    if (tex && quad && !gour && bm == BM_SUBTRACT && texOk)
    {
        uint32_t rg0;
        calc_primitive_colors(&rg0, 1, shadeOn ? cr : NULL, shadeOn ? cg : NULL, shadeOn ? cb : NULL, bm, true);
        if (rsp_ft4(xs, ys, us, vs, tpage, clut, rg0 >> 8, ofx, ofy, (int)(rg0 & 255))) return len;
    }
#ifndef D2_FT3_CPU
    if (tex && !quad && !gour && bm == BM_NONE && texOk)
    {   // POLY_FT3 (cor unica) pelo comando GT3 do RSP com a mesma cor nos 3 vertices, em vez do tri_core da CPU
        const uint32_t c = shadeOn ? ((uint32_t)s_shadeLut[cr[0]] << 16) | ((uint32_t)s_shadeLut[cg[0]] << 8) | s_shadeLut[cb[0]]
                                   : ((uint32_t)s_shadeLut[128] << 16) | ((uint32_t)s_shadeLut[128] << 8) | s_shadeLut[128];
        const uint32_t col[3] = { c, c, c };
        if (rsp_gt3(xs, ys, us, vs, tpage, clut, col, ofx, ofy)) return len;
    }
#endif
    if (tex && !quad && !gour && bm == BM_AVERAGE && texOk)
    {   // FT3 semitransparente (50%): o alfa vem do PRIM, a cor e a mesma nos 3 vertices
        uint32_t c;
        calc_primitive_colors(&c, 1, shadeOn ? cr : NULL, shadeOn ? cg : NULL, shadeOn ? cb : NULL, bm, true);
        const uint32_t col[3] = { c >> 8, c >> 8, c >> 8 };
        if (rsp_gt3(xs, ys, us, vs, tpage, clut, col, ofx, ofy)) return len;
    }
    if (tex && !quad && gour && bm == BM_NONE && texOk)
    {
        uint32_t col[3];
        for (int i = 0; i < 3; i++)
            col[i] = shadeOn ? ((uint32_t)s_shadeLut[cr[i]] << 16) | ((uint32_t)s_shadeLut[cg[i]] << 8) | s_shadeLut[cb[i]]
                             : ((uint32_t)s_shadeLut[128] << 16) | ((uint32_t)s_shadeLut[128] << 8) | s_shadeLut[128];
        if (rsp_gt3(xs, ys, us, vs, tpage, clut, col, ofx, ofy)) return len;
    }
    if (!tex && !gour && s_ctxSx16 == 65536 && s_ctxSy16 == 65536)
    {
        short minx = xs[0], maxx = xs[0], miny = ys[0], maxy = ys[0];
        for (int i = 1; i < nv; i++) {
            if (xs[i] < minx) minx = xs[i]; if (xs[i] > maxx) maxx = xs[i];
            if (ys[i] < miny) miny = ys[i]; if (ys[i] > maxy) maxy = ys[i];
        }
        int sx0 = (minx + ofx) << 2, sx1 = (maxx + ofx) << 2;
        int sy0 = (miny + ofy) << 2, sy1 = (maxy + ofy) << 2;
        if (sx1 < s_ctxCx0 || sx0 >= s_ctxCx1 || sy1 < s_ctxCy0 || sy0 >= s_ctxCy1) return len;
        if (sx0 >= -4096 && sx1 <= 4095 && sy0 >= -4096 && sy1 <= 4095)
        {
            if (s_rspOfx != ofx || s_rspOfy != ofy)
            {
                s_rspOfx = ofx;
                s_rspOfy = ofy;
                track_ovl_switch(s_d2gpuOvl);
                rspq_write(s_d2gpuOvl, D2G_CMD_SET_OFFSET, 0, ((uint32_t)(int16_t)ofx << 16) | ((uint32_t)(int16_t)ofy & 0xFFFF));
            }
            __rdpq_autosync_use(AUTOSYNC_PIPE);
            s_triCount += quad ? 2 : 1;
            if (!quad)
            {
                s_rspF3Count++;
                POLY_F3 *p = (POLY_F3 *)tag;
                uint32_t col = shadeOn ? ((uint32_t)s_shadeLut[p->r0] << 16) | ((uint32_t)s_shadeLut[p->g0] << 8) | s_shadeLut[p->b0]
                                       : ((uint32_t)s_shadeLut[128] << 16) | ((uint32_t)s_shadeLut[128] << 8) | s_shadeLut[128];
                uint32_t xy0 = ((uint32_t)(uint16_t)p->x0 << 16) | (uint16_t)p->y0;
                uint32_t xy1 = ((uint32_t)(uint16_t)p->x1 << 16) | (uint16_t)p->y1;
                uint32_t xy2 = ((uint32_t)(uint16_t)p->x2 << 16) | (uint16_t)p->y2;
                track_ovl_switch(s_d2gpuOvl);
                rspq_write(s_d2gpuOvl, D2G_CMD_POLY_F3, col, xy0, xy1, xy2);
                d2_drawn();
                return len;
            }
            else
            {
                s_rspF4Count++;
                POLY_F4 *p = (POLY_F4 *)tag;
                uint32_t col = shadeOn ? ((uint32_t)s_shadeLut[p->r0] << 16) | ((uint32_t)s_shadeLut[p->g0] << 8) | s_shadeLut[p->b0]
                                       : ((uint32_t)s_shadeLut[128] << 16) | ((uint32_t)s_shadeLut[128] << 8) | s_shadeLut[128];
                uint32_t xy0 = ((uint32_t)(uint16_t)p->x0 << 16) | (uint16_t)p->y0;
                uint32_t xy1 = ((uint32_t)(uint16_t)p->x1 << 16) | (uint16_t)p->y1;
                uint32_t xy2 = ((uint32_t)(uint16_t)p->x2 << 16) | (uint16_t)p->y2;
                uint32_t xy3 = ((uint32_t)(uint16_t)p->x3 << 16) | (uint16_t)p->y3;
                track_ovl_switch(s_d2gpuOvl);
                rspq_write(s_d2gpuOvl, D2G_CMD_POLY_F4, col, xy0, xy1, xy2, xy3);
                d2_drawn();
                return len;
            }
        }
    }
    PV pv[4];
    uint32_t rgba[4];
    calc_primitive_colors(rgba, nv, shadeOn ? cr : NULL, shadeOn ? cg : NULL, shadeOn ? cb : NULL, bm, tex);
    if (__builtin_expect(s_ctxSx16 == 65536 && s_ctxSy16 == 65536, 1))
    {
        for (int i = 0; i < nv; i++)
        {
            pv[i].X4 = (xs[i] + ofx) << 2;
            pv[i].Y4 = (ys[i] + ofy) << 2;
            pv[i].rgba = rgba[i];
            pv[i].s32 = us[i] << 5; pv[i].t32 = vs[i] << 5;
        }
    }
    else
    {
        for (int i = 0; i < nv; i++)
        {
            pv[i].X4 = ((int)(xs[i] + ofx) * s_ctxSx16) >> 14;
            pv[i].Y4 = ((int)(ys[i] + ofy) * s_ctxSy16) >> 14;
            pv[i].rgba = rgba[i];
            pv[i].s32 = us[i] << 5; pv[i].t32 = vs[i] << 5;
        }
    }
    if (0) {}
    else
    {
        tri_core(&pv[0], &pv[1], &pv[2], tpage, clut);
        if (quad) tri_core(&pv[1], &pv[3], &pv[2], tpage, clut);
    }
    return len;
}

} // extern "C"

// ganchos da logica para o motor (main.c): sem D2_LOG nao fazem nada
#ifdef D2_STACKFILL
// teste de palavra de pacote nao inicializada: suja a pilha abaixo do chamador com um padrao (so nas ROMs de teste)
extern "C" __attribute__((noinline)) void d2_stackfill(void)
{
    volatile unsigned buf[3072]; for (int i = 0; i < 3072; i++) buf[i] = (unsigned)D2_STACKFILL;
}
#endif
void d2_ph_push_logic(void) { d2_ph_push(D2PH_LOGICA);
#ifdef D2_STACKFILL
    d2_stackfill();
#endif
}
#ifdef D2_STATE_HASH
extern "C" void d2_state_hash(void);
void d2_ph_pop_logic(void) { d2_ph_pop(); d2_state_hash();
#ifdef D2_STACKFILL
    d2_stackfill();
#endif
}
#else
void d2_ph_pop_logic(void) { d2_ph_pop(); }
#endif
