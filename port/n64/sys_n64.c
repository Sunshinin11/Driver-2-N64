#include "d2_phase.h"
// Ponte "pura libdragon" (sem cabecalhos do PS1, para nao haver conflito de nomes): tempo, vblank e controle.
#include <libdragon.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>

static volatile int vbl_count;
static void (*vbl_cb)(void);
static int last_cb_vbl;

static volatile int last_present_vbl;
static void d2_hang_report(void);
extern void d2_audio_pump(void);

// Ancoras do cache de dados (8 KB, mapeamento direto): .data e .bss comecam num multiplo de 8 KB (hot.ld as poe primeiro).
// Sem isso, qualquer mudanca no tamanho do codigo desloca todos os dados em relacao ao cache e as colisoes mudam de um
// build para outro (medido: o custo do quadro variava ~10% so com isso, o que esconde o efeito de cada otimizacao).
__attribute__((aligned(8192), section(".data.d2_dc_anchor"))) char d2_dc_anchor_data[16] = {1};
__attribute__((aligned(8192), section(".bss.d2_dc_anchor"))) char d2_dc_anchor_bss[16];
// Tabelas do envio de poligonos (.bss.d2_hot: assinatura da janela de textura, bancos de paleta, celula de cada CLUT) logo depois
// da ancora, nos indices 0x10..~0x1200 do cache de dados. Medido no ares-64: no lugar antigo elas caiam nos mesmos indices da pilha
// dos lacos de desenho e das variaveis da fila do RSP (~0x1780..0x1b80) e se expulsavam a cada poligono. O fim do bloco e outra
// ancora de 8 KB: o resto do .bss fica nos mesmos indices de antes.
__attribute__((aligned(8192), section(".bss.d2_hotend"))) char d2_dc_hotend_bss[16];
void d2_dc_anchor_keep(void) { __asm__ volatile("" :: "r"(d2_dc_anchor_data), "r"(d2_dc_anchor_bss), "r"(d2_dc_hotend_bss)); }

// ---------------------------------------------------------------- vibracao (Rumble Pak)
// O motor so liga e desliga. O nivel que o jogo pede (0..255, uma vez por passo de logica, 30 por segundo) vira pulsos: a cada passo o nivel
// soma num acumulador e o motor liga quando ele passa de 255. Um golpe forte fica ligado direto; grama a 60/255 liga 1 passo em cada 4.
// O comando so vai ao controle quando o estado muda; o desligar vai duas vezes, para um comando perdido nao deixar o motor preso.
static volatile struct { uint8_t on, off_again; uint16_t acc; int vbl; } s_rum[2];
static inline joypad_port_t rum_port(int pad) { return pad ? JOYPAD_PORT_2 : JOYPAD_PORT_1; }
int d2_rumble_present(int pad) { return joypad_get_rumble_supported(rum_port(pad)); }
void d2_rumble_set(int pad, int level)
{
    if (pad < 0 || pad > 1) return;
    bool on = false;
    if (level <= 0) s_rum[pad].acc = 0;
    else { const int a = s_rum[pad].acc + level; on = a >= 255; s_rum[pad].acc = on ? (a - 255 > 255 ? 255 : a - 255) : a; }
    s_rum[pad].vbl = vbl_count;
    if (on == s_rum[pad].on && !s_rum[pad].off_again) return;
    s_rum[pad].off_again = on ? 0 : s_rum[pad].on;
    s_rum[pad].on = on;
    if (d2_rumble_present(pad)) joypad_set_rumble_active(rum_port(pad), on);
}
// o jogo parou de ler o controle com o motor ligado (carga, video): desliga depois de 1/4 de segundo
static inline void rumble_watchdog(void)
{
    for (int i = 0; i < 2; i++)
        if (s_rum[i].on && vbl_count - s_rum[i].vbl > 15)
        {
            s_rum[i].on = 0; s_rum[i].off_again = 1; s_rum[i].acc = 0;
            if (d2_rumble_present(i)) joypad_set_rumble_active(rum_port(i), false);
        }
}

static void vi_handler(void)
{
    vbl_count++;
    rumble_watchdog();
    d2_hang_report();
}

void d2_sys_init(void) { register_VI_handler(vi_handler); }
int  d2_sys_vbl_count(void) { return vbl_count; }
void d2_sys_set_vbl_cb(void (*f)(void)) { vbl_cb = f; last_cb_vbl = vbl_count; }
void d2_sys_pump_vbl_cb(void)
{
    int cur = vbl_count;
    if (!vbl_cb) { last_cb_vbl = cur; return; }
    int pending = cur - last_cb_vbl;
    if (pending <= 0) return;
    if (pending > 8) { last_cb_vbl = cur - 1; pending = 1; }
    while (pending-- > 0) {
        last_cb_vbl++;
        d2_ph_push(D2PH_VBLCB); vbl_cb(); d2_ph_pop();
    }
}
double d2_sys_now_ms(void) { return (double)timer_ticks() * 1000.0 / (double)TICKS_PER_SECOND; }

// ---------------------------------------------------------------- spool fatiado (UpdateSpoolPC em spool.c)
// Cada chamada processa itens da fila ate passar do orcamento (ticks CP0, 46,875 M/s); o resto segue no proximo quadro.
// Sempre ao menos um item por chamada. SpoolSYNC, FastForward e quickSpool drenam tudo. D2_SPOOL_SLICE=0: tudo de uma vez.
#ifndef D2_SPOOL_SLICE
#define D2_SPOOL_SLICE 1
#endif
#ifndef D2_SPOOL_BUDGET_TICKS
#define D2_SPOOL_BUDGET_TICKS 300000u
#endif
static uint32_t s_spT0;
static int s_spDrain;
static struct { int items, calls, slices, drains, lastVbl; uint32_t maxTicks, maxConv, convAtMax; } s_sp;
#if D2_LOG
extern volatile uint32_t d2_vram_conv_ticks;   // A3: ticks gastos convertendo/escrevendo textura na VRAM sombra (psyx_backend.cpp)
static uint32_t s_spConv0;
#endif

#ifdef D2_DIAG_FRAMEWORK
static uint32_t s_fwSpool;
#endif
static void spool_note(int done)
{
    const uint32_t dt = C0_COUNT() - s_spT0;
#ifdef D2_DIAG_FRAMEWORK
    s_fwSpool += dt;
#endif
    s_sp.items += done;
#if D2_LOG
    const uint32_t conv = d2_vram_conv_ticks - s_spConv0;
    if (conv > s_sp.maxConv) s_sp.maxConv = conv;
    if (dt > s_sp.maxTicks) s_sp.convAtMax = conv;
    s_spConv0 = d2_vram_conv_ticks;
#endif
    if (dt > s_sp.maxTicks) s_sp.maxTicks = dt;
#ifdef D2_QUIET
    return;
#endif
    if (vbl_count - s_sp.lastVbl < 600) return;     // uma linha a cada ~300 quadros a 30 FPS
    debugf("[spool] itens=%d chamadas=%d fatias=%d max_ticks=%lu drenos=%d conv_no_max=%lu max_conv=%lu\n",
           s_sp.items, s_sp.calls, s_sp.slices, (unsigned long)s_sp.maxTicks, s_sp.drains, (unsigned long)s_sp.convAtMax, (unsigned long)s_sp.maxConv);
    const int v = vbl_count;
    s_sp.items = s_sp.calls = s_sp.slices = s_sp.drains = 0; s_sp.maxTicks = s_sp.maxConv = s_sp.convAtMax = 0; s_sp.lastVbl = v;
}
void d2_spool_set_drain(int on) { s_spDrain = on; }
void d2_spool_note_drain(void) { s_sp.drains++; }
void d2_spool_slice_begin(void) { s_spT0 = C0_COUNT(); s_sp.calls++;
#if D2_LOG
    s_spConv0 = d2_vram_conv_ticks;
#endif
}
void d2_spool_slice_end(int done) { spool_note(done); }
int d2_spool_slice_yield(int done, int force)
{
    if (!D2_SPOOL_SLICE || done == 0 || force || s_spDrain) return 0;
#if defined(D2_STATE_HASH) || defined(D2_SPOOL_DET)
    // (verificacao e medicao A/B: a fatia por tempo de CPU faz um build mais rapido carregar mais por quadro, e o cenario e os carros
    //  aparecem em outros quadros; aqui ela e por numero de itens, igual em qualquer build, para dois builds serem comparaveis)
    if (done < 6) return 0;
#else
    if (C0_COUNT() - s_spT0 < D2_SPOOL_BUDGET_TICKS) return 0;
#endif
    s_sp.slices++;
    spool_note(done);
    return 1;
}

// Espera ate o contador de vblank chegar em 'target' (com saida de seguranca se o VI parar: 100 ms por quadro).
#ifdef D2_DIAG_FRAMEWORK
// diagnostico: trabalho de cada quadro (intervalo entre duas apresentacoes menos o tempo em espera de vblank), histograma a cada 300 quadros
static uint32_t s_fwShow, s_fwWait, s_fwIn; static unsigned s_fwN, s_fwHist[40], s_fwSlow, s_fwSlowNoSp; static uint64_t s_fwSum, s_fwSpSum;
void d2_fw_frame(void)
{
    const uint32_t now = C0_COUNT();
    if (s_fwShow)
    {
        const unsigned us = (unsigned)((now - s_fwShow - s_fwWait) / 47u);   // (46,875 ticks por ms)
        s_fwSum += us; s_fwN++;
        int b = (int)(us / 1000) - 35; if (b < 0) b = 0; if (b > 39) b = 39; s_fwHist[b]++;
        const unsigned sp = s_fwSpool / 47u; s_fwSpSum += sp;
        if (us >= 50000) s_fwSlow++;
        if (us - sp >= 50000) s_fwSlowNoSp++;
        if (s_fwN == 60)
        {
            extern int CameraCnt; char buf[400]; int o = snprintf(buf, sizeof buf, "[quadro] cc=%d media %u us (spool %u), acima de 50 ms %u/60 (sem spool %u), ms:", CameraCnt, (unsigned)(s_fwSum / 60), (unsigned)(s_fwSpSum / 60), s_fwSlow, s_fwSlowNoSp);
            for (int k = 0; k < 40; k++) if (s_fwHist[k]) o += snprintf(buf + o, sizeof buf - o, " %d=%u", k + 35, s_fwHist[k]);
            debugf("%s\n", buf);
            s_fwN = 0; s_fwSum = 0; s_fwSlow = 0; s_fwSlowNoSp = 0; s_fwSpSum = 0; memset(s_fwHist, 0, sizeof s_fwHist);
        }
    }
    s_fwShow = now; s_fwWait = 0; s_fwSpool = 0;
}
#endif
void d2_sys_wait_vbl_until(int target)
{
#ifdef D2_DIAG_FRAMEWORK
    s_fwIn = C0_COUNT();
#endif
    double t0 = d2_sys_now_ms();
    while ((vbl_count - target) < 0)
    {
        d2_audio_pump();
        if (d2_sys_now_ms() - t0 > 100.0 * 4) break;
    }
#ifdef D2_DIAG_FRAMEWORK
    s_fwWait += C0_COUNT() - s_fwIn;
#endif
}

// Mapeia o controle diretamente para as acoes do jogo.
#include <sys/types.h>
typedef struct DUPLICATION DUPLICATION;
typedef struct MAPPING MAPPING;
typedef struct PAD PAD;
#include "../redriver2/src_rebuild/Game/C/pad.h"

#ifdef D2_BENCH_ROUTE
volatile int d2_bench_freeze;           // quadros restantes com a logica parada (foto do harness)
volatile unsigned d2_bench_shot;        // muda a cada ponto de foto; o harness le pelo endereco do mapa
#endif

#ifdef D2_SAMPLE_PROF
// Perfil por amostragem (sem harness): um timer de ~2 kHz guarda o PC interrompido (EPC) por linha de 32 bytes do codigo,
// entre os passos de logica D2_PROF_FROM e D2_PROF_TO; no fim imprime "[prof] <endereco> <amostras>" (entrada de
// tools/hot_layout.py junto com o ELF do mesmo build).
#ifndef D2_PROF_FROM
#define D2_PROF_FROM 100
#endif
#ifndef D2_PROF_TO
#define D2_PROF_TO 1700
#endif
#define SP_BASE 0x80000000u
#define SP_SHIFT 6                                  // linhas de 64 bytes: 40 KB de histograma (a RAM esta no limite)
#define SP_LINES (0x140000u >> SP_SHIFT)
static uint16_t s_spHist[SP_LINES];
static volatile int s_spOn;
static int s_spState;                   // 0 = esperando, 1 = amostrando, 2 = impresso
static unsigned s_spTotal, s_spOut;
static void sp_tick(int ovfl)
{
    (void)ovfl;
    if (!s_spOn) return;
    const uint32_t pc = (uint32_t)C0_EPC() - SP_BASE;
    if (pc >= (SP_LINES << SP_SHIFT)) { s_spOut++; return; }
    uint16_t *c = &s_spHist[pc >> SP_SHIFT];
    if (*c != 0xFFFF) (*c)++;
    s_spTotal++;
}
static void sp_update(void)
{
    extern int CameraCnt;
    if (s_spState == 0 && CameraCnt >= D2_PROF_FROM)
    {
        new_timer(TICKS_FROM_US(500), TF_CONTINUOUS, sp_tick);
        s_spOn = 1; s_spState = 1;
        debugf("[prof] inicio cc=%d\n", CameraCnt);
    }
    else if (s_spState == 1 && CameraCnt >= D2_PROF_TO)
    {
        s_spOn = 0; s_spState = 2;
        debugf("[prof] fim cc=%d amostras=%u fora=%u\n", CameraCnt, s_spTotal, s_spOut);
        for (unsigned i = 0; i < SP_LINES; i++)
            if (s_spHist[i]) debugf("[prof] %08lx %u\n", (unsigned long)(SP_BASE + (i << SP_SHIFT)), (unsigned)s_spHist[i]);
        debugf("[prof] fim_lista\n");
    }
}
#endif
void d2_read_buttons(uint16_t buttons[2])
{
#ifdef D2_SAMPLE_PROF
    sp_update();
#endif
    joypad_poll();
    for (int i = 0; i < 2; i++) {
        joypad_port_t port = i == 0 ? JOYPAD_PORT_1 : JOYPAD_PORT_2;
        buttons[i] = 0;
        if (!joypad_is_connected(port))
            continue;

        joypad_inputs_t in = joypad_get_inputs(port);
        if (in.btn.a)                           buttons[i] |= MPAD_CROSS;
        if (in.btn.b)                           buttons[i] |= MPAD_SQUARE;
        if (in.btn.z)                           buttons[i] |= MPAD_L2;
        if (in.btn.start)                       buttons[i] |= MPAD_START;
        if (in.btn.d_up || in.stick_y > 40)     buttons[i] |= MPAD_D_UP;
        if (in.btn.d_down || in.stick_y < -40)  buttons[i] |= MPAD_D_DOWN;
        if (in.btn.d_left || in.stick_x < -40)  buttons[i] |= MPAD_D_LEFT;
        if (in.btn.d_right || in.stick_x > 40)  buttons[i] |= MPAD_D_RIGHT;
        if (in.btn.l)                           buttons[i] |= MPAD_L1;
        if (in.btn.r)                           buttons[i] |= MPAD_R1;
        if (in.btn.c_up)                        buttons[i] |= MPAD_TRIANGLE;
        if (in.btn.c_down)                      buttons[i] |= MPAD_CIRCLE;
        if (in.btn.c_left)                      buttons[i] |= MPAD_R2;
        if (in.btn.c_right)                     buttons[i] |= MPAD_SELECT;
    }
#ifdef D2_BENCH_FOOT
#ifndef D2_FOOT_AT
#define D2_FOOT_AT 700
#endif
#endif
#ifdef D2_BENCH_ROUTE
    {   // roteiro de medicao preso ao passo de logica (CameraCnt): mesma direcao nos mesmos passos em qualquer build,
        // assim duas ROMs com desempenho diferente percorrem a mesma cena (as entradas do harness ficam so para o menu)
        extern int CameraCnt;
        static int lastCc = -1; static unsigned seed; static int segEnd, turn;
#ifdef D2_BENCH_LOOP
        const int cc = CameraCnt > 30 ? 30 + (CameraCnt - 30) % D2_BENCH_LOOP : CameraCnt;   // o roteiro recomeca a cada volta
        const int ccAbs = CameraCnt;
#else
        const int cc = CameraCnt;
        const int ccAbs = CameraCnt;
#endif
        if (d2_bench_freeze > 0) d2_bench_freeze--;
        if (d2_bench_freeze == 20)
        {   // teste visual sem harness: hash (FNV-1a) do framebuffer exibido no meio da foto; builds com a mesma imagem dao o
            // mesmo valor. As linhas 16..47 ficam de fora (contador de FPS no canto, muda com a velocidade).
            const uint32_t org = (*(volatile uint32_t *)0xA4400004) & 0x00FFFFFF;
            const volatile uint32_t *fb = (const volatile uint32_t *)(0xA0000000u | org);
            uint32_t h = 2166136261u;
            for (int y = 0; y < 240; y++)
            {
                if (y >= 16 && y < 48) continue;
                const volatile uint32_t *row = fb + y * 160;
                for (int x = 0; x < 160; x++) { h ^= row[x]; h *= 16777619u; }
            }
            debugf("[shot] id=%u cc=%d hash=%08lx\n", d2_bench_shot, cc, (unsigned long)h);
#ifdef D2_SHOT_DUMP
            if (d2_bench_shot % 3 == 2)
            {   // diagnostico visual: despeja o quadro exibido (RGBA16, 320x240) em hexadecimal para comparar imagens fora do console
                static const char hx[] = "0123456789abcdef";
                char line[16 + 320 * 4 + 2];
                for (int y = 0; y < 240; y++)
                {
                    int o = snprintf(line, sizeof line, "[fb%u] %03d ", d2_bench_shot, y);
                    const volatile uint16_t *row = (const volatile uint16_t *)(fb + y * 160);
                    for (int x = 0; x < 320; x++) { const uint16_t v = row[x]; line[o++] = hx[v >> 12]; line[o++] = hx[(v >> 8) & 15]; line[o++] = hx[(v >> 4) & 15]; line[o++] = hx[v & 15]; }
                    line[o++] = '\n'; line[o] = 0;
                    debugf("%s", line);
                }
            }
#endif
        }
        { static int lastAbs = -1; if (lastAbs >= 30 && ccAbs > lastAbs && ((ccAbs / 300) != (lastAbs / 300))) { d2_bench_freeze = 40; d2_bench_shot = (unsigned)ccAbs / 300; } lastAbs = ccAbs; }
#ifdef D2_BENCH_IDLE
        // (bancada parada: nenhum botao depois do menu, como um savestate carregado sem ninguem no controle)
        if (cc >= 30) { buttons[0] = 0; buttons[1] = 0; }
        if (cc % 30 == 0 && cc != lastCc) { extern int camera_position[4]; debugf("[cam] cc=%d x=%d y=%d z=%d\n", cc, camera_position[0], camera_position[1], camera_position[2]); }
        if (0)
#else
        if (cc >= 30)
#endif
        {
            if (cc < lastCc || lastCc < 30) { seed = 12345u; segEnd = cc; turn = 0; }
            while (cc >= segEnd) {
                seed = seed * 1103515245u + 12345u;
                const unsigned r = (seed >> 16) & 0x7fff;
                static int side;
                // frente (0) / curta correcao (1,2) / re com volante (3): o carro nao fica preso numa parede
                if (turn == 0) { side++; turn = (side % 3 == 2) ? 3 : ((side & 1) ? 1 : 2); segEnd += turn == 3 ? 36 + (int)(r % 20) : 4 + (int)(r % 5); }
                else { turn = 0; segEnd += 60 + (int)(r % 40); }
            }
            buttons[0] = (turn == 3 ? (MPAD_SQUARE | MPAD_D_RIGHT) : MPAD_CROSS) | (turn == 1 ? MPAD_D_RIGHT : turn == 2 ? MPAD_D_LEFT : 0);
#ifdef D2_BENCH_FOOT
            {   // rota do Tanner a pe: para o carro (sem botoes), sai (cima + triangulo) e anda para frente com curvas, para exercitar o desenho do pedestre jogador
                const int ph = cc - D2_FOOT_AT;
                if (ph >= 0) buttons[0] = ph < 120 ? 0 : (ph < 170 ? (MPAD_D_UP | MPAD_TRIANGLE) : (ph < 230 ? 0 : (MPAD_D_UP | (((ph / 70) & 1) ? MPAD_D_LEFT : MPAD_D_RIGHT))));
            }
#endif
        }
        lastCc = cc;
    }
#endif
}


// ---- Saves (configuracao e progresso): Controller Pak, o memory card do N64. Duas notas: "DRIVER 2 CONFIG" e "DRIVER 2 GAME". Nada fica no cartucho. ----
// Cada nota: { magic, tamanho, soma } + dados. A leitura confere magic e soma; nota invalida = "sem dados salvos".
// Vale o primeiro Controller Pak encontrado, em qualquer das quatro portas.
#include <cpak.h>
#include <cpakfs.h>
#include <errno.h>
#define D2_SAVE_SLOT   8192
#define D2_SAVE_MAGIC  0x44325356u   /* 'D2SV' */
#define D2_PAK         "cpak1:/"
typedef struct { uint32_t magic, size, sum, pad; } d2_save_hdr_t;
static uint8_t d2_save_buf[D2_SAVE_SLOT] __attribute__((aligned(64)));
static const char *d2_save_note(const char *name) { return name[0] == 'c' ? D2_PAK "ND2E.01-DRIVER 2 CONFIG" : D2_PAK "ND2E.01-DRIVER 2 GAME"; }
static uint32_t d2_save_sum(const uint8_t *p, uint32_t n) { uint32_t a = 0x811c9dc5u; while (n--) { a ^= *p++; a *= 16777619u; } return a; }
/* cartao virgem: memoria toda com o mesmo valor. So ele e formatado; cartao com qualquer dado nunca e apagado */
static bool d2_pak_blank(int port)
{
    uint8_t b[256]; int v = -1;
    for (int a = 0; a < 0x500; a += 256)
    {
        if (cpak_read(port, 0, a, b, 256) != 256) return false;
        for (int i = 0; i < 256; i++) { if (v < 0) v = b[i]; if (b[i] != v) return false; }
    }
    return v == 0 || v == 0xFF;
}
static int d2_pak_find(void)
{
    for (int i = 0; i < 4; i++) if (joypad_get_accessory_type((joypad_port_t)i) == JOYPAD_ACCESSORY_TYPE_CONTROLLER_PAK) return i;
    return -1;
}
/* monta o cartao: porta (>= 0) ou -1 */
static int d2_pak_mount(void)
{
    static bool ja; int port = d2_pak_find();
    if (port < 0 && !ja) for (uint32_t t = get_ticks_ms(); port < 0 && get_ticks_ms() - t < 500; ) port = d2_pak_find();   /* logo ao ligar, o acessorio leva alguns quadros para ser reconhecido */
    ja = true;
    if (port < 0) return -1;
    errno = 0;
    if (cpakfs_mount((joypad_port_t)port, D2_PAK) >= 0) return port;
    if (errno == ENODEV && d2_pak_blank(port) && cpakfs_format((joypad_port_t)port, false) >= 0 && cpakfs_mount((joypad_port_t)port, D2_PAK) >= 0) return port;
    return -1;
}
static int d2_pak_get(const char *note, void *dst, int n)
{
    FILE *f = fopen(note, "rb"); int r = 0;
    if (f) { setvbuf(f, NULL, _IONBF, 0); r = (int)fread(dst, 1, n, f); if (ferror(f)) r = 0; fclose(f); }
    return r;
}
/* devolve o tamanho lido (>0) ou 0 se nao ha cartao ou dados validos */
int d2_save_read(const char *name, char *dst, int max)
{
    const int port = d2_pak_mount();
    if (port < 0) return 0;
    const int n = d2_pak_get(d2_save_note(name), d2_save_buf, D2_SAVE_SLOT);
    cpakfs_unmount((joypad_port_t)port);
    const d2_save_hdr_t *h = (const d2_save_hdr_t *)d2_save_buf;
    if (n < (int)sizeof(*h) || h->magic != D2_SAVE_MAGIC || h->size == 0 || h->size > n - sizeof(*h) || (int)h->size > max) return 0;
    if (d2_save_sum(d2_save_buf + sizeof(*h), h->size) != h->sum) return 0;
    memcpy(dst, d2_save_buf + sizeof(*h), h->size);
    return (int)h->size;
}
/* 1 = gravou; 0 = sem cartao, cartao cheio ou com defeito */
int d2_save_write(const char *name, const char *src, int size)
{
    if (size <= 0 || size > (int)(D2_SAVE_SLOT - sizeof(d2_save_hdr_t))) return 0;
    const int port = d2_pak_mount();
    if (port < 0) return 0;
    d2_save_hdr_t *h = (d2_save_hdr_t *)d2_save_buf;
    const int total = size + (int)sizeof(*h); const char *note = d2_save_note(name); int ok = 0;
    memset(h, 0, sizeof(*h));
    memcpy(d2_save_buf + sizeof(*h), src, (size_t)size);
    h->magic = D2_SAVE_MAGIC; h->size = (uint32_t)size; h->sum = d2_save_sum(d2_save_buf + sizeof(*h), (uint32_t)size);
    FILE *f = fopen(note, "wb");
    if (f)
    {
        setvbuf(f, NULL, _IONBF, 0);
        ok = (int)fwrite(d2_save_buf, 1, total, f) == total;
        if (fclose(f)) ok = 0;
        if (!ok) remove(note);
    }
    if (cpakfs_unmount((joypad_port_t)port) < 0) ok = 0;
    return ok;
}

// ---- Arquivos do jogo: o jogo faz fopen("DRIVER2\\DATA\\...") como no PC; aqui viram "rom:/DRIVER2/DATA/..." (DragonFS no cartucho). ----
#include <stdio.h>
#include <string.h>
FILE *d2_fopen(const char *path, const char *mode)
{
    char buf[256];
    size_t n = 0;
    if (!path || !mode) return NULL;
    if (mode[0] != 'r' || strchr(mode, '+')) return NULL; // cartucho e somente leitura (saves: etapa futura)
    if (strncmp(path, "rom:", 4) == 0) return fopen(path, mode);
    memcpy(buf, "rom:/", 5); n = 5;
    while (path[0] == '.' && (path[1] == '/' || path[1] == '\\')) path += 2;
    while (*path == '/' || *path == '\\') path++;
    while (*path && n < sizeof(buf) - 1) { char c = *path++; buf[n++] = (c == '\\') ? '/' : c; }
    buf[n] = 0;
    return fopen(buf, mode);
}

// ---- Diagnostico (ate o renderizador E4 existir): log proprio desenhado na tela (nao usa o console do libdragon) ----
#include <stdio.h>
#include <string.h>
#define D2_LOG_LINES 24
#define D2_LOG_COLS  36
static char log_lines[D2_LOG_LINES][D2_LOG_COLS + 1];
static int log_count;
static char log_cur[D2_LOG_COLS + 1];
static int log_cur_len;
static void log_commit(void)
{
    log_cur[log_cur_len] = 0;
    memcpy(log_lines[log_count % D2_LOG_LINES], log_cur, D2_LOG_COLS + 1);
    log_count++; log_cur_len = 0;
}
void d2_log_push(const char *s)
{
    for (; *s; s++)
    {
        if (*s == '\n') { log_commit(); continue; }
        char c = (*s < 32 || *s > 126) ? '?' : *s;
        if (log_cur_len < D2_LOG_COLS) log_cur[log_cur_len++] = c;
    }
}
extern int d2_rdp_scene_active(void);
extern int d2_rdp_frame_count(void);
extern void d2_rdp_abort_scene(void);
int d2_present_force;                      /* 1 = mostrar o log mesmo com o jogo desenhando (STUB, excecao) */
static int last_frames_seen, last_game_frame_vbl;
/* o jogo apresentou um quadro de verdade (PsyX_EndScene) */
void d2_sys_note_frame(void) { last_present_vbl = vbl_count; }
void d2_sys_present(const char *who)
{
    static int last_vbl = -1, beats;
    if (last_vbl == vbl_count) return;
    last_vbl = vbl_count;
    last_present_vbl = vbl_count;
    int fc = d2_rdp_frame_count();
    if (fc != last_frames_seen) { last_frames_seen = fc; last_game_frame_vbl = vbl_count; }
    if (!d2_present_force)
    {
        if (d2_rdp_scene_active()) return;                          /* quadro do jogo em andamento */
        if (fc > 0) return;                                          /* o jogo ja apresenta quadros proprios: nao cobrir */
    }
    else d2_rdp_abort_scene();
    if (who && (++beats % 120) == 0) { char b[32]; snprintf(b, sizeof b, "[%s] %d\n", who, beats); d2_log_push(b); }
    surface_t *d = display_get();
    graphics_fill_screen(d, 0);
#if D2_LOG   /* ROM de jogar: tela preta, sem o log na tela */
    graphics_set_color(graphics_make_color(255, 255, 255, 255), 0);
    int first = log_count > D2_LOG_LINES ? log_count - D2_LOG_LINES : 0, y = 16;
    for (int n = first; n < log_count; n++, y += 8) graphics_draw_text(d, 24, y, log_lines[n % D2_LOG_LINES]);
    if (log_cur_len) { log_cur[log_cur_len] = 0; graphics_draw_text(d, 24, y, log_cur); }
#endif
    display_show(d);
}

// ---- Vigia de travamento: se o jogo ficar >2 s sem apresentar quadro, desenha (direto no quadro exibido) o PC onde ele esta preso. ----
static void d2_hang_report(void)
{
#if !D2_LOG
    return;   /* ROM de jogar: sem aviso de travamento na tela (videos nao apresentam quadros do jogo) */
#endif
    if (vbl_count - last_present_vbl < 120 || (vbl_count % 30) != 0) return;
    uint32_t epc = (uint32_t)C0_EPC();
    uint32_t org = (*(volatile uint32_t *)0xA4400004) & 0x00FFFFFF;
    surface_t fb = surface_make((void *)(0xA0000000 | org), FMT_RGBA16, 320, 240, 640);
    char buf[48];
    snprintf(buf, sizeof buf, "TRAVADO? EPC=%08lX t=%d", (unsigned long)epc, vbl_count - last_present_vbl);
    graphics_set_color(graphics_make_color(255, 255, 0, 255), graphics_make_color(0, 0, 0, 255));
    graphics_draw_box(&fb, 20, 20, 280, 12, graphics_make_color(0, 0, 0, 255));
    graphics_draw_text(&fb, 24, 22, buf);
    debugf("%s\n", buf);
}

#ifdef D2_DIAG_TROCA
#include <malloc.h>
int d2_diag_troca_nl;
// heap no momento da troca: total usado, arena, livre dentro da arena e o maior bloco que ainda da para alocar (busca binaria)
void d2_heap_report(const char *tag, int missao, int idx)
{
    struct mallinfo mi = mallinfo();
    int lo = 0, hi = 8 << 20;
    while (hi - lo > 1024) { const int mid = (lo + hi) / 2; void *t = malloc((size_t)mid); if (t) { free(t); lo = mid; } else hi = mid; }
    debugf("[troca] %s missao=%d idx=%d usado=%d arena=%d livre_arena=%d blocos_livres=%d maior_bloco=%d\n", tag, missao, idx, (int)mi.uordblks, (int)mi.arena, (int)mi.fordblks, (int)mi.ordblks, lo);
}
#endif

#ifdef D2_STATE_HASH
// Verificacao das otimizacoes (so nas ROMs de medicao): o hash do estado do jogo a cada passo de logica. As faixas sao
// as variaveis estaticas de Game/C, menos o que anda pelo relogio e nao pela logica (tools/state_ranges.py le o .map e
// grava rom:/statehash.bin); palavras com cara de endereco de RAM ficam de fora, porque mudam legitimamente quando os
// dados trocam de lugar. Com -DD2_STATE_OBJS, tambem um hash por arquivo do jogo a cada passo, para achar o que divergiu.
#include <stdio.h>
// 0xBC/0xBE = FT4; 0xC0..0xDF = tile/sprite (0x60..0x7F); 0x80..0x9F = linhas (0x40..0x5F); 0xF0..0xFF = G3/G4/GT4 e 0xE8/0xEA = F4 (0x30..0x3F, 0x28/0x2A)
static unsigned char s_fold[256];
static inline unsigned d2_fold_code(unsigned b) { return s_fold[b]; }
static void d2_fold_init(void)
{
    for (unsigned b = 0; b < 256; b++)
    {
        unsigned o = b;
        if (b == 0xBCu || b == 0xBEu) o = b - 0x90u;
        else if (b >= 0xC0u && b <= 0xDFu) o = b - 0x60u;
        else if (b >= 0x80u && b <= 0x9Fu) o = b - 0x40u;
        else if (b >= 0xA8u && b <= 0xAFu) o = b - 0x88u;
        else if (b >= 0xF0u || b == 0xE8u || b == 0xEAu) o = b - 0xC0u;
        s_fold[b] = (unsigned char)o;
    }
}
void d2_state_hash(void)
{
    extern int CameraCnt;
    static unsigned (*ranges)[3]; static int nranges = -1, last = -1;
    if (nranges < 0) {
        nranges = 0; d2_fold_init();
        FILE *f = fopen("rom:/statehash.bin", "rb");
        if (f) { fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
                 ranges = malloc(n); nranges = (int)(fread(ranges, 1, n, f) / 12); fclose(f); }
        debugf("[STATE] faixas=%d\n", nranges);
    }
    if (CameraCnt == last) return;
    last = CameraCnt;
    unsigned h = 2166136261u, ho = 2166136261u;
    for (int r = 0; r < nranges; r++) {
        const unsigned *w = (const unsigned *)(uintptr_t)(ranges[r][0] & ~3u);
        for (unsigned i = 0, n = (ranges[r][1] + 3) / 4; i < n; i++) {
            unsigned v = w[i];
            if (v - 0x80000000u < 0x800000u) v = 0;
            v = (v & 0xFFFFFF00u) | d2_fold_code(v & 0xFFu);   // codigos proprios do port (D2-B4..B6) valem como o comando do PS1 equivalente, no byte baixo do pacote ou no alto da palavra de cor
            v = (v & 0x00FFFFFFu) | (d2_fold_code(v >> 24) << 24);
            h = (h ^ v) * 16777619u;
            ho = (ho ^ v) * 16777619u;
        }
#ifdef D2_STATE_SYMS_TO
        if (CameraCnt >= D2_STATE_SYMS_FROM && CameraCnt <= D2_STATE_SYMS_TO) {
            unsigned hs = 2166136261u;
            for (unsigned i = 0, n = (ranges[r][1] + 3) / 4; i < n; i++) { unsigned v = w[i]; if (v - 0x80000000u < 0x800000u) v = 0; hs = (hs ^ v) * 16777619u; }
            debugf("[SYM] %d %d %08x\n", CameraCnt, r, hs);
        }
#endif
#ifdef D2_STATE_OBJS
        if (r + 1 == nranges || ranges[r + 1][2] != ranges[r][2]) { debugf("[OBJ] %d %u %08x\n", CameraCnt, ranges[r][2], ho); ho = 2166136261u; }
#endif
    }
    debugf("[STATE] cc=%d h=%08x\n", CameraCnt, h);
}
#endif

