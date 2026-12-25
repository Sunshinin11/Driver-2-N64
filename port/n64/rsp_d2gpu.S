#include <rsp_queue.inc>

    .data

    RSPQ_BeginOverlayHeader
        RSPQ_DefineCommand D2G_Cmd_SetOffset,    8   # 0
        RSPQ_DefineCommand D2G_Cmd_SetAlpha,     8   # 1
        RSPQ_DefineCommand D2G_Cmd_PolyF3,       16  # 2
        RSPQ_DefineCommand D2G_Cmd_PolyF4,       20  # 3
        RSPQ_DefineCommand D2G_Cmd_Resync,       16  # 4
        RSPQ_DefineCommand D2G_Cmd_Bind,         16  # 5
        RSPQ_DefineCommand D2G_Cmd_DrawEnd,      4   # 6
        RSPQ_DefineCommand D2G_Cmd_PolyFT4W,     36  # 7
        RSPQ_DefineCommand D2G_Cmd_PolyGT3W,     36  # 8
        RSPQ_DefineCommand D2G_Cmd_GroundW,      60  # 9
#ifdef D2_ZBUFFER
        RSPQ_DefineCommand D2G_Cmd_PolyGT3Z,     56  # 10
#else
        RSPQ_DefineCommand D2G_Cmd_SplitW,       48  # 10
#endif
        RSPQ_DefineCommand D2G_Cmd_SetBias,      8   # 11
#ifdef D2_ZBUFFER
        RSPQ_DefineCommand D2G_Cmd_SetFog,       8   # 12
#endif
    RSPQ_EndOverlayHeader

    RSPQ_BeginSavedState
D2G_OUTPUT_OFFSET:  .byte 0
D2G_ALPHA:          .byte 0xFF
                    .align 1
D2G_OFX:            .short 0
D2G_OFY:            .short 0
D2G_TEX_OU:         .short 0
D2G_TEX_OV:         .short 0
                    .align 2
D2G_FOG:            .word 0                  # nevoa: fim (16 bits altos) e deslocamento: alfa = (fim - profundidade) * 1,5 >> deslocamento, 0..255
D2G_ST_BIAS:        .word 0                  # soma em S e T (16 = meio texel: sprites amostram o centro do texel)
                    .align 3
# Estado de textura mantido pelo RSP (comandos *W): janela na TMEM, imagem de textura, bancos de paleta 1..8
D2G_PAL_KEYS:       .half 0,0,0,0,0,0,0,0     # CLUT de cada banco (0 = vazio)
D2G_PAL_BASE:       .word 0                   # tabela de paletas RGBA16 (32 bytes por CLUT), endereco fisico
D2G_IMG_L:          .word 0                   # VRAM x < 512
D2G_IMG_R:          .word 0                   # VRAM x >= 512
D2G_IMG_CUR:        .word 0                   # imagem de textura ativa (0 = outra)
D2G_W_PAGE:         .byte 0xFF                # pagina da janela (0xFF = invalida)
D2G_W_U0:           .byte 0
D2G_W_V0:           .byte 0
D2G_PAL_CUR:        .byte 0                   # banco no TILE0 (0 = desconhecido)
D2G_PAL_NEXT:       .byte 0
                    .align 3
    RSPQ_EndSavedState

    .data
    .align 4
    # Vertices no formato de RDPQ_Triangle (rsp_rdpq_tri.inc): XY s13.2, Z/flags (0x3F = dentro), RGBA, ST s10.5, W, 1/W
D2G_VTX_BUFFER:
    .word 0, 0x003F, 0, 0, 0x00010000, 0x00010000, 0, 0
    .word 0, 0x003F, 0, 0, 0x00010000, 0x00010000, 0, 0
    .word 0, 0x003F, 0, 0, 0x00010000, 0x00010000, 0, 0
    .word 0, 0x003F, 0, 0, 0x00010000, 0x00010000, 0, 0
    # chao: buffer proprio (W e 1/W variam por vertice; o buffer acima fica com W = 1/W = 1,0 para os outros comandos)
D2G_VTX_GROUND:
    .word 0, 0x003F, 0, 0, 0x00010000, 0x00010000, 0, 0
    .word 0, 0x003F, 0, 0, 0x00010000, 0x00010000, 0, 0
    .word 0, 0x003F, 0, 0, 0x00010000, 0x00010000, 0, 0
    .word 0, 0x003F, 0, 0, 0x00010000, 0x00010000, 0, 0

    # divisao de quads grandes (D2G_Cmd_SplitW): fracao da celula atual; FT < 0 = nenhuma divisao em andamento
D2G_SPL_FT:         .half -1
D2G_SPL_FS:         .half 0
                    .align 2
D2G_RET:            .word 0

    .bss
    .align 4
D2G_SPL_XY:         .ds.b 32
D2G_SPL_B:          .ds.b 16
D2G_OUTPUT_BUFFER:  .ds.b 0xB0 * 2

    .text

    #############################################################
    # D2G_Cmd_SetOffset (Command 0, size 8)
    # a1: [31..16: ofx] [15..0: ofy]
    #############################################################
    .func D2G_Cmd_SetOffset
D2G_Cmd_SetOffset:
    sra t0, a1, 16
    sh t0, %lo(D2G_OFX)
    jr ra
    sh a1, %lo(D2G_OFY)
    .endfunc

    #############################################################
    # D2G_Cmd_DrawEnd (Command 6, size 4)
    # Flush pending async triangle DMA and update DP_END.
    #############################################################
    .func D2G_Cmd_DrawEnd
D2G_Cmd_DrawEnd:
    sb zero, %lo(D2G_OUTPUT_OFFSET)
    j RDPQ_Triangle_Send_End
    nop
    .endfunc

    #############################################################
    # D2G_Cmd_SetAlpha (Command 10, size 8)
    # a1: alfa (0..255) usado pelos proximos quads FT4
    #############################################################
    .func D2G_Cmd_SetAlpha
D2G_Cmd_SetAlpha:
    jr ra
    sb a1, %lo(D2G_ALPHA)
    .endfunc

    .func D2G_Cmd_SetBias
D2G_Cmd_SetBias:
    jr ra
    sw a1, %lo(D2G_ST_BIAS)
    .endfunc

#ifdef D2_ZBUFFER
    .func D2G_Cmd_SetFog
D2G_Cmd_SetFog:
    jr ra
    sw a1, %lo(D2G_FOG)
    .endfunc
#endif

    #############################################################
    # Sub-rotinas de vertice (s4 = vertice de destino; usam t8/t9)
    #
    # D2G_PutXY: a0 = (x << 16) | (y & 0xFFFF) -> XY s13.2 com o offset (t1 = ofx, t2 = ofy)
    # D2G_PutST: a0 = (u << 8) | v (16 bits baixos) -> ST s10.5 relativo a origem da janela (s5 = ou, s6 = ov)
    #############################################################
    .func D2G_PutXY
D2G_PutXY:
    sra t8, a0, 16
    add t8, t8, t1
    sll t8, t8, 18
    sll t9, a0, 16
    sra t9, t9, 16
    add t9, t9, t2
    sll t9, t9, 2
    andi t9, t9, 0xFFFF
    or t8, t8, t9
    jr ra
    sw t8, 0x00(s4)
    .endfunc

    .func D2G_PutST
D2G_PutST:
    srl t8, a0, 8
    andi t8, t8, 0xFF
    sub t8, t8, s5
    sll t8, t8, 21
    andi t9, a0, 0xFF
    sub t9, t9, s6
    sll t9, t9, 5
    andi t9, t9, 0xFFFF          # T pode ser negativo: sem a mascara o sinal apagava o S
    or t8, t8, t9
    lw t9, %lo(D2G_ST_BIAS)
    add t8, t8, t9
    jr ra
    sw t8, 0x0C(s4)
    .endfunc

    #############################################################
    # D2G_FillQuad: 4 vertices em s4 (cor t0; XY a1, a2, a3, t6; UV t5 = uv0 uv1, t4 = uv2 uv3)
    # Carrega offset e origem da textura. Usa t7 para o retorno; devolve s4 intacto.
    #############################################################
    .func D2G_FillQuad
D2G_FillQuad:
    move t7, ra
    lh t1, %lo(D2G_OFX)
    lh t2, %lo(D2G_OFY)
    lh s5, %lo(D2G_TEX_OU)
    lh s6, %lo(D2G_TEX_OV)
    sw t0, 0x08(s4)
    sw t0, 0x28(s4)
    sw t0, 0x48(s4)
    sw t0, 0x68(s4)
    jal D2G_PutXY
    move a0, a1
    jal D2G_PutST
    srl a0, t5, 16
    addiu s4, s4, 0x20
    jal D2G_PutXY
    move a0, a2
    jal D2G_PutST
    andi a0, t5, 0xFFFF
    addiu s4, s4, 0x20
    jal D2G_PutXY
    move a0, a3
    jal D2G_PutST
    srl a0, t4, 16
    addiu s4, s4, 0x20
    jal D2G_PutXY
    move a0, t6
    jal D2G_PutST
    andi a0, t4, 0xFFFF
    # Fecha frestas: v1 quartos de pixel (0 = nada) para a direita e para baixo, as bordas que o RDP nao pinta. Pecas vizinhas do cenario
    # arredondam os cantos cada uma por si e, onde uma borda encosta em duas menores, sobrava um fio de 1 pixel mostrando o ceu.
    # Cada canto compara so com o canto oposto, por eixo: assim duas pecas que dividem um canto o movem do mesmo jeito.
    addiu s4, s4, -0x60
    mtc2 v1, $v20.e0
    llv $v16.e0, 0x00,s4
    llv $v17.e0, 0x20,s4
    llv $v18.e0, 0x40,s4
    llv $v19.e0, 0x60,s4
    vsubc $v21, $v16, $v19       # v0 - v3
    vsubc $v22, $v17, $v18       # v1 - v2
    vch $v21, $v21, $v20.e0      # limita a +-v1
    vch $v22, $v22, $v20.e0
    vge $v23, $v21, vzero
    vge $v24, $v22, vzero
    vaddc $v16, $v16, $v23
    vaddc $v17, $v17, $v24
    vsubc $v23, $v23, $v21
    vsubc $v24, $v24, $v22
    vaddc $v19, $v19, $v23
    vaddc $v18, $v18, $v24
    slv $v16.e0, 0x00,s4
    slv $v17.e0, 0x20,s4
    slv $v18.e0, 0x40,s4
    jr t7
    slv $v19.e0, 0x60,s4
    .endfunc

    #############################################################
    # D2G_QuadBind: parte comum de PolyFT4W e GroundW. s2 = inicio do comando, v0 / s1 = modos do Bind. Prende a textura e carrega
    # t0 = cor, a1 a2 a3 t6 = XY, t5 t4 = UV, v1 = pagina (bit 14 = peca do cenario)
    #############################################################
    .func D2G_QuadBind
D2G_QuadBind:
    sw ra, %lo(D2G_RET)
    lhu t0, 26(s2)
    lhu a3, 34(s2)
    lhu a1, 18(s2)
    lhu a2, 10(s2)
    sll t0, t0, 16
    jal D2G_Bind
    or a3, a3, t0
    lw ra, %lo(D2G_RET)
    lw t0, 0(s2)
    lw a1, 4(s2)
    lw a2, 12(s2)
    lw a3, 20(s2)
    lw t6, 28(s2)
    lhu t5, 8(s2)
    lhu t1, 16(s2)
    lhu t4, 24(s2)
    lhu t2, 32(s2)
    lhu v1, 18(s2)
    sll t0, t0, 8
    sll t5, t5, 16
    or t5, t5, t1
    sll t4, t4, 16
    jr ra
    or t4, t4, t2
    .endfunc

    #############################################################
    # Envio: s7 = comando do triangulo (0x0C00 cor, 0x0E00 cor + textura), s4 = vertices
    # D2G_SendTri: triangulo 0-1-2    D2G_SendQuad: triangulos 0-1-2 mais 1-3-2
    # RDPQ_Triangle_Send_Async preserva s4/s7 (usa t0-t6, a0-a3, s3, v0, fp).
    #############################################################
    .func D2G_SendOne
D2G_SendOne:
    move s2, ra
    lbu t7, %lo(D2G_OUTPUT_OFFSET)
    li sp, %lo(RSPQ_Loop)
    move a0, s7
    move a1, s4
    li v0, 2
    jal RDPQ_Triangle_Send_Async
    addi s3, t7, %lo(D2G_OUTPUT_BUFFER)
    xor t7, 0xB0
    jr s2
    sb t7, %lo(D2G_OUTPUT_OFFSET)
    .endfunc

    .func D2G_SendQuad
D2G_SendQuad:
    addiu a2, s4, 0x20
    jal D2G_SendOne
    addiu a3, s4, 0x40
    addiu s4, s4, 0x20          # segundo triangulo: (1, 3, 2) = s4+0x20, s4+0x60, s4+0x40
    addiu a2, s4, 0x40
    j D2G_SendTri2
    addiu a3, s4, 0x20
    .endfunc

    .func D2G_SendTri
D2G_SendTri:
    addiu a2, s4, 0x20
    addiu a3, s4, 0x40
D2G_SendTri2:
    jal D2G_SendOne
    nop
#ifndef D2_ZBUFFER
    lh t1, %lo(D2G_SPL_FT)
    bgez t1, D2G_SplitNext
    nop
#endif
    j RSPQ_Loop
    nop
    .endfunc

    #############################################################
    # D2G_Cmd_PolyF3 (Command 2, size 16)
    # a0: [CMD][RRGGBB]; a1..a3: (x << 16) | (y & 0xFFFF)
    #############################################################
    .func D2G_Cmd_PolyF3
D2G_Cmd_PolyF3:
    sll t0, a0, 8
    ori t0, t0, 0xFF
    lh t1, %lo(D2G_OFX)
    lh t2, %lo(D2G_OFY)
    li s4, %lo(D2G_VTX_BUFFER)
    sw t0, 0x08(s4)
    sw t0, 0x28(s4)
    sw t0, 0x48(s4)
    jal D2G_PutXY
    move a0, a1
    addiu s4, s4, 0x20
    jal D2G_PutXY
    move a0, a2
    addiu s4, s4, 0x20
    jal D2G_PutXY
    move a0, a3
    addiu s4, s4, -0x40
    j D2G_SendTri
    li s7, 0x0C00
    .endfunc

    #############################################################
    # D2G_Cmd_PolyF4 (Command 3, size 20)
    # a0: [CMD][RRGGBB]; a1..a3, word 4: XY dos vertices 0..3 (ST nao e usado: triangulo sem textura)
    #############################################################
    .func D2G_Cmd_PolyF4
D2G_Cmd_PolyF4:
    lw t6, CMD_ADDR(16, 20)
    sll t0, a0, 8
    ori t0, t0, 0xFF
    li v1, 0
    jal D2G_FillQuad
    li s4, %lo(D2G_VTX_BUFFER)
    j D2G_SendQuad
    li s7, 0x0C00
    .endfunc

    .func D2G_GT3Body
D2G_GT3Body:
    sll s1, t6, 8
    ori s1, s1, 0xFF
    sll s2, v1, 8
    ori s2, s2, 0xFF
    sll t0, a0, 8
    ori t0, t0, 0xFF
    li v1, 0
    jal D2G_FillQuad             # (o 4o vertice nao e usado)
    li s4, %lo(D2G_VTX_BUFFER)
    sw s1, 0x28(s4)
    sw s2, 0x48(s4)
    j D2G_SendTri
    li s7, 0x0E00
    .endfunc


    #############################################################
    # Comandos *W: o RSP decide janela de textura, imagem, banco de paleta e perspectiva. A CPU manda o pacote do poligono
    # como ele esta na RAM (XY e UV sem conversao) mais os limites de UV.
    #
    # D2G_Cmd_Resync (14, 16 bytes): a0 bit 0 = esquece as paletas; a1 = tabela de paletas; a2 = VRAM esquerda; a3 = direita
    # A CPU mexeu em TILE0/TMEM/imagem de textura desde o ultimo comando *W: a janela e os descritores sao refeitos.
    #############################################################
    .func D2G_Cmd_Resync
D2G_Cmd_Resync:
    andi t0, a0, 1
    sw a1, %lo(D2G_PAL_BASE)
    sw a2, %lo(D2G_IMG_L)
    sw a3, %lo(D2G_IMG_R)
    sw zero, %lo(D2G_IMG_CUR)
    li t1, 0xFF
    sb t1, %lo(D2G_W_PAGE)
    beqz t0, JrRa
    sb zero, %lo(D2G_PAL_CUR)
    sw zero, %lo(D2G_PAL_KEYS) + 0
    sw zero, %lo(D2G_PAL_KEYS) + 4
    sw zero, %lo(D2G_PAL_KEYS) + 8
    jr ra
    sw zero, %lo(D2G_PAL_KEYS) + 12
    .endfunc

    #############################################################
    # D2G_WinAxis: t8 = inicio do UV, t9 = extensao -> v1 = origem da janela de 64 texels (mesma regra de upload_win)
    #############################################################
    .func D2G_WinAxis
D2G_WinAxis:
    andi v1, t8, 0xE0            # grade de 32 texels, se o quad couber
    add t3, t8, t9               # fim
    addi t4, v1, 64
    bgt t3, t4, 1f
    addi t4, t4, -256
    blez t4, JrRa
    nop
1:  srl v1, t9, 1                # centralizada e alinhada a 16
    add v1, v1, t8
    addi v1, v1, -32
    bgez v1, 2f
    addi t4, v1, -192
    li v1, 0
    li t4, -1
2:  blez t4, 3f
    nop
    li v1, 192
3:  andi v1, v1, 0xF0
    bge t8, v1, 4f
    nop
    andi v1, t8, 0xF0
4:  addi t4, v1, 64
    ble t3, t4, 5f
    addi t4, t3, -49             # (fim - 64 + 15)
    andi v1, t4, 0x1F0
5:  addi t4, v1, -192
    blez t4, JrRa
    nop
    jr ra
    li v1, 192
    .endfunc

    #############################################################
    # D2G_Bind: a1 = pagina (0..31), a2 = CLUT, a3 = umin | vmin | largura | altura, v0 = bit de perspectiva do SOM (0 ou 1 << 19)
    # Monta de uma vez os comandos que faltam (perspectiva, paleta, janela, descritor) e envia num unico DMA. Sem nada a mudar, so compara.
    #############################################################
    .func D2G_Bind
D2G_Bind:
    move s7, ra
    andi a1, a1, 31
    li s0, %lo(RDPQ_CMD_STAGING)
    li fp, 0                     # fp = 1 depois dos SYNCs deste lote

    # --- paleta: procura o CLUT nos 8 bancos de uma vez
    li t0, %lo(D2G_PAL_KEYS)
    lqv $v01, 0,t0
    mtc2 a2, $v02.e0
    vaddc $v04, vzero, vzero     # zera VCO (o VEQ usa)
    veq $v03, $v01, $v02.e0
    cfc2 t1, COP2_CTRL_VCC
    andi t1, 0xFF
    beqz t1, D2G_PalMiss
    li t2, 1
2:  andi t3, t1, 1
    bnez t3, D2G_PalOk
    srl t1, t1, 1
    b 2b
    addi t2, 1
D2G_PalMiss:
    lbu t3, %lo(D2G_PAL_NEXT)
    addi t2, t3, 1               # banco = 1..8
    andi t4, t2, 7
    sb t4, %lo(D2G_PAL_NEXT)
    sll t4, t3, 1
    sh a2, %lo(D2G_PAL_KEYS)(t4)
    jal D2G_Syncs
    sw zero, %lo(D2G_IMG_CUR)
    lw t0, %lo(D2G_PAL_BASE)
    addi t1, a2, -1
    sll t1, t1, 5
    add t0, t0, t1
    lui t1, 0x3D10               # SET_TEX_IMAGE RGBA16, largura 16
    ori t1, t1, 0x000F
    sw t1, 0x00(s0)
    sw t0, 0x04(s0)
    lui t1, 0x3580               # SET_TILE 7, I4, TMEM 0x100 + banco * 16
    ori t1, t1, 0x4300
    sll t0, t2, 4
    or t1, t1, t0
    sw t1, 0x08(s0)
    lui t1, 0x0708
    ori t1, t1, 0x0200
    sw t1, 0x0C(s0)
    lui t1, 0x3000               # LOAD_TLUT 7, 0..15
    sw t1, 0x10(s0)
    lui t1, 0x0703
    ori t1, t1, 0xC000
    sw t1, 0x14(s0)
    lui t1, 0x2700               # SYNC_PIPE: a imagem de textura pode mudar de novo neste lote
    sw t1, 0x18(s0)
    sw zero, 0x1C(s0)
    addi s0, 0x20
D2G_PalOk:
    lbu t0, %lo(D2G_PAL_CUR)
    beq t0, t2, 3f
    nop
    jal D2G_Syncs
    sb t2, %lo(D2G_PAL_CUR)
    lui t0, 0x3540               # SET_TILE TILE0 CI4, linha 32 bytes, paleta = banco
    ori t0, t0, 0x0800
    sw t0, 0x00(s0)
    sll t0, t2, 20
    sw t0, 0x04(s0)
    addi s0, 8
3:
    # --- janela
    srl t8, a3, 24               # umin
    srl t5, a3, 16
    andi t5, 0xFF                # vmin
    srl t9, a3, 8
    andi t9, 0xFF                # largura
    andi t6, a3, 0xFF            # altura
    lbu t0, %lo(D2G_W_PAGE)
    lbu t1, %lo(D2G_W_U0)
    lbu t2, %lo(D2G_W_V0)
    bne t0, a1, D2G_WinMiss
    sub t1, t8, t1
    bltz t1, D2G_WinMiss
    add t1, t9
    addi t1, -64
    bgtz t1, D2G_WinMiss
    sub t2, t5, t2
    bltz t2, D2G_WinMiss
    add t2, t6
    addi t2, -64
    blez t2, D2G_BindEnd
    nop
D2G_WinMiss:
    jal D2G_WinAxis
    sb a1, %lo(D2G_W_PAGE)
    sb v1, %lo(D2G_W_U0)
    sh v1, %lo(D2G_TEX_OU)
    move t8, t5
    move t9, t6
    jal D2G_WinAxis
    srl s5, v1, 1                # deslocamento da janela em bytes
    sb v1, %lo(D2G_W_V0)
    sh v1, %lo(D2G_TEX_OV)
    andi t0, a1, 7
    sll t0, t0, 7
    add s5, s5, t0               # coluna em bytes dentro da metade
    andi t0, a1, 16
    sll t0, t0, 4
    add s6, v1, t0               # linha
    andi t0, a1, 8
    beqz t0, 4f
    lw t1, %lo(D2G_IMG_L)
    lw t1, %lo(D2G_IMG_R)
    andi t0, s5, 0x200           # a imagem comeca no byte 0 ou 512 da linha (coordenada de carga < 1024)
    add t1, t1, t0
    sub s5, s5, t0
4:  jal D2G_Syncs
    lw t0, %lo(D2G_IMG_CUR)
    beq t0, t1, 5f
    lui t2, 0x3D88               # SET_TEX_IMAGE I8, 1024 bytes por linha
    ori t2, t2, 0x03FF
    sw t2, 0x00(s0)
    sw t1, 0x04(s0)
    addi s0, 8
    sw t1, %lo(D2G_IMG_CUR)
5:  sll t0, s5, 14               # LOAD_TILE TILE6: (x * 4) << 12 | y * 4
    sll t1, s6, 2
    or t0, t0, t1
    lui t2, 0x3400
    or t2, t2, t0
    sw t2, 0x00(s0)
    lui t2, 0x0607               # TILE6, (x + 32) * 4 - 4, (y + 64) * 4 - 4  = soma de 124 << 12 e 252
    ori t2, t2, 0xC0FC
    add t2, t2, t0
    sw t2, 0x04(s0)
    addi s0, 8
D2G_BindEnd:
#ifdef D2_ZBUFFER
    # --- perspectiva (v0) e Z (s1: 0 = sem Z, 0x20 = so grava, 0x30 = testa e grava). A nevoa (FORCE_BLEND, 0x4000: cor * alfa do
    # vertice + cor da nevoa * resto, sem ler a tela) liga e desliga junto com o Z; os modos transparentes nunca ligam o Z e ficam como estao
    # O anti-aliasing (cobertura parcial nas bordas, sem ler a tela) vai junto: so pista, predios e carros
    lw t0, %lo(RDPQ_OTHER_MODES)
    lw t1, %lo(RDPQ_OTHER_MODES) + 4
    lui t3, 0x0008
    and t2, t0, t3
    xor t4, t1, s1
    bne t2, v0, 7f
    andi t4, t4, 0x30
    beqz t4, 6f
7:  or t0, t0, t3
    xor t0, t0, t3
    or t0, t0, v0
    xor t1, t1, t4
    andi t4, t4, 0x20
    beqz t4, 8f
    nop
    xori t1, t1, 0x4308          # FORCE_BLEND, AA_ENABLE e cobertura ZAP <-> WRAP
8:
    jal D2G_Syncs
    sw t0, %lo(RDPQ_OTHER_MODES)
    sw t1, %lo(RDPQ_OTHER_MODES) + 4
    sw t0, 0x00(s0)
    li t2, 0xEF
    sb t2, 0x00(s0)
    sw t1, 0x04(s0)
    addi s0, 8
#else
    # --- perspectiva
    lw t0, %lo(RDPQ_OTHER_MODES)
    lui t1, 0x0008
    and t2, t0, t1
    beq t2, v0, 6f
    xor t0, t0, t1
    jal D2G_Syncs
    sw t0, %lo(RDPQ_OTHER_MODES)
    lw t1, %lo(RDPQ_OTHER_MODES) + 4
    sw t0, 0x00(s0)
    li t2, 0xEF
    sb t2, 0x00(s0)
    sw t1, 0x04(s0)
    addi s0, 8
#endif
6:
    li t0, %lo(RDPQ_CMD_STAGING)
    beq s0, t0, D2G_BindRet
    move s3, s0
    # triangulo anterior: espera o DMA e avisa o RDP antes de acrescentar comandos
1:  mfc0 t0, COP0_DMA_BUSY
    bnez t0, 1b
    sb zero, %lo(D2G_OUTPUT_OFFSET)
    jal RSPQCmd_RdpAppendBuffer
    lw a0, %lo(RDPQ_CURRENT)
    jal RDPQ_Send
    li s4, %lo(RDPQ_CMD_STAGING)
D2G_BindRet:
    jr s7
    nop
    .endfunc

    # SYNC_PIPE + SYNC_TILE + SYNC_LOAD, uma vez por lote (usa t7)
    .func D2G_Syncs
D2G_Syncs:
    bnez fp, JrRa
    lui t7, 0x2700
    sw t7, 0x00(s0)
    sw zero, 0x04(s0)
    lui t7, 0x2800
    sw t7, 0x08(s0)
    sw zero, 0x0C(s0)
    lui t7, 0x2600
    sw t7, 0x10(s0)
    sw zero, 0x14(s0)
    li fp, 1
    jr ra
    addi s0, 0x18
    .endfunc

    #############################################################
    # D2G_Cmd_Bind (5, 16 bytes): textura para triangulos montados pela CPU. a0 bit 0 = recarrega a janela (a CPU calcula o ST e
    # precisa da origem canonica); a1 = pagina; a2 = CLUT; a3 = limites de UV
    #############################################################
    .func D2G_Cmd_Bind
D2G_Cmd_Bind:
    andi t0, a0, 1
    beqz t0, 1f
    li t1, 0xFF
    sb t1, %lo(D2G_W_PAGE)
1:
#ifdef D2_ZBUFFER
    li s1, 0
#endif
    jal D2G_Bind
    li v0, 0
    j RSPQ_Loop
    nop
    .endfunc

    #############################################################
    # D2G_Cmd_PolyFT4W (15, 36 bytes): w0 cor; w1 xy0; w2 uv0|clut; w3 xy1; w4 uv1|tpage; w5 xy2; w6 uv2|umin,vmin; w7 xy3; w8 uv3|larg,alt
    #############################################################
    .func D2G_Cmd_PolyFT4W
D2G_Cmd_PolyFT4W:
#ifdef D2_ZBUFFER
    li s1, 0
#endif
    li v0, 0
    jal D2G_QuadBind
    addiu s2, rspq_dmem_buf_ptr, %lo(RSPQ_DMEM_BUFFER) - 36
D2G_FT4Tail:
    lbu s3, %lo(D2G_ALPHA)       # 0xFF para quads opacos
    srl v1, v1, 12               # peca do cenario: 4 = um pixel para fora
    or t0, t0, s3
    jal D2G_FillQuad
    li s4, %lo(D2G_VTX_BUFFER)
    j D2G_SendQuad
    li s7, 0x0E00
    .endfunc

    #############################################################
    # D2G_Cmd_PolyGT3W (16, 36 bytes): w0 cor0; w1 xy0; w2 uv0|clut; w3 larg|cor1; w4 xy1; w5 uv1|tpage; w6 alt|cor2; w7 xy2; w8 uv2|umin,vmin
    #############################################################
    .func D2G_Cmd_PolyGT3W
D2G_Cmd_PolyGT3W:
#ifdef D2_ZBUFFER
    li s1, 0
#endif
    li v0, 0
    lhu a3, CMD_ADDR(34, 36)
    lbu t0, CMD_ADDR(12, 36)
    lbu t1, CMD_ADDR(24, 36)
    lhu a1, CMD_ADDR(22, 36)
    lhu a2, CMD_ADDR(10, 36)
    sll a3, a3, 16
    sll t0, t0, 8
    or a3, a3, t0
    jal D2G_Bind
    or a3, a3, t1
    lw a0, CMD_ADDR(0, 36)
    lw a1, CMD_ADDR(4, 36)
    lw a2, CMD_ADDR(16, 36)
    lw a3, CMD_ADDR(28, 36)
    lw t6, CMD_ADDR(12, 36)
    lw v1, CMD_ADDR(24, 36)
    lhu t5, CMD_ADDR(8, 36)
    lhu t1, CMD_ADDR(20, 36)
    lw t4, CMD_ADDR(32, 36)
    sll t5, t5, 16
    j D2G_GT3Body
    or t5, t5, t1
    .endfunc

    #############################################################
    # D2G_Cmd_GroundW (17, 60 bytes): quad do chao com perspectiva. w0..w8 como no PolyFT4W; w9..w12 1/W (s16.16); w13, w14 profundidades
    #############################################################
    .func D2G_Cmd_GroundW
D2G_Cmd_GroundW:
    lui v0, 0x0008
#ifdef D2_ZBUFFER
    lhu s1, CMD_ADDR(18, 60)
    srl s1, s1, 11               # bit 15 da pagina = chao: grava sem testar (faixas e remendos sao coplanares)
    andi s1, s1, 0x10
    xori s1, s1, 0x30
#endif
    jal D2G_QuadBind
    addiu s2, rspq_dmem_buf_ptr, %lo(RSPQ_DMEM_BUFFER) - 60
    ori t0, t0, 0xFF
    li v1, 4                     # chao: sempre peca do cenario
    jal D2G_FillQuad
    li s4, %lo(D2G_VTX_GROUND)
    addiu t5, rspq_dmem_buf_ptr, %lo(RSPQ_DMEM_BUFFER) + 36 - 60    # 1/W do vertice 0
    addiu t3, rspq_dmem_buf_ptr, %lo(RSPQ_DMEM_BUFFER) + 52 - 60    # profundidade do vertice 0
    move t6, s4
    addiu t4, s4, 0x80
D2G_DepthLoop:
#ifdef D2_ZBUFFER
    lhu t0, %lo(D2G_FOG)
    lbu t1, %lo(D2G_FOG) + 3
#endif
1:  lw t8, 0(t5)
    lhu t9, 0(t3)
    sw t8, 0x14(t6)
#ifdef D2_ZBUFFER
    sll t7, t8, 1                # Z = 32767 - 24 * (65536 / d): 1/d e linear na tela, como o RDP interpola. 1/W vem com 8 bits a mais (W = d / 256)
    add t7, t7, t8
    srl t7, t7, 5
    li t8, 0x7FFF
    sub t7, t8, t7
    bgez t7, 4f
    nop
    li t7, 0
4:  sh t7, 0x04(t6)
    sub t7, t0, t9               # alfa do vertice = quanto sobra da cor (255 = sem nevoa)
    srlv t2, t7, t1              # x / 2^n + x / 2^(n+1): alcance de 256 * 2^n * 2/3
    bgez t7, 5f
    srl t7, t2, 1
    li t2, 0
    li t7, 0
5:  add t7, t7, t2
    addi t2, t7, -255
    blez t2, 6f
    sll t8, t9, 8
    li t7, 255
6:  sb t7, 0x0B(t6)
#else
    bnez t9, 2f
    sll t8, t9, 16
    lui t8, 1                   # d = 0 -> W = 1 << 16
2:  bgez t8, 3f
    nop
    li t8, 0x7FFFFFFF
#endif
3:  sw t8, 0x10(t6)
    addiu t5, t5, 4
    addiu t6, t6, 0x20
    bne t6, t4, 1b
    addiu t3, t3, 2
#ifdef D2_ZBUFFER
    addiu t0, s4, 0x60
    beq t4, t0, D2G_SendTri      # GT3 com Z: um triangulo so
    li s7, 0x0F00
    j D2G_SendQuad
    nop
#else
    j D2G_SendQuad
    li s7, 0x0E00
#endif
    .endfunc

#ifdef D2_ZBUFFER
    #############################################################
    # D2G_Cmd_PolyGT3Z (10, 56 bytes): GT3 de carro com perspectiva e Z. w0..w8 como no PolyGT3W; w9..w11 1/W; w12, w13 profundidades (z0 z1, z2 -)
    #############################################################
    .func D2G_Cmd_PolyGT3Z
D2G_Cmd_PolyGT3Z:
    lui v0, 0x0008
    li s1, 0x30
    lhu a3, CMD_ADDR(34, 56)
    lbu t0, CMD_ADDR(12, 56)
    lbu t1, CMD_ADDR(24, 56)
    lhu a1, CMD_ADDR(22, 56)
    lhu a2, CMD_ADDR(10, 56)
    sll a3, a3, 16
    sll t0, t0, 8
    or a3, a3, t0
    jal D2G_Bind
    or a3, a3, t1
    lw t0, CMD_ADDR(0, 56)
    lw a1, CMD_ADDR(4, 56)
    lw a2, CMD_ADDR(16, 56)
    lw a3, CMD_ADDR(28, 56)
    lw s1, CMD_ADDR(12, 56)
    lw s2, CMD_ADDR(24, 56)
    lhu t5, CMD_ADDR(8, 56)
    lhu t1, CMD_ADDR(20, 56)
    lw t4, CMD_ADDR(32, 56)
    sll t5, t5, 16
    or t5, t5, t1
    sll s1, s1, 8
    ori s1, s1, 0xFF
    sll s2, s2, 8
    ori s2, s2, 0xFF
    sll t0, t0, 8
    ori t0, t0, 0xFF
    li t6, 0
    li v1, 0
    jal D2G_FillQuad
    li s4, %lo(D2G_VTX_GROUND)
    sw s1, 0x28(s4)
    sw s2, 0x48(s4)
    addiu t5, rspq_dmem_buf_ptr, %lo(RSPQ_DMEM_BUFFER) + 36 - 56
    addiu t3, rspq_dmem_buf_ptr, %lo(RSPQ_DMEM_BUFFER) + 48 - 56
    move t6, s4
    j D2G_DepthLoop
    addiu t4, s4, 0x60
    .endfunc
#else
    #############################################################
    # D2G_Cmd_SplitW (10, 48 bytes): quad FT4 com UV retangular maior que a janela de 64 texels, dividido em grade pelo RSP.
    # w0 cor; w1 pagina | CLUT; w2 passo_s | passo_t (floor(32767 / celulas)); w3..w10 vertices (x, y, u, v) * 8 em 16 bits; w11 livre
    # Celula: interpolacao bilinear dos 4 cantos (vizinhas usam as mesmas fracoes: sem frestas), Bind, FillQuad e SendQuad.
    #############################################################
    .func D2G_Cmd_SplitW
D2G_Cmd_SplitW:
    li t1, 0
D2G_SplitRow:
    li t0, 0
D2G_SplitCell:
    sh t0, %lo(D2G_SPL_FS)
    sh t1, %lo(D2G_SPL_FT)
    lhu t2, CMD_ADDR(8, 48)
    lhu t3, CMD_ADDR(10, 48)
    addiu s1, rspq_dmem_buf_ptr, %lo(RSPQ_DMEM_BUFFER) + 12 - 48
    li s2, %lo(D2G_SPL_XY)
    add t2, t2, t0
    add t3, t3, t1
    ldv $v10.e0, 0x00,s1
    ldv $v10.e4, 0x00,s1
    ldv $v11.e0, 0x08,s1
    ldv $v11.e4, 0x08,s1
    ldv $v12.e0, 0x10,s1
    ldv $v12.e4, 0x10,s1
    ldv $v13.e0, 0x18,s1
    ldv $v13.e4, 0x18,s1
    mtc2 t0, $v14.e0
    mtc2 t2, $v14.e4
    mtc2 t1, $v14.e1
    mtc2 t3, $v14.e2
    li t4, 4096
    mtc2 t4, $v14.e3
    vsubc $v11, $v11, $v10
    vsubc $v13, $v13, $v12
    vmulf $v11, $v11, $v14.h0    # esquerda = fs, direita = fs + passo
    vmulf $v13, $v13, $v14.h0
    vaddc $v10, $v10, $v11       # borda de cima
    vaddc $v12, $v12, $v13       # borda de baixo
    vsubc $v12, $v12, $v10
    vmulf $v15, $v12, $v14.e1
    vmulf $v16, $v12, $v14.e2
    vaddc $v15, $v15, $v10
    vaddc $v16, $v16, $v10
    vmulf $v15, $v15, $v14.e3    # (v + 4) >> 3
    vmulf $v16, $v16, $v14.e3
    sqv $v15, 0x00,s2
    sqv $v16, 0x10,s2
    ldv $v17.e0, 0x18,s2         # canto oposto: UV retangular, basta para os limites
    vlt $v18, $v15, $v17
    vge $v19, $v15, $v17
    vsubc $v19, $v19, $v18
    sbv $v18.b5, 0x20,s2
    sbv $v18.b7, 0x21,s2
    sbv $v19.b5, 0x22,s2
    sbv $v19.b7, 0x23,s2
    sbv $v15.b5, 0x24,s2
    sbv $v15.b7, 0x25,s2
    sbv $v15.b13, 0x26,s2
    sbv $v15.b15, 0x27,s2
    sbv $v16.b5, 0x28,s2
    sbv $v16.b7, 0x29,s2
    sbv $v16.b13, 0x2A,s2
    sbv $v16.b15, 0x2B,s2
    lhu a1, CMD_ADDR(4, 48)
    lhu a2, CMD_ADDR(6, 48)
    lw a3, 0x20(s2)
    jal D2G_Bind
    li v0, 0
    lw t0, CMD_ADDR(0, 48)
    lhu v1, CMD_ADDR(4, 48)
    sll t0, t0, 8
    lw a1, %lo(D2G_SPL_XY) + 0x00
    lw a2, %lo(D2G_SPL_XY) + 0x08
    lw a3, %lo(D2G_SPL_XY) + 0x10
    lw t6, %lo(D2G_SPL_XY) + 0x18
    lw t5, %lo(D2G_SPL_XY) + 0x24
    j D2G_FT4Tail
    lw t4, %lo(D2G_SPL_XY) + 0x28

D2G_SplitNext:
    lh t0, %lo(D2G_SPL_FS)
    lhu t2, CMD_ADDR(8, 48)
    lhu t3, CMD_ADDR(10, 48)
    add t0, t0, t2
    slti t4, t0, 32760
    bnez t4, D2G_SplitCell
    add t2, t1, t3
    slti t4, t2, 32760
    bnez t4, D2G_SplitRow
    move t1, t2
    li t1, -1
    j RSPQ_Loop
    sh t1, %lo(D2G_SPL_FT)
    .endfunc
#endif

RDPQ_Triangle_Cull:
RDPQ_Triangle_Clip:
    jr ra
    nop

#include <rsp_rdpq.inc>
