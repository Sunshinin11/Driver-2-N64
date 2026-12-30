#!/usr/bin/env python3
"""Idioma (Portugues / English) no motor copiado: roda depois do patch_menu.py. Idempotente. Os textos vem de assets/lang (tools/build_lang.py)."""
import os, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'port', 'redriver2', 'src_rebuild')

def P(path, old, new, mark):
    p = os.path.join(ROOT, path); s = open(p, encoding='latin-1', newline='').read()
    crlf = '\r\n' in s
    if mark in s: return
    if crlf: s = s.replace('\r\n', '\n')
    if s.count(old) != 1: print('patch_lang: trecho nao encontrado (%d) em %s: %s' % (s.count(old), path, mark)); sys.exit(1)
    s = s.replace(old, new)
    open(p, 'w', encoding='latin-1', newline='').write(s.replace('\n', '\r\n') if crlf else s)

# ---- textos do motor: BR e o sexto idioma; troca em qualquer momento do menu
F = 'Game/dr2locale.c'
P(F, 'char* LanguageNames[5] =\n{', 'char* LanguageNames[6] =	/*d2lang0*/\n{', 'd2lang0')
P(F, '\t"SP",\n};', '\t"SP",\n\t"BR",\t/*d2lang1*/\n};', 'd2lang1')
P(F, '#ifndef PSX\n// [D] Driver 1 PC function\nint InitStringMng()', '''/*d2lang2*/
int d2_lang = 1;	// 0 = ingles, 1 = portugues
extern int LoadfileSeg(char* name, char* addr, int offset, int loadsize);
extern "C" unsigned d2_be32(const void* p) { const unsigned char* b = (const unsigned char*)p; return b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }

void D2SetLanguage(int lang)
{
	d2_lang = lang;
	gUserLanguage = lang ? 5 : 0;
	DeinitStringMng();
	InitStringMng();
}

// mensagens da missao atual: posicao no disco -> texto do idioma escolhido (LANG\\\\xx_MSG.BIN)
static unsigned char s_msg[1536] __attribute__((aligned(16)));
static int s_msgN;

void D2LoadMissionText(int mission)
{
	unsigned char h[16] __attribute__((aligned(16)));
	char name[32];
	s_msgN = 0;
	if (mission < 0 || mission >= 512) return;
	sprintf(name, "LANG\\\\%s_MSG.BIN", d2_lang ? "BR" : "EN");
	LoadfileSeg(name, (char*)h, mission * 4, 4);
	const unsigned v = d2_be32(h), size = v & 0xffff;
	if (!size || size > sizeof(s_msg)) return;
	LoadfileSeg(name, (char*)s_msg, (v >> 16) * 4, size);
	s_msgN = s_msg[0] << 8 | s_msg[1];
}

char* D2MissionText(char* message, const char* strings)
{
	const unsigned off = (unsigned)(message - strings);
	if (off < 0x4000)
		for (int i = 0; i < s_msgN; i++)
		{
			const unsigned v = d2_be32(s_msg + 2 + i * 4);
			if ((v >> 16) == off) return (char*)s_msg + (v & 0xffff);
		}
	return message;
}

#ifndef PSX
// [D] Driver 1 PC function
int InitStringMng()''', 'd2lang2')
P('Game/dr2locale.h', 'extern int InitStringMng();\n', 'extern int InitStringMng();\nextern int d2_lang;	/*d2lang3*/\nextern void D2SetLanguage(int lang);\nextern void D2LoadMissionText(int mission);\nextern char* D2MissionText(char* message, const char* strings);\n', 'd2lang3')

# ---- mensagens das missoes
F = 'Game/C/mission.c'
P(F, '\tmissionSize = LoadfileSeg(filename, (char *)MissionLoadAddress, offset, loadsize);\n', '\tmissionSize = LoadfileSeg(filename, (char *)MissionLoadAddress, offset, loadsize);\n\tD2LoadMissionText(missionnum);\t/*d2lang4*/\n', 'd2lang4')
P(F, '\tif (message == MissionStrings - 1 || message == NULL || NumPlayers == 0)\n\t\treturn;\n', '\tif (message == MissionStrings - 1 || message == NULL || NumPlayers == 0)\n\t\treturn;\n\n\tmessage = D2MissionText(message, MissionStrings);\t/*d2lang5*/\n', 'd2lang5')
P(F, '\tif (message == MissionStrings-1 || message == NULL)\n\t\treturn;\n', '\tif (message == MissionStrings-1 || message == NULL)\n\t\treturn;\n\n\tmessage = D2MissionText(message, MissionStrings);\t/*d2lang6*/\n', 'd2lang6')

# ---- menus: nomes dos botoes (LANG\\xx_FE.BIN), tela 42 (Portugues / English) e setimo item da tela de opcoes (13)
F = 'Game/Frontend/FEmain.c'
P(F, 'PSXSCREEN PsxScreens[42];', 'PSXSCREEN PsxScreens[43];	/*d2lang7*/', 'd2lang7')
P(F, 'int D2GraphicsScreen(int bSetup);\t/*d2menu-gfx0*/\n', 'int D2GraphicsScreen(int bSetup);\t/*d2menu-gfx0*/\nint D2LanguageScreen(int bSetup);\t/*d2lang8*/\n', 'd2lang8')
P(F, '\tD2GraphicsScreen\t/*d2menu-gfx1*/\n', '\tD2GraphicsScreen,\t/*d2menu-gfx1*/\n\tD2LanguageScreen\t/*d2lang9*/\n', 'd2lang9')
P(F, '// [D] [T]\nvoid LoadFrontendScreens(int full)\n{', '''/*d2langA*/
static void D2TranslateScreens(void)
{
	char* t = (char*)_other_buffer;
	LoadfileSeg(d2_lang ? "LANG\\\\BR_FE.BIN" : "LANG\\\\EN_FE.BIN", t, 0, 39 * 8 * 32);
	for (int s = 0; s < 39; s++)
		for (int j = 0; j < 8; j++, t += 32)
			if (*t) memcpy(PsxScreens[s].buttons[j].Name, t, 32);
	strcpy(PsxScreens[15].buttons[5].Name, d2_lang ? "Gr\\xe1" "ficos" : "Graphics");
	strcpy(PsxScreens[13].buttons[6].Name, d2_lang ? "Idioma" : "Language");
}

// [D] [T]
void LoadFrontendScreens(int full)
{''', 'd2langA')
P(F, '#if ENABLE_BONUS_CONTENT\n\t\t // make mini cars cheat screen\n', '''		{	/*d2langB*/
			PsxScreens[42] = PsxScreens[17];
			PsxScreens[42].userFunctionNum = 26;		// D2LanguageScreen
			strcpy(PsxScreens[42].buttons[0].Name, "Portugu\\xea" "s");
			strcpy(PsxScreens[42].buttons[1].Name, "English");

			PSXSCREEN* os = &PsxScreens[13];
			if (os->numButtons == 6)
			{
				PSXBUTTON* nb = &os->buttons[6];
				*nb = os->buttons[5];
				nb->action = FE_MAKEVAR(BTN_NEXT_SCREEN, 42);
				nb->var = -1;
				nb->u = 6; nb->d = 1;
				os->buttons[5].d = 7;
				os->buttons[0].u = 7;
				os->numButtons = 7;
				for (int k = 0; k < 7; k++)
					os->buttons[k].y = os->buttons[k].s_y = 190 + k * 34;
			}
			D2TranslateScreens();
		}

#if ENABLE_BONUS_CONTENT
		 // make mini cars cheat screen
''', 'd2langB')
P(F, '/*d2menu-gfx3*/\nint D2GraphicsScreen(int bSetup)\n', '''/*d2langC*/
int D2LanguageScreen(int bSetup)
{
	if (bSetup)
	{
		currSelIndex = d2_lang ? 0 : 1;
		pCurrButton = &pCurrScreen->buttons[currSelIndex];
		return 1;
	}

	if (feNewPad & MPAD_CROSS)
	{
		if (d2_lang != (currSelIndex == 0))
		{
			D2SetLanguage(currSelIndex == 0);
			D2TranslateScreens();
		}
	}
	else if (feNewPad & MPAD_D_UP)
		currSelIndex = pCurrButton->u - 1;
	else if (feNewPad & MPAD_D_DOWN)
		currSelIndex = pCurrButton->d - 1;

	return 0;
}

/*d2menu-gfx3*/
int D2GraphicsScreen(int bSetup)
''', 'd2langC')
P(F, 'text = "Please insert controller into Port 1";', 'text = G_LTXT(GTXT_InsertController1);	/*d2langD*/', 'd2langD')
P(F, 'text = "Incompatible controller in Port 1";', 'text = G_LTXT(GTXT_IncorrectController1);	/*d2langE*/', 'd2langE')
P(F, '\tstatic char* CityNames[4] = {', '\tchar* CityNames[4] = {	/*d2langF*/', 'd2langF')

# ---- configuracoes salvas: reserved[1] = 1 ingles, 2 portugues (0 = arquivo antigo: fica como esta)
F = 'Game/C/loadsave.c'
P(F, '\theader->reserved[0] = d2_zmode;\t/*d2menu-save0*/\n', '\theader->reserved[0] = d2_zmode;\t/*d2menu-save0*/\n\theader->reserved[1] = d2_lang + 1;\t/*d2langG*/\n', 'd2langG')
P(F, '\td2_zmode = header->reserved[0] == 1;\t/*d2menu-save1*/\n', '\td2_zmode = header->reserved[0] == 1;\t/*d2menu-save1*/\n\tif ((header->reserved[1] == 1 || header->reserved[1] == 2) && header->reserved[1] != d2_lang + 1)\t/*d2langH*/\n\t\tD2SetLanguage(header->reserved[1] - 1);\n', 'd2langH')
P(F, 'extern "C" { extern int d2_zmode; }\t/*d2menu-save2*/\n', 'extern "C" { extern int d2_zmode; }\t/*d2menu-save2*/\n#include "../dr2locale.h"\t/*d2langI*/\n', 'd2langI')
# ---- modo grafico salvo: 1 = N64, qualquer outro valor = PS1, que e o padrao do jogo
P(F, '\theader->reserved[0] = d2_zmode;\t/*d2menu-save0*/\n', '\theader->reserved[0] = d2_zmode ? 1 : 2;\t/*d2menu-save0*/\t/*d2langJ*/\n', 'd2langJ')
if '/*d2langK*/' in open(os.path.join(ROOT, F), encoding='latin-1').read():      # motor ja preparado pela versao 1.0.0, que ligava no N64
    P(F, '\td2_zmode = header->reserved[0] != 2;\t/*d2menu-save1*/\t/*d2langK*/\n', '\td2_zmode = header->reserved[0] == 1;\t/*d2menu-save1*/\t/*d2langL*/\n', 'd2langL')
print('patch_lang ok')
