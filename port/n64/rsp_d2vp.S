#include <rsp_queue.inc>

# Driver 2 N64 - projecao dos vertices dos predios no RSP (D2_RSP_PROJ).
# Faz a mesma conta de vc_proj (port/n64/d2_vtxcache.cpp), com resultado identico bit a bit:
#   a = tr + ((r1*vx + r2*vy + r3*vz) >> 12)          (acumulador de 48 bits: tr<<16 + soma<<4)
#   ir1/ir2 = clamp16(a1/a2); sz = clamp(a3, 0, 0xffff)
#   h = (H<<16)/sz se H < 2*sz, senao 0x1ffff        (divisao exata: 17 passos de subtracao, 8 vertices por vez)
#   sx = clamp((ofx + ir1*h) >> 16, -0x400, 0x3ff)    (idem sy com ofy)
# Saida por vertice no formato de VCEnt: sy, sx, sz, etiqueta (8 bytes).

    .data

    RSPQ_BeginOverlayHeader
        RSPQ_DefineCommand D2VP_Cmd_SetProj,  16  # 0
        RSPQ_DefineCommand D2VP_Cmd_Proj,     64  # 1
    RSPQ_EndOverlayHeader

    RSPQ_BeginSavedState
    .align 4
# [H, Hlim ^ 0x8000, ofx alto, ofx baixo, ofy alto, ofy baixo, 0, 0]   (Hlim = H/2 + 1: H < 2*sz  <=>  sz >= Hlim)
VP_PROJ:    .half 0, 0, 0, 0, 0, 0, 0, 0
    RSPQ_EndSavedState

    .align 4
VP_CONST:
    .half 1, 1, 1, 1, 1, 1, 1, 1
    .half 0x8000, 0x8000, 0x8000, 0x8000, 0x8000, 0x8000, 0x8000, 0x8000
    .half 0x4000, 0x4000, 0x4000, 0x4000, 0x4000, 0x4000, 0x4000, 0x4000
    .half 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF
    .half 0xFC00, 0x03FF, 0xF000, 0x0FFF, 0, 0, 0, 0
    .half 1, 2, 4, 8, 16, 32, 64, 128
    .half 256, 512, 1024, 2048, 4096, 8192, 16384, 32768

    .bss
    .align 4
VP_IN:      .ds.b 64 * 8 + 16
    .align 4
#ifdef D2_SUBPIXEL
VP_OUT:     .ds.b 64 * 16
#define VSTR 16
#define VSH  4
#else
VP_OUT:     .ds.b 64 * 8
#define VSTR 8
#define VSH  3
#endif

#define vONE   $v01
#define vK8000 $v02
#define vK4000 $v03
#define vKFFFF $v04
#define vKLIM  $v05
#define vPOWL  $v06
#define vPOWH  $v07
#define vP     $v08
#define vR0    $v09
#define vR1    $v10
#define vR2    $v11
#define vX     $v12
#define vY     $v13
#define vZ     $v14
#define vIR1   $v15
#define vIR2   $v16
#define vA3H   $v17
#define vA3M   $v18
#define vS     $v19
#define vSx    $v20
#define vRem   $v21
#define vQ     $v22
#define vQi    $v23
#define vD     $v24
#define vDx    $v25
#define vRx    $v26
#define vA     $v27
#define vB     $v28
#define vT     $v29
#define vSX    $v30
#define vSY    $v31

    .text

    #############################################################
    # D2VP_Cmd_SetProj (Command 0, size 16)
    # a1: [H | Hlim^0x8000]  a2: [ofx alto | ofx baixo]  a3: [ofy alto | ofy baixo]
    #############################################################
    .func D2VP_Cmd_SetProj
D2VP_Cmd_SetProj:
    sw a1, %lo(VP_PROJ) + 0
    sw a2, %lo(VP_PROJ) + 4
    jr ra
    sw a3, %lo(VP_PROJ) + 8
    .endfunc

    # um passo da divisao: rem < sz sempre; bit = (2*rem >= sz); rem = bit ? 2*rem - sz : 2*rem
    .macro DIVSTEP pow
    vsubc vD, vS, vRem                  # d = sz - rem
    vxor vDx, vD, vK8000
    vxor vRx, vRem, vK8000
    vadd vT, vzero, vzero               # zera VCO (o VLT usa VCO na igualdade)
    vlt vT, vRx, vDx                    # VCC = rem < d  (comparacao sem sinal)
    vsubc vA, vRem, vD                  # rem - d = 2*rem - sz
    vaddc vB, vRem, vRem                # 2*rem
    vmrg vRem, vB, vA
    vmrg vT, vzero, \pow
    vor vQ, vQ, vT
    .endm

    #############################################################
    # D2VP_Cmd_Proj (Command 1, size 64)
    # a0: [cmd | n]  a1: origem (SVECTOR[n])  a2: destino (VCEnt[n])  a3: etiqueta
    # palavras 4..15: 3 linhas de 8 meias-palavras [tl, th*4, rl1, rh1, rl2, rh2, rl3, rh3]
    #############################################################
    .func D2VP_Cmd_Proj
D2VP_Cmd_Proj:
    addiu s1, rspq_dmem_buf_ptr, %lo(RSPQ_DMEM_BUFFER) - 64
    llv vR0.e0, 16,s1
    llv vR0.e2, 20,s1
    llv vR0.e4, 24,s1
    llv vR0.e6, 28,s1
    llv vR1.e0, 32,s1
    llv vR1.e2, 36,s1
    llv vR1.e4, 40,s1
    llv vR1.e6, 44,s1
    llv vR2.e0, 48,s1
    llv vR2.e2, 52,s1
    llv vR2.e4, 56,s1
    llv vR2.e6, 60,s1
    li s1, %lo(VP_CONST)
    lqv vONE,  0x00,s1
    lqv vK8000,0x10,s1
    lqv vK4000,0x20,s1
    lqv vKFFFF,0x30,s1
    lqv vKLIM, 0x40,s1
    lqv vPOWL, 0x50,s1
    lqv vPOWH, 0x60,s1
    li s1, %lo(VP_PROJ)
    lqv vP, 0,s1
    andi s5, a0, 0x1FF                  # vertices que faltam
    move s6, a1                         # origem
    move s7, a2                         # destino
    move t8, a3                         # etiqueta

VP_Chunk:
    blez s5, VP_Done
    move s3, s5
    slti t0, s3, 65
    bnez t0, 1f
    nop
    li s3, 64
1:  # traz os vertices (o endereco pode nao ser multiplo de 8: o DMAIn ajusta s4)
    move s0, s6
    li s4, %lo(VP_IN)
    sll t0, s3, 3
    jal DMAIn
    addiu t0, t0, 7                     # n*8 + 8 bytes (tamanho - 1)
    move s2, s4                         # entrada
    li s1, %lo(VP_OUT)                  # saida
    move t3, s3                         # contador de grupos de 8

VP_Group:
    lsv vX.e0, 0x00,s2
    lsv vY.e0, 0x02,s2
    lsv vZ.e0, 0x04,s2
    lsv vX.e1, 0x08,s2
    lsv vY.e1, 0x0A,s2
    lsv vZ.e1, 0x0C,s2
    lsv vX.e2, 0x10,s2
    lsv vY.e2, 0x12,s2
    lsv vZ.e2, 0x14,s2
    lsv vX.e3, 0x18,s2
    lsv vY.e3, 0x1A,s2
    lsv vZ.e3, 0x1C,s2
    lsv vX.e4, 0x20,s2
    lsv vY.e4, 0x22,s2
    lsv vZ.e4, 0x24,s2
    lsv vX.e5, 0x28,s2
    lsv vY.e5, 0x2A,s2
    lsv vZ.e5, 0x2C,s2
    lsv vX.e6, 0x30,s2
    lsv vY.e6, 0x32,s2
    lsv vZ.e6, 0x34,s2
    lsv vX.e7, 0x38,s2
    lsv vY.e7, 0x3A,s2
    lsv vZ.e7, 0x3C,s2

    # linha 1: ir1 = clamp16(a1)
    vmudh vT, vONE, vR0.e0
    vmadh vT, vK4000, vR0.e1
    vmadm vT, vX, vR0.e2
    vmadh vT, vX, vR0.e3
    vmadm vT, vY, vR0.e4
    vmadh vT, vY, vR0.e5
    vmadm vT, vZ, vR0.e6
    vmadh vIR1, vZ, vR0.e7
    # linha 2: ir2
    vmudh vT, vONE, vR1.e0
    vmadh vT, vK4000, vR1.e1
    vmadm vT, vX, vR1.e2
    vmadh vT, vX, vR1.e3
    vmadm vT, vY, vR1.e4
    vmadh vT, vY, vR1.e5
    vmadm vT, vZ, vR1.e6
    vmadh vIR2, vZ, vR1.e7
    # linha 3: a3 inteiro (32 bits) no acumulador
    vmudh vT, vONE, vR2.e0
    vmadh vT, vK4000, vR2.e1
    vmadm vT, vX, vR2.e2
    vmadh vT, vX, vR2.e3
    vmadm vT, vY, vR2.e4
    vmadh vT, vY, vR2.e5
    vmadm vT, vZ, vR2.e6
    vmadh vT, vZ, vR2.e7
    vsar vA3H, COP2_ACC_HI
    vsar vA3M, COP2_ACC_MD

    # sz = clamp(a3, 0, 0xffff)
    vadd vT, vzero, vzero
    vlt vT, vA3H, vzero                 # a3 < 0
    vmrg vS, vzero, vA3M
    vlt vT, vzero, vA3H                 # a3 > 0xffff
    vmrg vS, vKFFFF, vS
    vxor vSx, vS, vK8000

    # VCC = (sz < Hlim): sem divisao (h = 0x1ffff)
    vadd vT, vzero, vzero
    vlt vT, vSx, vP.e1
    cfc2 t9, COP2_CTRL_VCC

    # parte inteira de H/sz (0 ou 1)
    vor vRem, vzero, vP.e0              # rem = H
    vxor vRx, vRem, vK8000
    vadd vT, vzero, vzero
    vlt vT, vRx, vSx                    # H < sz
    vsubc vA, vRem, vS
    vmrg vRem, vRem, vA
    vmrg vQi, vzero, vONE
    vxor vQ, vQ, vQ

    DIVSTEP vPOWH.e7
    DIVSTEP vPOWH.e6
    DIVSTEP vPOWH.e5
    DIVSTEP vPOWH.e4
    DIVSTEP vPOWH.e3
    DIVSTEP vPOWH.e2
    DIVSTEP vPOWH.e1
    DIVSTEP vPOWH.e0
    DIVSTEP vPOWL.e7
    DIVSTEP vPOWL.e6
    DIVSTEP vPOWL.e5
    DIVSTEP vPOWL.e4
    DIVSTEP vPOWL.e3
    DIVSTEP vPOWL.e2
    DIVSTEP vPOWL.e1
    DIVSTEP vPOWL.e0

    ctc2 t9, COP2_CTRL_VCC
    vor vA, vzero, vP.e3                # ofx baixo em todas as faixas
    vor vB, vzero, vP.e5                # ofy baixo
    vmrg vQ, vKFFFF, vQ                 # sem divisao: h = 0x1ffff
    vmrg vQi, vONE, vQi

    # sx = clamp((ofx + ir1*h) >> 16, -0x400, 0x3ff)
    vmudn vT, vA, vONE
    vmadh vT, vONE, vP.e2
    vmadm vT, vIR1, vQ
    vmadh vSX, vIR1, vQi
#ifdef D2_SUBPIXEL
    vsar vDx, COP2_ACC_LO               # bits 15..0 do acumulador: os 2 bits fracionarios sao os 2 de cima
#endif
    vmudn vT, vB, vONE
    vmadh vT, vONE, vP.e4
    vmadm vT, vIR2, vQ
    vmadh vSY, vIR2, vQi
#ifdef D2_SUBPIXEL
    vsar vRx, COP2_ACC_LO
    # xyq = clamp(S >> 14, -0x1000, 0xfff) = clamp(4*(S >> 16) + ((S & 0xffff) >> 14))
    vmudl vDx, vDx, vPOWL.e2            # (lo * 4) >> 16 = lo >> 14
    vmudl vRx, vRx, vPOWL.e2
    vadd vD, vSX, vSX
    vadd vD, vD, vD
    vadd vD, vD, vDx
    vadd vRem, vSY, vSY
    vadd vRem, vRem, vRem
    vadd vRem, vRem, vRx
    vlt vD, vD, vKLIM.e3
    vge vD, vD, vKLIM.e2
    vlt vRem, vRem, vKLIM.e3
    vge vRem, vRem, vKLIM.e2
#endif
    vlt vSX, vSX, vKLIM.e1
    vge vSX, vSX, vKLIM.e0
    vlt vSY, vSY, vKLIM.e1
    vge vSY, vSY, vKLIM.e0

#ifdef D2_SUBPIXEL
    ssv vSY.e0, 0x00,s1
    ssv vSX.e0, 0x02,s1
    ssv vS.e0,  0x04,s1
    sh t8, 0x06(s1)
    ssv vRem.e0, 0x08,s1
    ssv vD.e0, 0x0A,s1
    ssv vSY.e1, 0x10,s1
    ssv vSX.e1, 0x12,s1
    ssv vS.e1,  0x14,s1
    sh t8, 0x16(s1)
    ssv vRem.e1, 0x18,s1
    ssv vD.e1, 0x1A,s1
    ssv vSY.e2, 0x20,s1
    ssv vSX.e2, 0x22,s1
    ssv vS.e2,  0x24,s1
    sh t8, 0x26(s1)
    ssv vRem.e2, 0x28,s1
    ssv vD.e2, 0x2A,s1
    ssv vSY.e3, 0x30,s1
    ssv vSX.e3, 0x32,s1
    ssv vS.e3,  0x34,s1
    sh t8, 0x36(s1)
    ssv vRem.e3, 0x38,s1
    ssv vD.e3, 0x3A,s1
    ssv vSY.e4, 0x40,s1
    ssv vSX.e4, 0x42,s1
    ssv vS.e4,  0x44,s1
    sh t8, 0x46(s1)
    ssv vRem.e4, 0x48,s1
    ssv vD.e4, 0x4A,s1
    ssv vSY.e5, 0x50,s1
    ssv vSX.e5, 0x52,s1
    ssv vS.e5,  0x54,s1
    sh t8, 0x56(s1)
    ssv vRem.e5, 0x58,s1
    ssv vD.e5, 0x5A,s1
    ssv vSY.e6, 0x60,s1
    ssv vSX.e6, 0x62,s1
    ssv vS.e6,  0x64,s1
    sh t8, 0x66(s1)
    ssv vRem.e6, 0x68,s1
    ssv vD.e6, 0x6A,s1
    ssv vSY.e7, 0x70,s1
    ssv vSX.e7, 0x72,s1
    ssv vS.e7,  0x74,s1
    sh t8, 0x76(s1)
    ssv vRem.e7, 0x78,s1
    ssv vD.e7, 0x7A,s1
#else
    ssv vSY.e0, 0x00,s1
    ssv vSX.e0, 0x02,s1
    ssv vS.e0,  0x04,s1
    sh t8, 0x06(s1)
    ssv vSY.e1, 0x08,s1
    ssv vSX.e1, 0x0A,s1
    ssv vS.e1,  0x0C,s1
    sh t8, 0x0E(s1)
    ssv vSY.e2, 0x10,s1
    ssv vSX.e2, 0x12,s1
    ssv vS.e2,  0x14,s1
    sh t8, 0x16(s1)
    ssv vSY.e3, 0x18,s1
    ssv vSX.e3, 0x1A,s1
    ssv vS.e3,  0x1C,s1
    sh t8, 0x1E(s1)
    ssv vSY.e4, 0x20,s1
    ssv vSX.e4, 0x22,s1
    ssv vS.e4,  0x24,s1
    sh t8, 0x26(s1)
    ssv vSY.e5, 0x28,s1
    ssv vSX.e5, 0x2A,s1
    ssv vS.e5,  0x2C,s1
    sh t8, 0x2E(s1)
    ssv vSY.e6, 0x30,s1
    ssv vSX.e6, 0x32,s1
    ssv vS.e6,  0x34,s1
    sh t8, 0x36(s1)
    ssv vSY.e7, 0x38,s1
    ssv vSX.e7, 0x3A,s1
    ssv vS.e7,  0x3C,s1
    sh t8, 0x3E(s1)
#endif

    addiu s2, s2, 0x40
    addiu s1, s1, 0x40 * (VSTR / 8)
    addiu t3, t3, -8
    bgtz t3, VP_Group
    nop

    # devolve os n vertices projetados
    move s0, s7
    li s4, %lo(VP_OUT)
    sll t0, s3, VSH
    jal DMAOut
    addiu t0, t0, -1
    sll t0, s3, 3
    addu s6, s6, t0
    sll t0, s3, VSH
    addu s7, s7, t0
    j VP_Chunk
    subu s5, s5, s3

VP_Done:
    j RSPQ_Loop
    nop
    .endfunc
