#pragma once

// Private ordering-table packet. The first nine words are a normal FT4.
enum { D2_GROUND_CODE = 0xB4, D2_GROUNDQ_CODE = 0xB5, D2_CARQ_CODE = 0xB6, D2_CARGT3_CODE = 0xB7, D2_CARFT3_CODE = 0xB8, D2_CARF3_CODE = 0xB9, D2_FT4_CODE = 0xBC, D2_FT4S_CODE = 0xBE, D2_GROUND_WORDS = 11, D2_PLOT_GROUND = 1 << 5 };

// bit livre da pagina de textura: quad do cenario, com as bordas um pixel para fora no RSP (rsp_d2gpu.S, D2G_FillQuad)
#ifdef D2_NO_FAT
#define D2_FAT 0
#else
#define D2_FAT 0x4000
#endif

enum { D2_SKYBIT = 0x2000 };    // outro bit livre da pagina: pedaco do ceu, que no modo N64 ganha nevoa perto do horizonte (d2w_sky)

struct D2GroundQuad {
    POLY_FT4 prim;
    unsigned short depth[4];
};
static_assert(sizeof(D2GroundQuad) / 4 - P_LEN == D2_GROUND_WORDS,
              "Unexpected ground packet layout");

// triangulo gouraud de carro com perspectiva e vertices em 1/4 de pixel (D2_CAR_PERSP): os 10 primeiros words sao um POLY_GT3
struct D2CarGT3 {
    POLY_GT3 prim;
    unsigned short depth[3];
    unsigned short pad;
};
static_assert(sizeof(D2CarGT3) / 4 - P_LEN == D2_GROUND_WORDS, "Unexpected car packet layout");
