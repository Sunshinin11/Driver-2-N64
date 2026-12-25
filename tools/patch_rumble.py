#!/usr/bin/env python3
"""Vibracao pelo Rumble Pak no motor copiado (o port nao usa o HandleDualShock do PS1). Roda no fim do patch_engine.sh. Idempotente."""
import os, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'port', 'redriver2', 'src_rebuild')

def P(path, old, new, mark):
    p = os.path.join(ROOT, path); s = open(p, encoding='latin-1', newline='').read()
    if mark in s: return
    if s.count(old) != 1: print('patch_rumble: trecho nao encontrado (%d) em %s: %s' % (s.count(old), path, mark)); sys.exit(1)
    open(p, 'w', encoding='latin-1', newline='').write(s.replace(old, new))

F = 'Game/C/pad.c'
P(F, "void HandlePadVibration(int pad);\n\nu_char High", """void HandlePadVibration(int pad);
extern "C" { int d2_rumble_present(int pad); void d2_rumble_set(int pad, int level); }	/*d2rum0*/

u_char High""", 'd2rum0')
# ligada por padrao: so tem efeito com o Rumble Pak encaixado
P(F, "int gVibration = 0;\n", "int gVibration = 1;\t/*d2rum1*/\n", 'd2rum1')
P(F, "void StopPadVibration(int pad)\n{\n", "void StopPadVibration(int pad)\n{\n\td2_rumble_set(pad, 0);\t/*d2rum2*/\n", 'd2rum2')
P(F, "void StopDualShockMotors(void)\n{\n", "void StopDualShockMotors(void)\n{\n\td2_rumble_set(0, 0); d2_rumble_set(1, 0);\t/*d2rum3*/\n", 'd2rum3')
# o jogador a pe nao tem carro (playerCarId -1)
P(F, "\tif (player[pad].onGrass) \n", "\tif (player[pad].onGrass && player[pad].playerCarId >= 0)\t/*d2rum4*/\n", 'd2rum4')
P(F, "        MapPadActions(pad, buttons[pad], analog);\n    }\n", """        MapPadActions(pad, buttons[pad], analog);
    }
    for (pad = 0; pad < 2; pad++)	/*d2rum5*/
    {   // o papel do HandleDualShock: o nivel do motor sai das tabelas do jogo; o Rumble Pak so liga e desliga (d2_rumble_set faz os pulsos)
        PAD *pp = &Pads[pad];
        pp->dualshock = d2_rumble_present(pad);
        if (gInFrontend || !pp->dualshock) { d2_rumble_set(pad, 0); continue; }
        HandlePadVibration(pad);
        const int on = gVibration && (pp->vibrate || pp->alarmShakeCounter);
        d2_rumble_set(pad, on ? (pp->motors[0] ? 255 : pp->motors[1]) : 0);
        if (pp->vibrate) pp->vibrate--;
    }
""", 'd2rum5')
print('patch_rumble ok')
