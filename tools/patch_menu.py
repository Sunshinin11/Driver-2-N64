#!/usr/bin/env python3
"""Textos do jogo, som do menu e opcao Graficos (PS1 / N64) no motor copiado. Roda no fim do patch_engine.sh. Idempotente."""
import os, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'port', 'redriver2', 'src_rebuild')

def P(path, old, new, mark):
    p = os.path.join(ROOT, path); s = open(p, encoding='latin-1', newline='').read()
    if mark in s: return
    if s.count(old) != 1: print('patch_menu: trecho nao encontrado (%d) em %s: %s' % (s.count(old), path, mark)); sys.exit(1)
    open(p, 'w', encoding='latin-1', newline='').write(s.replace(old, new))

# ---- cores transparentes da paleta dos numeros (tempo, contagem): StoreImage devolve os bytes na ordem do PS1, e o bit de
#      transparencia era ligado no byte errado (numeros rosados e transparentes)
F = 'Game/C/pres.c'
P(F, "\tStoreClut2((u_long*)buffer, x, y);\n\n\tpCurrent = buffer;\n",
     "\tStoreClut2((u_long*)buffer, x, y);\n\td2_swap16_array(buffer, 16);\t/*d2menu-stp0*/\n\n\tpCurrent = buffer;\n", 'd2menu-stp0')
P(F, "\tLoadClut2((u_long*)buffer, x,y);\n}\n", "\td2_swap16_array(buffer, 16);\t/*d2menu-stp1*/\n\tLoadClut2((u_long*)buffer, x,y);\n}\n", 'd2menu-stp1')

# ---- opcao Graficos: tela 41 (PS1 / N64), sexto item da tela Jogabilidade; guardada nas configuracoes salvas
F = 'Game/Frontend/FEmain.c'
P(F, "int MiniCarsOnOffScreen(int bSetup);\n\nscreenFunc", "int MiniCarsOnOffScreen(int bSetup);\nint D2GraphicsScreen(int bSetup);\t/*d2menu-gfx0*/\nextern \"C\" { extern int d2_zmode; void d2_fe_tick(void); }\n\nscreenFunc", 'd2menu-gfx0')
P(F, "\tDemoScreen,\n\tMiniCarsOnOffScreen\n};", "\tDemoScreen,\n\tMiniCarsOnOffScreen,\n\tD2GraphicsScreen\t/*d2menu-gfx1*/\n};", 'd2menu-gfx1')
P(F, "#if ENABLE_BONUS_CONTENT\n\t\t // make mini cars cheat screen\n", '''		{	/*d2menu-gfx2*/
			// Graficos: mesma posicao e navegacao da tela Sim/Nao (17); o item novo ocupa o sexto lugar do menu de opcoes (13)
			PsxScreens[41] = PsxScreens[17];
			PsxScreens[41].userFunctionNum = 25;		// D2GraphicsScreen
			strcpy(PsxScreens[41].buttons[0].Name, "PS1");
			strcpy(PsxScreens[41].buttons[1].Name, "N64");

			PSXSCREEN* gs = &PsxScreens[15];
			if (gs->numButtons == 5)
			{
				PSXBUTTON* nb = &gs->buttons[5];
				*nb = PsxScreens[13].buttons[5];
				strcpy(nb->Name, "Gr\\xe1" "ficos");
				nb->action = FE_MAKEVAR(BTN_NEXT_SCREEN, 41);
				nb->var = -1;
				nb->l = nb->r = 0;
				nb->u = 5; nb->d = 1;
				gs->buttons[4].d = 6;
				gs->buttons[0].u = 6;
				gs->numButtons = 6;
				for (int k = 0; k < 6; k++)		// seis linhas: mesmo espacamento do menu de opcoes
				{
					gs->buttons[k].y = PsxScreens[13].buttons[k].y;
					gs->buttons[k].s_y = PsxScreens[13].buttons[k].s_y;
				}
			}
		}

#if ENABLE_BONUS_CONTENT
		 // make mini cars cheat screen
''', 'd2menu-gfx2')
P(F, "// [D] [T]\nint GamePlayScreen(int bSetup)\n{", '''/*d2menu-gfx3*/
int D2GraphicsScreen(int bSetup)
{
	if (bSetup)
	{
		currSelIndex = d2_zmode ? 1 : 0;
		pCurrButton = &pCurrScreen->buttons[currSelIndex];
		return 1;
	}

	if (feNewPad & MPAD_CROSS)
		d2_zmode = currSelIndex;
	else if (feNewPad & MPAD_D_UP)
		currSelIndex = pCurrButton->u - 1;
	else if (feNewPad & MPAD_D_DOWN)
		currSelIndex = pCurrButton->d - 1;

	return 0;
}

// [D] [T]
int GamePlayScreen(int bSetup)
{''', 'd2menu-gfx3')
P(F, "\t{ extern int d2_fe_safe; d2_fe_safe = 1; }\n\tPadChecks();", "\t{ extern int d2_fe_safe; d2_fe_safe = 1; }\n\td2_fe_tick();\t/*d2menu-snd*/\n\tPadChecks();", 'd2menu-snd')
F = 'Game/C/loadsave.c'
P(F, "\theader->ScoreTables = ScoreTables;\n\n\treturn sizeof(CONFIG_SAVE_HEADER);", "\theader->ScoreTables = ScoreTables;\n\theader->reserved[0] = d2_zmode;\t/*d2menu-save0*/\n\n\treturn sizeof(CONFIG_SAVE_HEADER);", 'd2menu-save0')
P(F, "\tScoreTables = header->ScoreTables;\n\n\treturn 1;", "\tScoreTables = header->ScoreTables;\n\td2_zmode = header->reserved[0] == 1;\t/*d2menu-save1*/\n\n\treturn 1;", 'd2menu-save1')
P(F, "// [D] [T]\nint CalcConfigDataSize(void)\n", "extern \"C\" { extern int d2_zmode; }\t/*d2menu-save2*/\n// [D] [T]\nint CalcConfigDataSize(void)\n", 'd2menu-save2')
