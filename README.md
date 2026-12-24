# Driver 2 — Nintendo 64 Port

[🇧🇷 Português](#-driver-2-para-nintendo-64) | [🇺🇸 English](#-driver-2-for-nintendo-64)

---

# 🇧🇷 Driver 2 para Nintendo 64

Port nativo de **Driver 2: The Wheelman Is Back** (PlayStation 1, 2000) para o console **Nintendo 64**, construído a partir da descompilação e engenharia reversa do projeto de código aberto [REDRIVER2](https://github.com/OpenDriver2/REDRIVER2) e utilizando o SDK moderno [libdragon](https://github.com/DragonMinded/libdragon).

O código original em C/C++ executa diretamente no processador MIPS VR4300 do N64 sem emulação de CPU, empregando transformações vetoriais em C, desenho pelo RSP/RDP com microcódigo próprio (o caminho [Tiny3D](https://github.com/sp1180/tiny3d) é opcional e fica desligado por padrão), áudio comprimido em VADPCM/WAV64 e armazenamento de ativos no sistema de arquivos de cartucho DragonFS.

> ⚠️ **Aviso Legal e Imagens de Disco**: Este repositório **NÃO contém dados proprietários, código binário original, modelos, texturas ou músicas protegidos por direitos autorais**. Para compilar a ROM jogável, o usuário deve fornecer uma cópia legítima do disco original do PlayStation 1 (*Driver 2 — CD1*).

---

## Índice

- [Visão Geral e Estado Atual](#visão-geral-e-estado-atual)
- [Arquitetura Técnica](#arquitetura-técnica)
- [Requisitos de Sistema](#requisitos-de-sistema)
- [Obtenção e Preparação dos Discos](#obtenção-e-preparação-dos-discos)
- [Instruções de Compilação](#instruções-de-compilação)
- [Como Jogar e Mapeamento de Controles](#como-jogar-e-mapeamento-de-controles)
- [Emulação e Hardware Real](#emulação-e-hardware-real)
- [Galeria](#galeria)
- [Créditos e Licenças](#créditos-e-licenças)

---

## Visão Geral e Estado Atual

### O Que Funciona
- **Lógica e Física do Jogo**: Simulação completa dos veículos, tráfego urbano, inteligência artificial da polícia e colisões 3D fielmente adaptadas.
- **Exploração e Modo Praticar**: Navegação livre pela cidade de Chicago com renderização de edifícios, malha viária, cruzamentos e sinalização.
- **Renderizador nativo CPU + RSP + RDP**:
  - **Edifícios e Cenário Urbano**: Projetados no RSP (`rsp_d2vp.S`), com o cache de vértices por modelo na CPU (`d2_vtxcache.cpp`) para o que fica fora dele, e enviados ao RDP por um microcódigo RSP próprio (`rsp_d2gpu.S`), mantendo a ordem da Ordering Table (OT) do PS1. O caminho Tiny3D (`d2_t3d_world.cpp`) continua no código como experimento opcional (`D2_T3D_WORLD=1`), desligado por padrão.
  - **Malha Viária e Pistas**: Renderizadas diretamente no RDP com correção de perspectiva de quads, eliminando distorções de mapeamento afim.
  - **Veículos, Sprites e HUD**: Projetados na CPU VR4300 com comandos diretos ao RDP (`psyx_rdp.cpp`).
- **Subdivisão e Clipping**: Projeção com clipping de planos próximos e subdivisão adaptativa de polígonos para contornar limitações de precisão de ponto fixo.
- **Áudio e Efeitos Sonoros**: Motor de som VADPCM reproduzindo efeitos sonoros (SFX), música do jogo em tempo real e faixas de fala XA convertidas em formato WAV64.
- **Vídeos e Cinemáticas (FMV)**: Suporte à reprodução de vídeos em formato MPEG-1/WAV64 através de streaming de cartucho.

### Limitações Conhecidas
- **Pendências de áudio (SPU)**: o SPU do PS1 é uma fachada sobre o mixer da libdragon. Envelope ADSR e reverb são ignorados, o volume mestre é fixo (`0.22`) e o som não é bit a bit o do PS1. Implementar ADSR por voz e reverb real fica como pendência.
- **Pendências de nativização (auditadas em 22/12/2026)**: o GTE ainda existe como modelo de operações em software (`d2x_rtps/rtpt/nclip/avsz`, divisão UNR) sobre o estado `d2xf`; os pacotes de GPU do PS1 (~200 por quadro) e a OT por baldes seguem como estrutura de ordenação; a VRAM do PS1 segue como imagem de 1 MB. Ver "Nativo vs. camada de PS1".
- **Expansion Pak Obrigatório**: A memória padrão de 4 MB do console é insuficiente; o jogo exige a expansão de 8 MB RDRAM.
- **Taxa de Quadros em Cenas Complexas**: Dependendo da densidade poligonal de prédios e do número de viaturas em perseguição, quedas de framerate podem ocorrer. Otimizações de pipeline continuam em desenvolvimento ativo.
- **Suporte Multicidades**: O build padrão embute a cidade de Chicago para garantir estabilidade e tempos ágeis de compilação. As cidades de Havana, Rio de Janeiro e Las Vegas requerem ativação seletiva através de sinalizadores do Makefile.
- **Teto do hardware**: A RAM está no limite (cerca de 10 KB livres em jogo), por isso os menus continuam em 320x240; o modo 512x480 existe como experimento (`-DD2_HIRES_FE`), mas não cabe na memória.

### Atualizações Recentes (dezembro de 2026)
- **Correção: demo de espera do menu travava em "Please wait..." para sempre (achado no boot da ROM normal, abertura -> menu -> 36 s parado)**: depois de 1800 VSyncs sem tocar no controle o menu inicia o replay `REPLAYS\ATTRACT.4xx`; esses arquivos são replays em little-endian (como as cutscenes) e `LoadAttractReplay` comparava o `magic` sem trocar os bytes, então devolvia 0 e `State_GameStart` repetia `SetPleaseWait` (limpa a VRAM a cada passada, ~14x/s) sem nunca sair. Agora `LoadAttractReplay` converte o bloco com a mesma rotina das cutscenes (`d2_swap_cutscene_blob`) e, se ainda falhar, volta ao menu em vez de travar. Medido no ares-64 com a ROM normal (`D2_LOG=1`): abertura inteira -> menu -> demo de espera jogando (Chicago, 18-20 fps) -> volta ao menu -> Start entra no jogo. Bug do port (dado de PS1 sem troca de endianness), não regressão de nativização.
- **D2-6, causa do custo do ADSR achada e corrigida (`-DD2_SPU_ADSR` continua desligado por padrão)**: o perfil por função da bancada mostrou `SpuGetKeyStatus` +5,15 ms/quadro (de +7,6 ms de computo). O `StopChannel` do jogo (`sound.c`) faz key-off e espera em laço (até 8 VSyncs) o status chegar a 0; com o envelope, a voz em liberação continuava "tocando". Agora a voz em fase de liberação conta como key-off (o jogo reaproveita o canal; a cauda é cortada ao religar, igual ao caminho sem ADSR). Medido (bancada da missão 3, computo): sem ADSR 32,96 ms, ADSR antes 40,60 ms, ADSR agora **34,08 ms (+1,1 ms de computo, +2,1 ms de quadro com o cache de dados)**. Fica atrás da flag porque ainda custa e não foi ouvido (o ares-64 não toca som); o SPU continua declarado como camada de PS1 (reverb e laço do PS1 não são nativos; volume mestre fixo).
- **GTE D2-1m/D2-1n**: lens flare do sol/lua e sombra da lua (`sky.c`), seta 3D e zona de parada (`targets.c`) e `DrawRotor` (`event.c`, helicóptero) projetam direto (`D2X_PV`, sem V0/SXY/SZ do modelo de registradores). Estado idêntico nos 2169 passos e 8 hashes de imagem idênticos; computo neutro (a rota quase não exercita esses desenhos; a prova é a mesma conta, `d2x_proj`). **Ainda camada PS1 (modelo `d2x_*`)**: `DisplayWater`, `tile.c` (64 usos), `cars.c` (`plotCarPoly` GT3/FT3/B4/GT4, iluminação `ComputeCarLightingLevels` com NCCT/matrizes de cor e luz), resto de `motion_c.c` e `debris.c`, `draw.c`, `cosmetic.c`, `rndrasm.c`.
- **GTE D2-1o a D2-1r (lote 2)**: `Tile1x1`, `Tile1x1Lit`, `drawMesh` e `drawMeshLit` (`tile.c`, chão/pista e variantes com luz dinâmica), `DisplayWater` (`debris.c`), direção da fumaça (`cosmetic.c`) e a iluminação dos carros (`ComputeCarLightingLevels` e a luz de baixo do carro em `cars.c`: luz no espaço do carro e NCCS/NCCT calculados direto das matrizes de luz e de cor pelo novo `d2x_light_nat`, sem `SetColorMatrix/SetLightMatrix/SetBackColor/setrgbc` do modelo de registradores) passam a calcular direto (`D2X_PV`/`D2X_PVL`/`d2x_nclip_xy`/`d2x_otz3/4`). Estado idêntico nos 2169 passos e 8 hashes de imagem idênticos; computo da bancada 32,96 -> 32,5 ms (neutro, dentro do ruído). **Ainda camada PS1 (modelo `d2x_*`)**: `plotCarPoly*` (`cars.c`, variantes FT3/GT3/B4/GT4: `setrgbc`, `nclip`, `avsz3` e `rtps` restantes, onde o caminho RSP dos carros não cobre), resto de `motion_c.c` e `debris.c`, `draw.c`, `rndrasm.c`, `d2x_SetRotMatrix/SetTransVector` (carregam a câmera em `d2xf`, lida por `d2x_cam`) e `LIBGTE.C`. Observação da prova do lote 2: a luz dos carros deixou de usar `setupLightingMatrices/restoreLightingMatrices`, e as duas matrizes de rascunho `save_colour_matrix`/`save_light_matrix` (cópias temporárias do estado do GTE, não estado de jogo) saíram do binário, então a lista de faixas do hash de estado foi de 1085 para 1083 e o hash por passo não é comparável com a referência anterior; a prova deste lote é pelos 8 hashes de imagem idênticos (todos com carros iluminados) mais a conta copiada passo a passo de `d2x_ncc`; a referência de estado passou a ser a deste lote (`s_ref` = m5, 2169 passos).
- **icopt após o lote GTE D2-1m..r**: o código novo deslocou o layout do icache (preenchimento I 8,3 -> 11,3 ms); `hot.ld` recalibrado: bancada da missão 3 **54,5 -> 51,3 ms/quadro** (I 11,3 -> 6,2 ms). ROM normal revalidada no ares-64: abertura -> menu -> demo de espera -> menu.
- **Não iniciado nesta rodada (nada declarado como nativo)**: largura de linha variável no `SET_TEX_IMAGE` (área x<320 da VRAM, ~320 KB), agrupamento por textura, pacotes PS1 e OT restantes, reverb/laço do SPU.
- **Correção: travamento ao fim da abertura ("CPU Exception" em `free_r` <- `plm_video_destroy` <- `mpeg1_close`)**: bug antigo (já presente em 13/12, não é regressão da noite de 22-23/12), que só aparece quando um vídeo toca até o fim (as ROMs de teste `-DD2_TEST_FMV` cortam cada vídeo em 4 s e nunca chegavam lá; a ROM normal toca a abertura inteira). Causa raiz medida no ares-64 (heap lido no momento da exceção): o decodificador MPEG-1 da libdragon (pl_mpeg) lê bits com `showbits()`, que devolve 0 quando restam menos de 8 bytes no arquivo; a última fatia do último quadro (8 bytes no fim do `.m1v`) era decodificada como lixo (macrobloco de endereço -1, DC 128) e escrevia 16 bytes de 0x80 ANTES do buffer de quadros, sobrescrevendo o cabeçalho do bloco do heap; o `free()` em `mpeg1_close` lia um ponteiro inválido (0x00xxxxxx). Correção em `tools/convert_fmv_n64.py`: todo `.m1v` termina com fim de sequência (`00 00 01 B7`) + 16 bytes zero. Provado: a ROM de 13/12 (worktree limpo) trava; com o mesmo fonte e só o preenchimento passa da abertura até o menu. Não altera o jogo em si (estado e imagens idênticos). Quem já tem os vídeos convertidos: o `make` reconverte a cada build (`reset_media_stage.py`), basta recompilar.
- **D2-8, modo opcional anti-tremor (`-DD2_WORLD_PERSP`, `-DD2_SUBPIXEL`, desligados por padrão; o padrão continua sendo o modo PSX fiel)**: o "tremor" do PS1 tem duas causas, vértices em pixel inteiro e textura afim. `D2_WORLD_PERSP` manda os quads de prédios pelo mesmo caminho com perspectiva do chão (pacote `0xB4` com Z por vértice): computo da bancada da missão 3 33,47 -> 33,40 ms (igual), imagem diferente como esperado. `D2_SUBPIXEL` projeta também com 2 bits fracionários (`xyq` no cache de projeção, pacote `0xB5` em 1/4 de pixel, o RDP usa s13.2) para chão e prédios; o culling continua nos mesmos inteiros do PS1 (mesmos polígonos desenhados); quad que não segue pelo caminho de perspectiva volta a inteiros. **Custo medido: computo 33,47 -> 36,96 ms**, porque com sub-pixel a projeção dos prédios sai do RSP (que só produz inteiros) e volta para a CPU; recuperar isso exige o RSP produzir 1/4 de pixel (pendente). **Ainda inteiro/afim com os modos ligados (declarado, não é nativo/sem tremor):** carros (`plotCarPoly*`), céu, detritos, sombras, HUD, e quads de chão feitos por `drawMesh`. Z-buffer **não** implementado: a RAM já não é o obstáculo (heap livre de 1174 KB no log `[disp]`, o buffer de 320x240x16 bits ocupa 150 KB), o que falta é o Z por triângulo no microcódigo; a ordem de desenho continua a OT do PS1.
- **D2-8b, sub-pixel no RSP e carros com perspectiva (opcionais, desligados por padrão)**: `rsp_d2vp.S` agora produz também 1/4 de pixel com `-DD2_SUBPIXEL` (acumulador de 48 bits, 2 bits fracionários); verificado bit a bit contra a CPU em 1.000.000 de vértices (`-DD2_VP_CHECK`, 0 divergências). Computo da bancada com `D2_SUBPIXEL`: 36,96 -> 32,20 ms (padrão 33,3 ms; sem o custo de +3,5 ms). `-DD2_CAR_PERSP` (exige `D2_SUBPIXEL`) manda triângulos de carro GT3/FT3/GT3-sem-luz por um pacote `0xB6` (1/4 de pixel + profundidade por vértice) e um comando novo do RSP (`D2G_Cmd_PolyGT3P`, perspectiva e gouraud): ~140 triângulos/quadro; **custo medido: computo 32,2 -> 34,1 ms e fill D 8,8 -> 12,2 ms (total 52,5 -> 56,4 ms)**, por isso fica atrás de flag. Ainda inteiro/afim nos carros: B3 (sem textura), triângulos perto do plano da câmera. Padrão verificado: estado idêntico (2169 passos) e 8 hashes de imagem idênticos. O layout do icache será recalibrado no fim do bloco.
- **D2-3, largura de linha variável no `SET_TEX_IMAGE` e área x < 320 da VRAM fora da RAM (`-DD2_VRAM_LEAN`, desligado por padrão)**: o microcódigo `rsp_d2gpu.S` agora aceita largura de linha 1024, 640 ou 384 bytes (bits 31:30 do endereço do comando; os comandos `LOAD_WIN`), e `psyx_rdp.cpp` escolhe a imagem por coluna: x >= 512 (1024 bytes), 320 <= x < 512 (`d2_vramLc`, 384 bytes por linha, 192 KB em vez de 512 KB) e x < 320 (área de framebuffer do PS1, 320 KB, **só alocada se o jogo gravar um valor diferente de zero lá**; antes disso lê 0). Prova: medi com `-DD2_FBTRIP` (boot, menu, jogo e a rota da bancada): **0 escritas diferentes de zero em x < 320** (só `ClearImage` com zero e leituras de `StoreImage` do sol, que liam zeros), então o caminho de alocação sob demanda não foi exercitado (não testado: overmap/E3 poderiam usá-lo). Estado idêntico nos 2581 passos entre o build padrão e o `LEAN`, 8 hashes de imagem idênticos. A verificação de estado agora ignora `gRandomChase/gChaseNumber/gLastChase` (derivados de `VSync(-1)`, isto é, do relógio, e o boot ficou mais rápido porque o `ClearImage` de 320x512 não escreve mais pixel a pixel). **Custo medido (bancada da missão 3, ares-64): 51,3 -> 53,5 ms/quadro (fill I 6,2 -> 9,7 ms) com `LEAN`, por isso fica atrás da flag**; economia: 320 KB de RAM. Ainda é camada PS1: a VRAM de 1024x512 (agora sem a parte x < 320 nesse modo).
- **D2-9, z-buffer opcional (`-DD2_ZBUFFER`, desligado por padrão; o padrão continua a OT do PS1 fiel e o código sem a flag é idêntico)**: (1) superfície Z de 320x240x16 bits (150 KB, `surface_alloc`) anexada com `rdpq_attach` só na tela de jogo (menus de 512x480 não usam Z), limpa a cada quadro com `rdpq_clear_z(0xFFFC)`. (2) Z por vértice nos quads de chão e de prédios (pacotes `0xB4`/`0xB5`, caminho `rdpq` com TRIANGLE `|7`, Z no word 1 do vértice): `Z = 32767 - 24 * (65536/d)`, isto é, `1 - near/d` com near = 48, porque 1/d é linear na tela e o RDP interpola Z linearmente; quad opaco testa e escreve Z, semitransparente só testa. (3) Carros: o comando `D2G_Cmd_PolyGT3P` do RSP calcula o mesmo Z a partir do 1/W e manda o triângulo como `0x0F00`. O modo do RDP só testa Z nas primitivas que carregam coeficientes de Z (chave de modo com bit 0x1000); tudo o mais segue no modo antigo. `-DD2_ZBUFFER` liga sozinha `D2_WORLD_PERSP`, `D2_SUBPIXEL` e `D2_CAR_PERSP` (precisam da profundidade por vértice; os custos medidos de cada uma valem aqui, ver D2-8/D2-8b). `D2_GROUND_RSP` fica desligado com Z. **Custo medido (bancada da missão 3, ares-64): com `-DD2_ZBUFFER` (inclui sub-pixel, carros com perspectiva e prédios com perspectiva) computo 34,1 -> 38,4 ms, fill D 12,2 -> 13,8 ms, total 62,7 ms/quadro (15,9 fps); por isso fica atrás de flag.** Padrão verificado: estado idêntico nos 2169 passos e 8 hashes de imagem idênticos. **Ainda sem Z (declarado, segue a ordem da OT do PS1, ainda é a camada PS1 de ordenação):** sprites e retângulos (`SPRT`/`TILE`), céu, HUD, detritos, quads de chão feitos por `drawMesh`, triângulos de carro que não vão pelo caminho `0xB6` (B3 sem textura, perto do plano da câmera, textura que não é de 4 bits) e quads/triângulos de prédio que não coubem na janela de textura. **Fatia 4 (decalques com bias) bloqueada:** sombras, marcas de pneu e decalques (`shadow.c` etc.) são primitivos sem profundidade por vértice e entram na OT com escalas diferentes por tipo (`z>>3` em `shadow.c:405`, `(z0*2+z3*6)>>6` em `:469`, `z1` em `:878`); um Z derivado do balde da OT não é comparável com o Z por vértice do chão/prédios, então um bias ali esconderia decalques por engano. Fica sem Z (desenhados na ordem da OT, como no PS1); o caminho é capturar a profundidade na projeção de cada um desses emissores, trabalho separado.
- **D2-B1, pacotes PS1 por tipo (auditoria com contagem por arquivo e linha)**: com `D2_LOG=1`, `setPoly*/setSprt/setTile/setLine` contam por `arquivo:linha` (`[pks]`) e o despacho conta por código (`[codes]`). Missão 3 (ares-64), por quadro: `cars.c:252` GT3 209, `cars.c:134` F3 21, `cars.c:190` FT3 15, `cars.c:575` FT4 29, `sky.c:908` FT4 45, `motion_c.c:595` FT4 17, `shadow.c:384` FT4 9, mais ~160 FT4 `0x2C` de `draw.c/tile.c` (o código vem na palavra de cor `plotContext.colour`). **Fatia 1**: o triângulo gouraud dos carros (GT3) agora é pacote próprio `0xB7` (`D2_CARGT3_CODE`, mesmas 9 palavras, tratado por `d2_gt3_fast` sem decodificar comando de GPU do PS1); `[codes]` mostra `b7=209` e `34=0`. Prova no padrão: 2169 passos e 8 hashes idênticos; boot normal ok. **Continua camada PS1**: o layout dos campos ainda é o do POLY_GT3 (cor/xy/uv/clut/tpage por vértice) e o pacote ainda passa por `g_PrimTab` e pela OT de baldes; só o código de comando deixou de ser do PS1. Pendentes: F3/FT3 de carro e FT4 restantes (código embutido na cor), sprites/linhas/HUD (poucos por quadro). **Fatias 2 e 3**: FT3 e F3 opacos de carro viram `0xB8`/`0xB9` (`d2_direct_poly_c` com o comando equivalente fixo, sem ler comando do pacote) e a grade do céu (`sky.c:908`) vira `0xB3`; `[codes]` na missão 3: `b7=209 b8=15 b9=21 b3=45`, `34=0`. Prova no padrão (2169 passos, 8 hashes idênticos) e boot normal sem exceção para cada fatia; sem ganho nem perda de FPS medidos (mesmo caminho de desenho). **Ainda PS1 (bloqueado por ora, motivo concreto)**: ~215 FT4 `0x2C` por quadro (`draw.c/tile.c`: o comando 0x2C vem embutido na palavra de cor `plotContext.colour` e `setSemiTrans` troca para 0x2E; trocar exige auditar cada escrita), 24 FT4 semitransparentes `0x2E` (sombras/marcas), `cars.c:575` FT4 (semitransparência dinâmica), `motion_c/shadow/debris` FT4, sprites `0x64/0x66`, linhas, `DR_*`. `g_PrimTab1/2` (640 KB) e a OT de 4224 baldes **seguem em uso**: nenhuma RAM foi liberada, pois todos os tipos ainda são gravados nelas.
- **D2-B4, FT4 de quadro (0xBC/0xBE)**: todo `setPolyFT4` e as palavras de cor `plotContext.colour`/`f4colourTable`/`spriteColour` (draw.c, tile.c, debris.c, cars.c, job_fx.c, shadow.c) agora nascem como pacote proprio `0xBC` (opaco); `setSemiTrans` liga o bit 1 e vira `0xBE` (semitransparente, tratado por `d2_direct_poly_c` com o comando equivalente fixo). `[codes]` na missao 3 (boot normal): `bc=210 be=24 2c=4` (antes ~215 `2c` + 24 `2e`). Prova: 2169 passos de estado identicos a baseline de mesmo hash (o hash normaliza o byte de codigo 0xBC/0xBE como 0x2C/0x2E; baseline refeita com o mesmo hash) e 7 de 8 imagens identicas (a 8a, cc=2400, nao e alcancada pela ROM de medicao com hash nem pela baseline: a rota termina em ~2399 passos); boot normal sem excecao. Continua camada PS1: layout de campos do POLY_FT4, `g_PrimTab`/OT de baldes, FT4 estaticos (tela de carga, icone de CD, `FEmain`) com o comando 0x2C, sprites 0x64/0x66, linhas, `DR_*`, F4/G4/GT4 de HUD. `g_PrimTab1/2` seguem em uso (nada liberado).
- **D2-B5 (fatia 2), F4/G3/GT3/G4/GT4 proprios**: `setPolyF4` (0x28 -> 0xE8), `setPolyG3` (0x30 -> 0xF0), `setPolyGT3` (0x34 -> 0xF4), `setPolyG4` (0x38 -> 0xF8) e `setPolyGT4` (0x3C -> 0xFC) nascem como pacotes proprios (bit 1 semitransparente, bit 0 sem sombreamento); tambem o G3 de sombra (`shadow.c`), o GT4 de detritos e o F4 de prediosdistantes (`d2_vtxcache.cpp`). `d2_native_dispatch` os manda ao mesmo `d2_direct_poly_c` com o comando equivalente. Prova: `ver.sh b5b` 0 linhas de diferenca nos 3000 passos e 0 nas imagens; boot normal sem excecao. **Continua camada PS1**: o layout de campos dos POLY_* (cor/xy/uv no formato do GP0), F3/FT3 que nao sao de carro (0x20/0x24), DR_MODE/DR_TPAGE/DR_ENV (palavras de comando GP0 `0xE1..0xE6` decodificadas em `d2_native_drawenv`), `g_PrimTab1/2` e OT de 4224 baldes. Sem ganho de FPS medido.
- **D2-B5 (fatia 2b), DR_TPAGE (0xA6) e DR_ENV (0xA4) com campos proprios**: `setDrawTPage`/`SetDrawEnv` (PsyCross) deixam de montar palavras de comando GP0 (`0xE1..0xE5`) e gravam tpage, flags dtd/dfe, recorte, offset e janela de textura em campos proprios; `d2_native_drawenv_own` aplica a mesma mudanca de estado. Prova: `ver.sh b5g` 0 linhas de diferenca nos 3000 passos e 0 nas imagens; boot normal sem excecao. Obs.: `P_LEN` e 2 longs (tag de 8 bytes) no N64, a primeira tentativa errou o deslocamento e foi corrigida. **Continua GP0**: `DR_MODE`/`DR_AREA`/`DR_MOVE`/`DR_LOAD` (nao usados pelo jogo no caminho medido, exceto DR_LOAD de cluts). **Linhas (0x80..0x9F)**: so `overmap.c`, `director.c`, `motion_c.c` e `overlay.c` as geram; a cena do boot/missao 3 medida nao gera linhas, entao esse caminho so passou pela prova de estado. **Fatia 4 bloqueada, motivo concreto**: `g_PrimTab1/2` (640 KB) e a memoria onde os pacotes de TODOS os tipos moram (`current->primptr`) e a OT de 4224 baldes e a ordenacao por Z do GTE (`OTZ`); liberar/simplificar exige trocar o armazenamento por um fluxo de pacotes proprios e reprovar a ordem de desenho, o que a prova atual (estado + imagens identicos) nao cobre sem mudar a ordem. Nada liberado.
- **D2-B6 A1 (GTE, `plotCarPolyGT3Lit`)**: o triangulo de carro com luz dinamica passa a usar o cache de projecao (`d2_vc_car_b3`: xy, NCLIP e OTZ direto) e `D2X_PVL` para a posicao no espaco da camera da luz dinamica; os `d2x_setrgbc` mortos de `plotCarPolyB3/FT3/GT3/GT3Lit` saem (a cor vem do pacote, nao de registrador). Prova: `ver.sh a1` 0 linhas de diferenca de estado nos 3000 passos e 0 nas imagens (10); boot normal com `D2_LOG=1` sem excecao, 2 capturas. Obs.: a rota exercita pouco `GT3Lit` (so com `gEnableDlights`): a prova ali e a mesma conta de `d2x_proj`. `plotCarPolyGT3nolight` e codigo morto (`DYNAMIC_LIGHTING` esta definido; o linker o descarta).
- **D2-B6 A2..A4 + B1**: (A2) `DisplaySmoke` e `DisplaySpark` (`debris.c`), (A3) `DrawRainDrops` e `DisplayLightReflections`, e o registrador FC do GTE (`d2x_ldfc/stfc`, usado por `rndrasm.c` e `D2VpPrepass`) viram uma variavel propria `d2_camvec`, (A4) `DrawTyreTracks` (`shadow.c`) passam a usar uma camera local (`d2x_cam_mv` em `d2_xform.h`: rotacao + translacao proprias, sem carregar `d2xf.rot/tr`) e projecao direta `D2X_PV`, sem `ldv/rtps/rtpt/stsxy/stsz` do modelo. Prova (`ver.sh a2`, `ver.sh a3`): 0 linhas de diferenca de estado nos 3000 passos; imagens 10/10 (a2) e 9/9 (a3: a rota terminou em 3000 passos e nao chegou a 10a captura); boot normal com `D2_LOG=1` sem excecao. **B1, tabela de pacotes menor**: novo instrumento `[ORD]` (so em ROM de medicao, `-DD2_STATE_HASH`): hash FNV da sequencia (balde, tamanho, 1a/2a palavra) de todos os pacotes na ordem em que `DrawOTag` os despacha, por quadro, mais numero de pacotes e bytes usados. Medido em 3471 quadros da rota: media 24 KB e **pico de 40376 bytes por quadro** (~550 pacotes). `g_PrimTab1/2` passaram de 0x50000 para 0x38000 bytes cada (`D2_PRIMTAB_BYTES`, 229376): **-196608 bytes de BSS** (confirmado por `nm -S`: 0x38000 cada). Os limites do motor (`draw.c`/`main.c`: "livre < 40000..60000", relativos a `PRIMTAB_SIZE`) passam a valer a partir de 164..189 KB usados, 4x o pico medido (no PS1 original o buffer tinha 0x1e000). Estado e imagens iguais (a3). **Fica a ressalva**: o pico foi medido nesta rota (missao 50, cidade de dia), nao em todo cenario possivel; se algum cenario passar de ~164 KB o motor corta desenho pelos limites dele, como no PS1. A metrica `[heap] livre_aprox` do boot nao mudou (7182000), porque o heap tem arena de tamanho fixo; o ganho e BSS, nao heap. **Nao liberado**: a OT de 4224 baldes (66 KB) e o armazenamento ligado por balde: ja usa mapa de bits (`d2_otbits`, 1 KB) para so percorrer baldes usados; trocar por fluxo linear + ordenacao exigiria um sort por quadro (mais CPU) para ganhar 66 KB, e a prova de ordem ainda nao e igual entre execucoes porque a rota tem quadros de abertura que dependem do relogio.
- **D2-B6 A5 + icopt + prova de ORDEM**: `ShowFlare`, `ShowLight`, `ShowGroundLight`, `RoundShadow`, `DisplayWater` (`debris.c`) e `TannerShadow` (`motion_c.c`) usam camera local (`d2x_cam_mv`) e `D2X_PV`, sem `SetRotMatrix/SetTransVector/ldv/rtpt/stsxy` do modelo. Prova (`a5`, ROM com `[ORD]` e `hot.ld` recalibrado): estado 0 diferencas em 2976 passos; 9 imagens identicas (a rota parou antes da 10a captura, a ROM de medicao com hash e mais lenta); **ordem de desenho `[ORD]` por passo (hash balde/tamanho/palavras, nos, bytes) identica em 2971 passos comuns contra a ROM `a4` (sem A5, sem icopt)**: 0 diferencas; boot normal sem excecao. icopt: bancada 58,7 -> 52,1 ms/quadro (I 13,5 -> 5,6 ms; D 11,2 ms, medido com outra emulacao concorrente na maquina, entao sem ganho/perda de computo atribuivel aos lotes). **Ainda no modelo `d2xf` (declarado)**: `SetRotMatrix/SetTransVector` como camera corrente compartilhada entre ~85 chamadas (carros, `DoCivHead`/`newRotateBones`/`DrawSprite`, `PlacePoolForCar`, `ShowCarlight`, `HandleBirds`, `event.c`, `LIBGTE.C`): sao passagem de estado entre funcoes, trocar exige passar a camera como parametro em cada uma. **VRAM/SPU (auditoria de codigo)**: VRAM x<512 e x>=512 ja em formato RDP, sem copia sombra (`d2_vram.h`), paletas em pool; continua o enderecamento por coordenada de VRAM do PS1 nos dados do jogo (tpage/clut/UV). SPU: `SpuWrite` so devolve o tamanho (nao ha RAM de SPU), 24 vozes em tabela (`psyx_backend.cpp`), envelope ADSR do PS1 aproximado so com `-DD2_SPU_ADSR` (desligado). Nada novo implementado nesses dois.
- **D2-B7 fatia 1 (F3/FT3 que não são de carro viram pacotes próprios)**: `setPolyF3` (0x20 -> 0xA8) e `setPolyFT3` (0x24 -> 0xAC) nascem como pacotes próprios (bit 1 semitransparente, bit 0 sem sombreamento); os de carro seguem `0xB9/0xB8`. `d2_native_dispatch` os manda ao mesmo `d2_direct_poly_c` com o comando equivalente (código - 0x88). Prova: a dobra de códigos do hash de estado ganhou 0xA8..0xAF, então a referência de estado foi regerada com a mesma dobra e o código antigo (`s_ref3` nova); `ver.sh b7a2` = 0 diferenças nos 2965 passos comuns e imagens iguais (só a 10ª captura, ausente na ROM de hash lenta, como antes); boot normal `D2_LOG=1` sem exceção, 2 capturas, `[codes]` mostra `ac=2 ae=1`. **Continua camada PS1**: layout de campos dos POLY_* (cor/xy/uv no formato GP0), DR_MODE/DR_AREA/DR_MOVE/DR_LOAD (palavras GP0), `SetRotMatrix/SetTransVector` como câmera corrente (~85 chamadas, `d2xf`), `g_PrimTab1/2` (0x38000 cada) e a OT de 4224 baldes. Sem ganho nem perda de FPS medidos (mesmo caminho de desenho); itens 2 a 5 do bloco ficam pendentes (nenhum foi provado nesta sessão).
- **D2-B5 (fatia 3), auditoria de transparencia dos FT4**: `cars.c:575` (rodas: palavras `dim`/`bright`/`0xBC000000`, sempre opacas), `motion_c.c:595` (so `setPolyFT4`, opaco), `shadow.c:384` e `debris.c` (todos via `setSemiTrans`/`SetSemiTrans`, que ligam o bit 1 e viram `0xBE`) conferidos no codigo: nenhum escreve o byte de codigo por fora do bit 1/0, entao a transparencia segue o bit como no PS1; prova indireta: estado e 10 imagens identicos (`ver.sh b5g`). Nao ha mudanca de codigo. **Proxima camada PS1 (nao iniciada)**: GTE restante em `d2xf` (`plotCarPoly*`, `motion_c.c`, `debris.c`, `draw.c`, `rndrasm.c`, `LIBGTE.C`), VRAM 1024x512, SPU.
- **D2-B5 (fatia 1), sprites e linhas proprios (0xC0..0xDF, 0x80..0x9F)**: `setSprt/8/16` e `setTile/1/8/16` agora nascem como pacotes proprios `0xC0..0xDC` (= codigo PS1 + 0x60) e `setLineF2/G2/F3/G3/F4/G4` como `0x80..0x9C` (= codigo PS1 - 0x40); `setSemiTrans`/`setShadeTex` seguem ligando os bits 1/0. `d2_native_dispatch` decodifica pelo mesmo caminho de rect/line de antes (sem emular GPU). Prova: `ver.sh b5a` = 0 linhas de diferenca nos 3000 primeiros passos de estado contra a baseline de mesmo hash e 0 diferencas nas imagens comparadas (a 8a imagem, cc=2400, volta a ser comparada: a rota de medicao agora tem 300 s e ~3050 passos, 10 imagens); boot normal `D2_LOG=1` sem excecao, `[codes]` mostra `c4=2 c6=36`. **Continua camada PS1**: F4/G4/GT4 de HUD, G3 de debris, `DR_MODE/DR_ENV`, FT4 de cars/motion/shadow ainda sem auditoria de transparencia, `g_PrimTab1/2` (640 KB) e OT de 4224 baldes seguem em uso (nada liberado). Sem ganho de FPS esperado nem medido.
- **icopt após D2-1i e as opções opcionais**: layout do icache recalibrado (`hot.ld`): bancada da missão 3 52,2 -> 50,9 ms/quadro (pacing de 3 VBlanks), preenchimento I 10,2 -> 5,8 ms.
- **Pendente (não iniciado, sem alteração no código)**: z-buffer opcional, largura de linha variável no `SET_TEX_IMAGE` (área x<320 da VRAM, ~320 KB), agrupamento por textura, pacotes PS1 e OT restantes, causa dos +7,5 ms do ADSR. Nada disso é declarado como nativo.
- **GTE D2-1k/D2-1l: `DrawExplosion` (`job_fx.c`) e os ossos dos pedestres (`DrawCiv`, `motion_c.c`) projetam direto** (`D2X_PV`, sem SXY/SZ/MAC do modelo de registradores): estado idêntico em 2169 passos e 8 hashes de imagem idênticos; computo 33,67 ms (sem diferença mensurável, o mesmo valor de antes dentro do ruído). Ainda camada PS1 (modelo `d2x_*`) em `tile.c`, `event.c`, `cars.c` (iluminação), `sky.c`, `targets.c`, `DisplayWater` e o restante de `motion_c.c`.
- **GTE D2-1j: `ShowFlare` e as 4 funções de brilho/luz de `debris.c` projetam direto** (`D2X_PV`, sem V0..V2/SXY/SZ/MAC do modelo de registradores): estado idêntico em 2169 passos e 8 hashes de imagem idênticos; computo 33,69 -> 33,75 ms (ruído: a rota de teste quase não exercita brilhos). Nativo vale mesmo sem ganho medido. Continua sendo camada PS1 neste arquivo: `d2x_*` em `DisplayWater`, `tile.c`, `motion_c.c`, `cars.c` (iluminação), `event.c`, `job_fx.c`, `targets.c`, `sky.c`.
- **GTE D2-1i: `sQuad` (brilho de semáforo/luz, `shadow.c`) projeta direto** (`D2X_PV`, sem LDV3/RTPT/RTPS/STSXY/STSZ do modelo `d2xf`): estado idêntico em 2169 passos, 8 hashes de imagem idênticos, computo 31,93 -> 31,90 ms (ruído). A rota de teste pode não exercitar o brilho (é uma luz noturna): a prova aqui é a equivalência da conta (`d2x_proj` é a mesma usada nos lotes anteriores, mesma ordem de vértices e de Z). Continuam no modelo `d2xf` (**ainda emulado**): resto de `debris.c`, `job_fx.c`, `event.c`, `motion_c.c`, outros trechos de `shadow.c`, `targets.c`, iluminação de `cars.c`, céu (lens flare, domo) e variantes B4/FT4/GT4 dos carros.
- **D2-6, envelope ADSR do SPU (`-DD2_SPU_ADSR`, desligado por padrão)**: `SpuSetVoiceAR/DR/SR/RR/SL` e os modos agora são guardados por voz e um envelope contínuo (ataque linear, decaimento/sustentação/liberação exponenciais ou lineares, com as fórmulas de passo e ciclo do hardware do PS1) multiplica o volume da voz do mixer; o key-off passa pela fase de liberação em vez de cortar. Só atua em voz que o jogo configurou com ADSR. **Medido na bancada da missão 3: computo 31,93 -> 39,44 ms (+7,5 ms)** por causa de mais vozes ativas/mudanças de volume no mixer, causa não investigada a fundo; por isso fica desligado e **o SPU continua declarado como fachada** (ADSR, reverb e laço do PS1 não são nativos; volume mestre fixo 0,22). Não foi possível ouvir o resultado (o ares-64 não toca som): precisa de teste no console.
- **D2-3, estado da VRAM (medido com `-DD2_TEX_STATS`, missão 3)**: a VRAM já não tem cópia "sombra", paletas vivem num pool e as texturas já ficam no formato do RDP; os ~1 MB de `d2_vramLc/R` são a **única** cópia das páginas de textura. As colunas x < 320 (área de framebuffer do PS1, 320 KB) só recebem 3 a 7 escritas e 1 a 78 leituras (de `MoveImage`/`StoreImage`) em 20 s + boot: são candidatas a sair, mas exigem o microcódigo aceitar largura de linha diferente de 1024 bytes no `SET_TEX_IMAGE` (largura fixa em `rsp_d2gpu.S`) e um teste dos menus/telas de carregamento; **não feito**. O ganho seria só RAM, não FPS (já há 1174 KB livres).
- **Projeção dos prédios no RSP** (`rsp_d2vp.S`, `d2_rspproj.cpp`): assim que a lista de prédios do quadro fica pronta, a CPU monta a câmera de cada um e o RSP, que estava livre nesse trecho do quadro, projeta todos os vértices enquanto a CPU desenha objetos animados, sprites e o chão. A conta é a mesma da CPU, bit a bit (a divisão vira 17 passos de subtração, 8 vértices por vez): estado idêntico nos 2169 passos da rota e as 8 capturas com o mesmo hash de imagem. Projeções na CPU por quadro: 1724 → 763. Ladrilhos do chão no RSP foram medidos e descartados (~6 vértices por modelo não pagam o custo fixo do pedido).
- **Cache de dados sem conflitos com a pilha**: o histórico de recargas por endereço do ares-64 mostrou a pilha dos laços de desenho nos mesmos índices do cache de dados que as tabelas do envio de polígonos (`s_cellPref`, `s_bank`, `d2_clut_cell`) e que variáveis da fila do RSP da libdragon; elas se expulsavam a cada polígono. As tabelas foram para um bloco fixo logo depois da âncora de 8 KB e as variáveis da fila para o começo do `.sbss` (`tools/icache_layout/data_sections.ld`). Cache de dados na missão 3: 9,6 → 8,1 ms por quadro.
- **Divisões trocadas por multiplicação no corte de quads grandes** (`rsp_ft4_split`): exata para todo numerador possível (verificado exaustivamente); eram ~0,6 ms por quadro de divisão.
- **Paletas sem esperar o RDP**: quando uma paleta usada nos dois últimos quadros precisa ser reescrita, a versão nova vai para um anel de cópias, em vez de esperar o RDP ficar ocioso (eram duas esperas de ~0,8 ms por quadro na missão 3).
- **Ordem do código pelo simulador do cache de instruções** (`tools/icache_layout`): um traço exato do ares-64 alimenta um simulador do cache de 16 KB (reproduz as recargas do traço com erro de ~0,03%) e uma busca escolhe a ordem de todas as ~440 funções que rodam no quadro. Com todas em ordem fixa, mudar código fora do quadro não desloca o código do quadro (testado: +1 KB de código frio, mesmo resultado). Substitui `tools/hot_layout_a64.py`.
- **Mixer de áudio no máximo a cada 1 ms**: os laços de desenho chamavam o mixer ~500 vezes por quadro; agora ele só trabalha quando passou 1 ms. Falta confirmar de ouvido no console.
- **Âncoras do cache de dados**: `.data` e `.bss` começam em múltiplos de 8 KB, então o custo do cache de dados não muda mais a cada build só porque o código mudou de tamanho.
- **Bancada da missão 3** (`-DD2_BENCH_IDLE`, ponto de um savestate na Chicago, sem ninguém no controle): histograma do trabalho de cada quadro a cada 60 quadros (`[quadro]` no log).
- **Resultado** (ares-64): missão 3, 20 s a partir do ponto do save: 55,3 → 50,7 ms por quadro (18,1 → 19,75 fps), cache de instruções 8,7 → 5,2 ms, cache de dados 9,1 → 8,1 ms. Rota da missão 50, 90 s: 19,10 → 19,82 fps. No trecho do save, a média do trabalho por quadro (janelas de 60 quadros) ficou em 46,9 / 48,9 / 50,6 ms; a última janela ainda tem metade dos quadros acima de 50 ms.
- **Verificação de estado por quadro** (`-DD2_STATE_HASH`, só em ROM de medição): a cada quadro de lógica na rota de teste, hash das variáveis do jogo (faixas tiradas do `.map` por `tools/state_ranges.py`), com `[STATE] cc=N h=...` no log. Ficam de fora o que depende do relógio e não do jogo (contadores de VBlank, motor de som, tabelas de carga assíncrona de textura); o streaming fatia por itens em vez de tempo de CPU nessa build. Duas ROMs com o mesmo código e layouts diferentes dão o mesmo hash nos 2169 passos da rota.
- **Layout de código quente pelo perfil exato do ares-64**: `hot.ld` gerado por `tools/hot_layout_a64.py` a partir do perfil por função (tempo próprio por byte, um grupo de 16 KB). Na rota: custo médio do quadro 53,4 → 52,3 ms, cache de instruções 13,1 → 12,7 ms por quadro, mediana 19,0 → 19,3 fps; estado idêntico nos 2169 passos e as 7 capturas da rota com o mesmo hash de imagem.
- **Testado e descartado**: posições fixas no cache de dados para a pilha, `heap` e `player` (três variantes, todas piores: +0,8 a +1,8 ms de cache de dados por quadro). Os conflitos que sobram com a pilha vêm de `g_PrimTab1/2` e `d2_ot_pool`, que varrem ~1000 linhas cada e não se resolvem com posição. Cargas de paleta e janela de textura: um rastro do desenho (`-DD2_UPTRACE`, `tools/upload_sim.py`) mostra que as cargas de paleta já estão a 5% do mínimo teórico e as de janela também a 5% (o resto exigiria varrer a OT antes de desenhar); um atalho no caminho rápido da paleta não mudou o custo.
- **Fundo do menu corrigido no console real**: o fundo dos menus aparecia quebrado no N64 (faltava um pedaço, que surgia embaixo), mas normal no Ares. O microcódigo `rsp_d2gpu.S` agora emite os `SYNC_TILE`/`SYNC_PIPE` que o RDP exige nos comandos crus de paleta e de janela de textura, como a rdpq faz; validador da rdpq limpo no menu.
- **Logos, menus e telas de carregamento sem blocos trocados no console real**: um pedaço da imagem saía com o conteúdo de outro bloco (o "D" do título no topo da tela de "Carregando", um retângulo preto no texto legal), só no N64 real. Fora do jogo, a CPU agora espera o RDP terminar antes de cada carga de textura ou paleta; a imagem no Ares é idêntica e o jogo não muda (−0,2%, ruído). Confirmado no console.
- **Vídeos mais nítidos no mesmo espaço**: os 33 vídeos são convertidos em MPEG-1 com duas passadas, escolha de blocos por taxa-distorção, quadro-chave a cada 10 s e redução Lanczos (mesmos 192×144 a 24 quadros por segundo). O espaço total ficou igual (23,8 → 23,6 MB) e a qualidade subiu em todos: em média +1,3 dB de PSNR (31,7 → 33,0) e SSIM 0,900 → 0,921. A conversão usa uma thread, então o mesmo disco gera sempre o mesmo arquivo. Os vídeos do PS1 já são 30 quadros por segundo reais, sem quadros repetidos para aproveitar.
- **Menos trocas de overlay do RSP**: carga de paleta (LoadTlut) e imagem da janela de textura passaram para o overlay d2gpu; trocas de microcódigo caíram de 507 para 110 por quadro.
- **Otimização de CPU (Etapa 1)**: `-ftrivial-auto-var-init=uninitialized` nos arquivos quentes (−1,5% de tempo na rota de teste); `-O3` foi testado e descartado (+4,1%).
- **RAM recuperada**: bitmap da tabela de ordenação (OT) só sobre o pool dos dois OTs (128 KB → 1 KB) e metade esquerda da VRAM numa cópia só (−512 KB); cache de LEVPACK com 4 blocos por padrão (−2,0%, p95 −4%). Imagem idêntica (mesmo hash de quadro).
- **Teto de carros também na missão 2**: o limite global de trânsito agora vale durante a perseguição gravada (de 13 para 6 carros de trânsito), com prioridade roteiro > polícia > trânsito.
- **HUD de diagnóstico** (`-DD2_DPC_HUD=1`, só em ROM de diagnóstico): 8 linhas na tela — FPS, % do RDP ocupado, % da TMEM ocupada, % do quadro gasto pela CPU, minutos desde que o console ligou, nível de procurado (%), viaturas ativas e carros ativos. L+R+Start liga/desliga. As linhas 2 e 3 só medem no console real.
- **Opções experimentais desligadas por padrão**: sync seletivo do RDP no microcódigo (`-DD2_SYNC_SELETIVO`), estatísticas de atlas/VRAM (`-DD2_TEX_STATS`), sessão longa em loop (`-DD2_BENCH_LOOP=N`) e troca de missão/cidade com medição de heap (`-DD2_DIAG_TROCA=N`). Os três últimos são só para builds de medição.
- **Lentidão progressiva investigada**: 20,7 minutos de jogo contínuo no Ares não mostraram queda (última volta −0,2% contra a primeira); heap, cache de texturas, fila de streaming, áudio e número de carros ficaram estáveis. O HUD de diagnóstico serve para confirmar no console real.
- **A ROM de jogar não muda com nenhuma das opções acima**: elas só entram quando o sinalizador é passado.

Para gerar a ROM de diagnóstico com o HUD:
```bash
bash build.sh D2_EXTRA="-DD2_DPC_HUD=1"
```
(no Windows: `build_d2.ps1 -Extra '-DD2_DPC_HUD=1'`)

### Atualizações Recentes (novembro de 2026)
- **Ritmo de quadros estável**: O jogo trava em no máximo 20 FPS por padrão (`FRAME_PACE=3`, intervalo mínimo de 3 VBlanks), com menos oscilação entre quadros. `FRAME_PACE=0` libera o ritmo.
- **Otimizações de CPU/RSP**: Paletas validadas por célula de VRAM, spool de fase fatiado entre quadros, leitura de LEVPACK por DMA, microcódigo RSP fatorado (mais IMEM livre) e POLY_FT3 transformado no RSP.
- **Distância de desenho equilibrada** (`DIST_BAL=1`, padrão): prédios visíveis até 16.000 unidades e decididos pela célula inteira (nada de prédio aparecendo pela metade), mobília de rua (postes, árvores, objetos quebráveis) até 7.000, modelo simplificado do prédio a partir de 6.000 e detalhe completo de perto. O chão a pé não é afetado. `DIST_BAL=0` volta às distâncias originais.
- **Correção de texturas embaralhadas**: Prédios que ficavam com textura trocada depois de muito tempo na mesma fase (validação de paleta usava a posição errada).
- **Texto dos menus legível**: O texto do frontend é desenhado sólido, sem a semitransparência que o deixava apagado.
- **ROM de jogar limpa**: Sem log na tela durante o carregamento e os vídeos, sem aviso de travamento e sem contador de FPS. Tudo isso só existe nos builds de medição (`-Log` / `-Bench`, `D2_LOG=1`).
- **Repositório enxuto**: Só ficam os arquivos necessários para compilar a ROM (código do port, patches do motor, conversores de mídia e scripts de build).

---

## Nativo vs. camada de PS1 (auditado em 22/12/2026)

Regra do projeto: **nada emulado, tudo nativo**. Só se chama algo de nativo depois de provar no código e no ELF o que ainda roda como camada do console original. Esta seção é o resultado dessa auditoria; o que está aqui como "camada de PS1 ainda ativa" **não é nativo**. A prova é reproduzível: `nm` no ELF (`d2_n64.elf`), `grep` no motor já remendado (`port/redriver2`), e a contagem de chamadas por função nas janelas de perfil do ares-64 (`tools/audit_ps1_layer.py`, com `prof.js`/`idleprof.js`). Janelas usadas: bancada da missão 3 (20 s e 70 s desde o boot) e uma ROM de teste que toca os 33 vídeos (`-DD2_TEST_FMV`). Medido no ares-64, que não é o console real; o console é a prova final.

**Resumo honesto.** O que roda no VR4300 é código C compilado para MIPS, sem interpretador nem recompilação dinâmica de CPU, e o CD, os vídeos, o XA e os saves já não têm camada de hardware do PS1. Mas o port ainda carrega **a interface e os formatos de dados do PS1** em três lugares grandes: o modelo de operações do GTE em software (RTPS/RTPT/NCLIP/AVSZ, em ponto fixo do GTE), os pacotes de GPU do PS1 em tabelas de 640 KB mais a OT, e a VRAM do PS1 como imagem de 1 MB na RDRAM; o SPU é uma fachada que só repassa volume, altura e liga/desliga ao mixer.

| Parte | Nativo provado | Camada de PS1 ainda ativa | Não provado / lacuna |
|---|---|---|---|
| **GTE** (D2-1) | Nenhum `gte_*` no motor (0 ocorrências em `Game/`); `PsyX_GTE.cpp` (961 linhas, o emulador de registradores) não compila e não há símbolo `PsyX_GTE` no ELF; cabeçalhos `gtereg/gtemac/inline_c` trocados por `d2_xf.h`; sem registrador numerado, sem decodificação de opcode; `USE_PGXP=0`. Física, colisão e câmera usam `d2_xform.h` (produto matriz x vetor direto, 64 bits, sem estado). | **O conjunto de operações do GTE continua existindo como funções**: `d2x_rtps` (38 usos no motor), `d2x_rtpt` (32), `d2x_nclip` (13), `d2x_avsz3/4` (14), `ncc*`, `mvmva`, sobre uma estrutura de estado `d2xf` (200 bytes no ELF: matrizes, `MAC`, `IR`, fila de 3 XY e 4 Z, `OTZ`). Aritmética idêntica à do GTE: ponto fixo 12 bits, saturações, divisão UNR com tabela de 257 bytes (`d2_unr_table`). **Detalhe medido:** a projeção do desenho (`vc_proj`, 773 por quadro) **não** usa o modelo: é matemática própria com uma divisão `divu` (diferença <= 1/65536 em h em relação ao UNR), e as ~52 ocorrências em código `*_orig` (originais substituídos pelo cache de vértices) não estão no ELF (o linker as descarta). O modelo `d2xf` ainda é executado por cerca de 28 funções vivas (ex.: `DisplayDebris` 45 mil chamadas nas janelas, `FrustrumCheck16`, `Apply_InvCameraMatrix*`, `DrawWheelObject`, `plotCarPoly*`, `PlotModelSubdivNxN`, `PlotHorizonMDL`, `DrawLensFlare`, `DrawCiv`). `MulMatrix0` (92/quadro) e `FrustrumCheck/FrustrumCheck16` (155/quadro) já usam produto de matrizes direto, sem passar pelo modelo (22/12/2026; estado idêntico nos 2169 passos, 8 capturas com o mesmo hash, tempo igual: 50,7 → 50,8 ms/quadro, dentro do ruído). A API libgte do PS1 continua viva e executando (`RotTrans` 25/quadro, `MulMatrix0` 92/quadro, `RotTransPers`, `ApplyRotMatrixLV`, `SquareRoot0`, `ratan2`, seno/cosseno em tabela de 4096 ângulos). Tipos `SVECTOR/MATRIX` do PS1 (int16). | Flags de estouro do GTE não são calculadas (valem 0): igualdade com o hardware nesse ponto não foi provada, só com a versão anterior do port. |
| **PsyCross** (D2-4) | Compilam só 7 arquivos (`ABS, LIBGTE, LIBAPI, LIBGPU, LIBSN, LIBMCRD, LIBSPU`) mais `half_float`. Removidos do build: `gpu/`, `render/`, `audio/`, `pad/`, `util/`, `LIBCD`, `LIBPAD`, `LIBETC`, `INLINE_C` (OpenGL/SDL/GPU soft do PsyCross). `LIBAPI.C` (61 funções: eventos, contadores, threads, BIOS) tem **0** funções no ELF; `LIBSN.C` **0**. `LIBMCRD.C`: só `MemCardInit` (zera variáveis). | API do PsyQ do PS1 como interface do motor, com funções que executam: `LIBGPU` 21 de 24 no ELF executaram (`PutDrawEnv`, `PutDispEnv`, `ClearOTagR`, `ResetGraph`, `SetDefDrawEnv`, `LoadClut`, `StoreImage`...), `LIBGTE` 14 de 20, `LIBSPU` 23 de 28. Camada de tela do PsyX mantida pelo port: `PsyX_BeginScene/EndScene/WaitForTimestep`, `DrawOTag`, `DrawSync`, `VSync`/`VsyncProc` (1 por quadro). Controle: API `UpdatePadData`/`Pads` do PS1 sobre o `joypad` da libdragon. | O PsyCross de origem é o próprio "emulador/compat do PS1": o que sobra dele não foi reescrito, só enxugado. |
| **CD / XA / FMV / saves** (D2-5) | **CD:** `USE_CD_FILESYSTEM=0`; **0** símbolos `Cd*` no ELF (`CdControl/CdRead/CdSync...`); sem CdInit. **Dados:** DragonFS + `LEVPACK.BIN` (LZ4, 98 leituras de setor e 180 leituras de bloco LZ4 em 70 s de boot). **FMV:** os 33 vídeos viram MPEG-1 offline e rodam no decodificador RSP da libdragon (`rsp_mpeg1_*`, 562 mil blocos nos testes); sem MDEC, sem STR em tempo de execução; 34 reproduções, 49-50 quadros por vídeo em 2 s. **XA:** faixas convertidas offline para WAV64 (`/XA64/B*_T*.wav64`) e tocadas num canal do mixer; sem decodificador XA-ADPCM. **Saves:** SRAM de 256 kbit, 2 fichas de 8 KB com soma de verificação (`d2_save_read/write`; `d2_save_read` executou); o jogo não passa por cartão de memória do PS1. | O disco ainda define **como os dados são pedidos**: o spool do motor lê "setores" de 2048 bytes de arquivos do nível (`d2_read_sectors` 98 chamadas, `UpdateSpoolPC`), `InitCdIcon` (ícone do CD) executa, e `PrepareXA/PlayXA/HandleRequestedXA/XAPrepared/PrintXASubtitles` (API de XA do PS1, `XAPrepared` 0,6 por quadro) controlam o canal. **Todos os formatos de dados são os do PS1** (modelos, texturas de 4/8 bits com CLUT, mapas). `MemCardInit` ainda executa (sem efeito). | Qualidade do áudio XA e dos vídeos no console real: não verificada nesta auditoria (o ares-64 não toca som); o console do usuário é a prova. |
| **SPU** (D2-6) | Sem RAM de SPU e sem ADPCM do PS1 em tempo de execução: SFX e música do XM viram `wav64` VADPCM offline (`tools/convert_*_wav64.py`) e tocam no mixer RSP da libdragon (`mixer_*`, 24 vozes + 1 canal de XA). `PsyX_SPUAL_Write` não grava nada. | **A API de SPU do PS1 está viva**: `SpuSetVoiceAttr` 7/quadro, `SpuSetKey`, `SpuGetKeyStatus`, `SpuSetVoiceVolume/Pitch`, com `d2_spu_apply_voice` 13/quadro (volume ±0x4000, altura 4096 = 44,1 kHz, endereço de voz com marca `0x40000000`/`0x20000000` em vez de endereço de SPU RAM) e um "SPU RAM" de 128 KB que é só um contador de alocação (`PsyX_SPUAL_Alloc`). | **Funções do SPU não implementadas**: o envelope ADSR (`SpuSetVoiceAR/DR/SR/RR` chegam e são ignoradas), reverb (`SpuSetReverb*` vazios), endereço de laço do PS1 (guardado, sem uso), volume mestre fixo `0.22` (constante do port). O som não é bit a bit o do PS1. |
| **GPU / OT / VRAM** (base de D2-2 e D2-3) | Sem o conversor de pacotes do PsyCross (`PsyX_GPU.cpp`) nem OpenGL; OT em vetor de baldes (`d2_ot_pool`) em vez de lista ligada; paletas viram handles de um pool (`d2_clut_pool`); desenho pelo microcódigo próprio `rsp_d2gpu.S` e `psyx_rdp.cpp`; projeção de prédios no RSP (`rsp_d2vp.S`). | **Pacotes em tabelas de primitivas** `g_PrimTab1/2` (320 KB cada, 640 KB): por quadro na missão 3 (ares-64, log `[prims]`), ~90 quadriláteros de chão e ~470 de prédio já usam **pacote próprio do port** (código `0xB3`/chão, 36 bytes, não é comando de GPU do PS1; `d2n_set_ft4` em `d2_vtxcache.cpp`), e ~200 ainda são **pacotes de GPU do PS1** (`POLY_GT3`, `POLY_G4`, `SPRT`, `TILE`... de carros, céu, detritos, HUD) e **dois OTs de 4224 baldes** (`d2_ot_pool`, 66 KB) ordenando por Z do GTE (`OTZ`); `DrawOTag` percorre a OT e `d2_native_dispatch` (777 por quadro na missão 3) decodifica o código de cada pacote. **VRAM do PS1 como imagem de 1024x512 de 16 bits** (`d2_vramLc` e `d2_vramR`, 512 KB cada, ~1 MB), com `LoadImage` (107 chamadas em 70 s de boot), `StoreImage`, `MoveImage` por cópia. A conversão de formato (nibbles/bytes para o RDP) ocorre uma vez, no `LoadImage`; o custo por polígono é a gestão da janela 64x64 e das paletas na TMEM (`upload_win` 757/quadro, `upload_pal_bank` 770/quadro). | O custo por quadro dessa camada na missão 3 (ares-64): `d2_native_dispatch` 2,2 ms + `d2_native_ft4_inner` 3,5 + `upload_win` 2,3 + `upload_pal_bank` 1,6 + `rsp_ft4` 2,5 = ~12 ms de 50,7 ms. |

**Correção de texto anterior.** O README dizia "GTE removido" e "renderização direta no RDP com o motor Tiny3D". O primeiro vale só para registradores e opcodes (ver a linha de GTE acima); o segundo estava errado para o build padrão: o caminho Tiny3D (`D2_T3D_WORLD`) fica desligado por padrão e o desenho usa o microcódigo próprio `rsp_d2gpu.S` e o RDP direto (`psyx_rdp.cpp`).

---

## Arquitetura Técnica

```
                    ┌────────────────────────────┐
                    │    REDRIVER2 Game Engine   │
                    │   (Física, IA, Câmera)     │
                    └─────────────┬──────────────┘
                                  │
                    ┌─────────────┴──────────────┐
                    │  Camada de Port N64 / GTE  │
                    │  (Transformações Nativas)  │
                    └──────┬──────────────┬──────┘
                           │              │
           ┌───────────────┴────┐   ┌─────┴────────────────┐
           │ Tiny3D / RDP Direct│   │  libdragon Subsystems│
           │  (Rasterização)    │   │ (DragonFS, Audio/SFX)│
           └────────────────────┘   └──────────────────────┘
```

1. **CPU VR4300 @ 93.75 MHz**: Executa o código C nativo compilado pelo GCC MIPS64. As rotinas da GTE (Geometry Transformation Engine) do PS1 foram substituídas por operações trigonométricas e matriciais nativas de 32/64 bits com ordenação de funções para máximo aproveitamento do cache de instruções (16 KB L1 icache).
2. **Reality Coprocessor (RCP - RSP / RDP)**: O RSP processa listas de comandos de display através de microcódigos modernos do libdragon/Tiny3D, enquanto o RDP desenha texturas em 16-bit RGBA com filtragem de ponto e correção de perspectiva de textura.
3. **Gerenciamento de Memória**: O jogo original foi projetado para a arquitetura de 2 MB de RAM do PS1. No N64, o heap de fases, tabelas de modelos e buffers de vértices foram recalibrados para operar confortavelmente dentro do limite seguro dos 8 MB da RDRAM.
4. **DragonFS (DFS)**: O sistema de arquivos do cartucho armazena texturas, tabelas de colisão, modelos e áudio convertidos, lidos diretamente via DMA de cartucho sem latência mecânica de CD-ROM.

---

## Requisitos de Sistema

### Para Jogar
- **Hardware Real**: Console Nintendo 64 com acessório **Expansion Pak (8 MB de RAM)** instalado + Flashcart (EverDrive-64 v2.5+, EverDrive-64 X7, SummerCart64 ou ED64Plus).
- **Emulador**: [Ares](https://ares-emulator.github.io/) (versão v138 ou superior recomendada, com Expansion Pak ativado). Outros emuladores compatíveis com microcódigos RDPQ modernos do libdragon (ex.: simple64) também são suportados.

### Para Compilar
- **Sistema Operacional**: Linux (Ubuntu 22.04 LTS / 24.04 LTS) ou Windows 10/11 com **WSL2** (Ubuntu).
- **Compilador e SDK**:
  - `mips64-elf-gcc` (GCC 14+ ou GCC 16+ do libdragon toolchain).
  - [libdragon](https://github.com/DragonMinded/libdragon) (branch `preview`, com ferramentas instaladas em `/opt/libdragon`).
- **Dependências de Build**:
  - `python3` (para scripts de extração e empacotamento).
  - `ffmpeg` e `ffprobe` (para conversão de áudio XA e cinemáticas FMV).
  - `git` e `make`.

---

## Obtenção e Preparação dos Discos

Para extrair os recursos originais do jogo:

1. Obtenha a imagem de disco do **Driver 2 (PlayStation 1, Disco 1)** no formato binário bruto (`.bin` com 2352 bytes por setor).
2. Crie a pasta `data/` na raiz do projeto (caso não exista).
3. Renomeie e posicione o arquivo como:
   ```
   data/Driver2CD1.bin
   ```
4. *(Opcional)* Se desejar cinemáticas ou conteúdos adicionais do Disco 2, forneça o caminho através da variável `CD2=/caminho/Driver2CD2.bin` durante a compilação.

---

## Instruções de Compilação

### 1. Clonar o Repositório com Submódulos

```bash
git clone --recurse-submodules https://github.com/Sunshinin11/Driver-2-N64.git
cd Driver-2-N64
```

Se você já clonou sem a opção recursiva, inicialize os submódulos:
```bash
git submodule update --init --recursive
```

### 2. Configurar o Motor REDRIVER2

Execute o script de preparação para baixar e aplicar os patches de compatibilidade no motor do jogo:

```bash
bash setup_engine.sh
```

Esse script realiza:
- Clone/atualização do commit fixado do REDRIVER2 e PsyCross.
- Ajuste de chamadas de trap de CPU para o MIPS VR4300.
- Execução de `patch_engine.py` para compatibilidade de endianness, ajustes de limites de memória e ganchos gráficos.

### 3. Compilar a ROM

Com o arquivo `data/Driver2CD1.bin` presente, execute:

```bash
bash build.sh
```

O processo irá:
1. Extrair os arquivos de fase, modelos, texturas e tabelas do CD1 para a pasta `filesystem_d2/`.
2. Converter amostras sonoras e falas XA para o formato nativo WAV64.
3. Compilar todos os módulos em C/C++ gerando o executável ELF otimizado.
4. Empacotar o sistema de arquivos DragonFS e gerar a ROM final: **`d2_n64.z64`**.

Para limpar os binários e recompilar:
```bash
bash build.sh clean
```

No Windows, `build_d2.ps1` chama o build pelo WSL. Opções úteis:
- `-Log`: liga a telemetria (ISViewer/USB) e o contador de FPS.
- `-Extra '-DFLAG'` / `-MakeVars 'VAR=valor'`: sinalizadores extras (ex.: `-MakeVars 'DIST_BAL=0 FRAME_PACE=0'`).

---

## Como Jogar e Mapeamento de Controles

O esquema de controles do Nintendo 64 foi desenhado para proporcionar a mesma resposta clássica de direção:

| Controle Nintendo 64 | Função no Driver 2 | Ação Original PS1 |
|---|---|---|
| **Alavanca Analógica / D-Pad** | Direção (Virar à esquerda / direita) | Direcional / Analógico Esquerdo |
| **Botão A** | Acelerar | Botão ✕ (Cruz) |
| **Botão B** | Frear / Marcha à ré | Botão ◻ (Quadrado) |
| **Gatilho Z** ou **Botão C-Baixo** | Freio de mão | Botão △ (Triângulo) / R1 |
| **Botão C-Cima** | Alterar visão de câmera | Botão Seleção de Câmera |
| **Botão C-Esquerda / C-Direita** | Olhar para os lados / retrovisor | Botões L2 / R2 |
| **Gatilho R** | Buzina / Ações de missão | Botão L1 / R1 |
| **Gatilho L** | Queimar pneus / Burnout | Acelerar + Freio |
| **Botão Start** | Pausar jogo / Menu | Botão Start |

---

## Emulação e Hardware Real

### Emuladores Recomendados
- **[Ares](https://ares-emulator.github.io/)**: O emulador de maior fidelidade para microcódigos RSP/RDP modernos do libdragon. Certifique-se de que a opção de **Expansion Pak (8 MB)** esteja ativada nas configurações do sistema.
- **simple64**: Excelente compatibilidade com títulos libdragon contemporâneos.

### Flashcarts no Console Real
- A ROM gerada (`d2_n64.z64`) pode ser transferida diretamente para o cartão SD do seu **EverDrive-64** (OS 2.0+ recomendado) ou **SummerCart64**.
- Certifique-se de que o Expansion Pak físico original ou compatível de qualidade esteja devidamente instalado no console.

---

## Galeria

> 📸 **Capturas Autorizadas Pendentes**: A pasta [`docs/media/`](docs/media/) está reservada para armazenar capturas reais do port em funcionamento no console e no emulador Ares. As imagens de gameplay estão em fase de homologação e serão adicionadas diretamente a esse diretório pelo desenvolvedor. Nenhuma imagem simulada ou de terceiros foi incluída.

---

## Créditos e Licenças

- **[REDRIVER2 Team](https://github.com/OpenDriver2/REDRIVER2)**: Projeto de descompilação e engenharia reversa do jogo original para PC.
- **[PsyCross Team](https://github.com/OpenDriver2/PsyCross)**: Camada de emulação/compatibilidade das APIs do PlayStation 1.
- **[libdragon Team](https://github.com/DragonMinded/libdragon)**: SDK moderno e de código aberto para o console Nintendo 64.
- **[Tiny3D](https://github.com/sp1180/tiny3d)**: Biblioteca de renderização 3D de alta performance para libdragon.
- **Reflections Interactive & Ubisoft**: Desenvolvedores e detentores dos direitos intelectuais do título clássico Driver 2.

---
---

# 🇺🇸 Driver 2 for Nintendo 64

A native Nintendo 64 port of **Driver 2: The Wheelman Is Back** (PlayStation 1, 2000), built upon the decompilation and reverse-engineering work of the open-source [REDRIVER2](https://github.com/OpenDriver2/REDRIVER2) project and powered by the modern [libdragon](https://github.com/DragonMinded/libdragon) SDK.

The game's original C/C++ logic runs natively on the N64's MIPS VR4300 processor without CPU emulation, featuring vector transformations in C, drawing through the RSP/RDP with a custom microcode (the [Tiny3D](https://github.com/sp1180/tiny3d) path is optional and off by default), compressed VADPCM/WAV64 audio, and DragonFS cartridge-based asset storage.

> ⚠️ **Legal Disclaimer & Game Discs**: This repository **DOES NOT contain copyrighted game assets, original binary code, 3D models, textures, or audio**. To compile a playable ROM, the user must provide a legitimate copy of their original PlayStation 1 disc (*Driver 2 — CD1*).

---

## Table of Contents

- [Overview & Current Status](#overview--current-status)
- [Technical Architecture](#technical-architecture)
- [System Requirements](#system-requirements)
- [Obtaining and Preparing Game Discs](#obtaining-and-preparing-game-discs)
- [Build Instructions](#build-instructions)
- [Controls & Gameplay](#controls--gameplay)
- [Emulation and Real Hardware](#emulation-and-real-hardware)
- [Gallery](#gallery)
- [Credits & Licenses](#credits--licenses)

---

## Overview & Current Status

### What Works
- **Game Engine & Vehicle Physics**: Full vehicle simulation, tire traction, city traffic, police AI pursuit logic, and 3D collision systems.
- **Free-Roam & Practice Mode**: Exploration of the Chicago city map with full building geometry, roads, intersections, and street props.
- **Native CPU + RSP + RDP Rendering**:
  - **Buildings & Urban Scenery**: Projected on the RSP (`rsp_d2vp.S`), with the per-model CPU vertex cache (`d2_vtxcache.cpp`) for everything else, and sent to the RDP through a custom RSP microcode (`rsp_d2gpu.S`), keeping the PS1 Ordering Table (OT) order. The Tiny3D path (`d2_t3d_world.cpp`) remains as an optional experiment (`D2_T3D_WORLD=1`), off by default.
  - **Roads & Ground Planes**: Rendered directly through RDP commands with perspective-correct quads, eliminating affine texture warping.
  - **Vehicles, Dynamic Props & HUD**: Projected on the VR4300 CPU and dispatched directly to RDPQ display lists (`psyx_rdp.cpp`).
- **Clipping & Adaptive Subdivision**: Near-plane polygon clipping and adaptive subdivision to eliminate fixed-point coordinate overflow artifacts.
- **Audio & Sound Effects**: VADPCM sound synthesis for sound effects (SFX), background music, and converted XA spoken mission dialogue via WAV64 streams.
- **FMV Video Playback**: Support for MPEG-1/WAV64 cutscene video playback streamed directly from cartridge space.

### Known Limitations
- **Audio backlog (SPU)**: the PS1 SPU is a facade over libdragon's mixer. ADSR envelopes and reverb are ignored, the master volume is fixed (`0.22`) and the sound is not bit-exact with the PS1. Per-voice ADSR and real reverb remain backlog.
- **Nativization backlog (audited 2026-12-22)**: the GTE still exists as a software operation model (`d2x_rtps/rtpt/nclip/avsz`, UNR division) over the `d2xf` state; PS1 GPU packets (~200 per frame) and the bucket OT remain as the ordering structure; the PS1 VRAM remains a 1 MB image. See "Native vs. PS1 layer".
- **Expansion Pak Required**: The console's base 4 MB memory is insufficient; the port requires the 8 MB RDRAM expansion.
- **Framerate in Dense Scenes**: In scenes with complex building clusters and multiple police cars in pursuit, framerate drops may occur. Profiling and microcode optimization remain ongoing.
- **Multi-City Configuration**: The default build targets Chicago to maintain fast compilation and stability. Havana, Rio de Janeiro, and Las Vegas can be enabled through Makefile flags.
- **Hardware ceiling**: RAM is at the limit (about 10 KB free in-game), so menus stay at 320x240; a 512x480 mode exists as an experiment (`-DD2_HIRES_FE`) but does not fit in memory.

### Recent Updates (December 2026)
- **Fix: the menu idle demo hung forever on "Please wait..." (found booting the normal ROM: intro -> menu -> 36 s idle)**: after 1800 VSyncs without input the menu starts the `REPLAYS\ATTRACT.4xx` replay; those files are little-endian replays (like the cutscenes) and `LoadAttractReplay` compared `magic` without byte swapping, so it returned 0 and `State_GameStart` kept re-running `SetPleaseWait` (clears VRAM each pass, ~14x/s) and never left. `LoadAttractReplay` now converts the block with the cutscene routine (`d2_swap_cutscene_blob`) and, if it still fails, returns to the menu instead of hanging. Measured on ares-64 with the normal ROM (`D2_LOG=1`): full intro -> menu -> idle demo playing (Chicago, 18-20 fps) -> back to the menu -> Start enters the game. A port bug (PS1 data without endianness conversion), not a nativization regression.
- **D2-6, cause of the ADSR cost found and fixed (`-DD2_SPU_ADSR` stays off by default)**: the per-function profile of the bench showed `SpuGetKeyStatus` +5.15 ms/frame (out of +7.6 ms compute). The game's `StopChannel` (`sound.c`) does key-off and spins (up to 8 VSyncs) until the status reads 0; with the envelope, a releasing voice still counted as playing. A voice in the release phase now counts as keyed off (the game reuses the channel; the tail is cut on re-key, same as the no-ADSR path). Measured (mission 3 bench, compute): no ADSR 32.96 ms, ADSR before 40.60 ms, ADSR now **34.08 ms (+1.1 ms compute, +2.1 ms frame including data cache)**. It stays behind the flag because it still costs and was never heard (ares-64 plays no sound); the SPU is still declared a PS1 layer (PS1 reverb and loop are not native; fixed master volume).
- **GTE D2-1m/D2-1n**: sun/moon lens flare and moon shadow (`sky.c`), 3D arrow and stop zone (`targets.c`) and `DrawRotor` (`event.c`, helicopter) project directly (`D2X_PV`, no V0/SXY/SZ of the register model). State identical over the 2169 steps and 8 identical image hashes; compute neutral (the route barely exercises these draws; proof is the same math, `d2x_proj`). **Still PS1 layer (`d2x_*` model)**: `DisplayWater`, `tile.c` (64 uses), `cars.c` (`plotCarPoly` GT3/FT3/B4/GT4, `ComputeCarLightingLevels` lighting with NCCT/colour and light matrices), the rest of `motion_c.c` and `debris.c`, `draw.c`, `cosmetic.c`, `rndrasm.c`.
- **GTE D2-1o to D2-1r (batch 2)**: `Tile1x1`, `Tile1x1Lit`, `drawMesh` and `drawMeshLit` (`tile.c`, ground/road and dynamic-light variants), `DisplayWater` (`debris.c`), smoke direction (`cosmetic.c`) and car lighting (`ComputeCarLightingLevels` and the under-car light in `cars.c`: light in car space and NCCS/NCCT computed straight from the light and colour matrices by the new `d2x_light_nat`, with no `SetColorMatrix/SetLightMatrix/SetBackColor/setrgbc` of the register model) now compute directly (`D2X_PV`/`D2X_PVL`/`d2x_nclip_xy`/`d2x_otz3/4`). State identical over the 2169 steps and 8 identical image hashes; bench compute 32.96 -> 32.5 ms (neutral, within noise). **Still PS1 layer (`d2x_*` model)**: `plotCarPoly*` (`cars.c`, FT3/GT3/B4/GT4 variants: remaining `setrgbc`, `nclip`, `avsz3` and `rtps` where the RSP car path does not cover), the rest of `motion_c.c` and `debris.c`, `draw.c`, `rndrasm.c`, `d2x_SetRotMatrix/SetTransVector` (they load the camera into `d2xf`, read by `d2x_cam`) and `LIBGTE.C`. Proof note for batch 2: car lighting no longer uses `setupLightingMatrices/restoreLightingMatrices`, and the two scratch matrices `save_colour_matrix`/`save_light_matrix` (temporary copies of GTE state, not game state) left the binary, so the state-hash range list went from 1085 to 1083 and the per-step hash is not comparable with the previous reference; this batch is proven by the 8 identical image hashes (all with lit cars) plus the math copied step by step from `d2x_ncc`; the state reference is now this batch's (`s_ref` = m5, 2169 steps).
- **icopt after the GTE D2-1m..r batch**: the new code shifted the icache layout (I fill 8.3 -> 11.3 ms); `hot.ld` recalibrated: mission 3 bench **54.5 -> 51.3 ms/frame** (I 11.3 -> 6.2 ms). Normal ROM revalidated on ares-64: intro -> menu -> idle demo -> menu.
- **Not started this round (nothing declared native)**: variable line width in `SET_TEX_IMAGE` (VRAM x<320 area, ~320 KB), texture grouping, remaining PS1 packets and OT, SPU reverb/loop.
- **Fix: crash at the end of the intro ("CPU Exception" in `free_r` <- `plm_video_destroy` <- `mpeg1_close`)**: old bug (already present on 12/13, not a regression of the night of 12/22-23), only visible when a video plays to its natural end (the `-DD2_TEST_FMV` test ROMs cut every video at 4 s and never got there; the normal ROM plays the whole intro). Root cause measured on ares-64 (heap read at the exception): libdragon's MPEG-1 decoder (pl_mpeg) reads bits with `showbits()`, which returns 0 when fewer than 8 bytes remain in the file; the last slice of the last picture (8 bytes at the end of the `.m1v`) was decoded as garbage (macroblock address -1, DC 128) and wrote 16 bytes of 0x80 BEFORE the frame buffer, overwriting the heap chunk header; `free()` in `mpeg1_close` then read an invalid pointer (0x00xxxxxx). Fix in `tools/convert_fmv_n64.py`: every `.m1v` ends with a sequence end code (`00 00 01 B7`) + 16 zero bytes. Proven: the 12/13 ROM (clean worktree) crashes; the same source with only the padding gets from the intro to the menu. Gameplay is untouched (identical state and images). If the videos were already converted: the build reconverts them every time (`reset_media_stage.py`), just rebuild.
- **D2-8, optional anti-jitter modes (`-DD2_WORLD_PERSP`, `-DD2_SUBPIXEL`, off by default; the default stays the faithful PSX look)**: PS1 "jitter" has two causes, integer-pixel vertices and affine texturing. `D2_WORLD_PERSP` sends building quads through the same perspective path as the ground (`0xB4` packet with per-vertex Z): mission 3 bench compute 33.47 -> 33.40 ms (same), image differs as expected. `D2_SUBPIXEL` also projects with 2 fractional bits (`xyq` in the projection cache, `0xB5` packet in quarter pixels, the RDP takes s13.2) for ground and buildings; culling still uses the same PS1 integers (same polygons drawn); quads that do not take the perspective path fall back to integers. **Measured cost: compute 33.47 -> 36.96 ms**, because with sub-pixel the building projection leaves the RSP (integer-only) and returns to the CPU; recovering it needs the RSP to output quarter pixels (pending). **Still integer/affine with the modes on (declared, not native/jitter-free):** cars (`plotCarPoly*`), sky, debris, shadows, HUD, and ground quads built by `drawMesh`. Z-buffer **not** implemented: RAM is no longer the obstacle (1174 KB free heap in the `[disp]` log, the 320x240x16-bit buffer takes 150 KB); what is missing is per-triangle Z in the microcode; draw order is still the PS1 OT.
- **D2-8b, RSP sub-pixel and perspective cars (optional, off by default)**: `rsp_d2vp.S` now also outputs quarter pixels with `-DD2_SUBPIXEL` (48-bit accumulator, 2 fractional bits); checked bit for bit against the CPU on 1,000,000 vertices (`-DD2_VP_CHECK`, 0 mismatches). Bench compute with `D2_SUBPIXEL`: 36.96 -> 32.20 ms (default 33.3 ms; the +3.5 ms cost is gone). `-DD2_CAR_PERSP` (needs `D2_SUBPIXEL`) sends GT3/FT3/unlit-GT3 car triangles through a `0xB6` packet (quarter pixel + per-vertex depth) and a new RSP command (`D2G_Cmd_PolyGT3P`, perspective + gouraud): ~140 triangles/frame; **measured cost: compute 32.2 -> 34.1 ms and fill D 8.8 -> 12.2 ms (total 52.5 -> 56.4 ms)**, hence behind a flag. Still integer/affine on cars: B3 (untextured) and triangles near the camera plane. Default verified: identical state (2169 steps) and 8 identical image hashes. Icache layout to be recalibrated at the end of the block.
- **D2-3, variable row width in `SET_TEX_IMAGE` and VRAM area x < 320 out of RAM (`-DD2_VRAM_LEAN`, off by default)**: the `rsp_d2gpu.S` microcode now accepts a row width of 1024, 640 or 384 bytes (bits 31:30 of the command address; `LOAD_WIN` commands), and `psyx_rdp.cpp` picks the image per column: x >= 512 (1024 bytes), 320 <= x < 512 (`d2_vramLc`, 384 bytes per row, 192 KB instead of 512 KB) and x < 320 (PS1 framebuffer area, 320 KB, **allocated only if the game writes a non-zero value there**; before that it reads 0). Evidence: measured with `-DD2_FBTRIP` (boot, menu, game and the bench route): **0 non-zero writes to x < 320** (only zero `ClearImage`s and `StoreImage` reads for the sun, which read zeros), so the on-demand allocation path was not exercised (untested: overmap/E3 could use it). State identical over 2581 steps between the default and `LEAN` builds, 8 identical image hashes. The state check now ignores `gRandomChase/gChaseNumber/gLastChase` (derived from `VSync(-1)`, i.e. the clock, and boot got faster because the 320x512 `ClearImage` no longer writes pixel by pixel). **Measured cost (mission 3 bench, ares-64): 51.3 -> 53.5 ms/frame (fill I 6.2 -> 9.7 ms) with `LEAN`, hence behind the flag**; saving: 320 KB of RAM. Still a PS1 layer: the 1024x512 VRAM (without the x < 320 part in this mode).
- **D2-9, optional z-buffer (`-DD2_ZBUFFER`, off by default; the default stays the faithful PS1 OT and the code without the flag is identical)**: (1) 320x240x16-bit Z surface (150 KB, `surface_alloc`) attached with `rdpq_attach` only on the game screen (512x480 menus do not use Z), cleared every frame with `rdpq_clear_z(0xFFFC)`. (2) Per-vertex Z on ground and building quads (`0xB4`/`0xB5` packets, `rdpq` path with TRIANGLE `|7`, Z in vertex word 1): `Z = 32767 - 24 * (65536/d)`, i.e. `1 - near/d` with near = 48, because 1/d is linear on screen and the RDP interpolates Z linearly; opaque quads test and write Z, semi-transparent ones only test. (3) Cars: the RSP command `D2G_Cmd_PolyGT3P` computes the same Z from 1/W and sends the triangle as `0x0F00`. The RDP mode only tests Z for primitives that carry Z coefficients (mode key bit 0x1000); everything else stays in the old mode. `-DD2_ZBUFFER` turns on `D2_WORLD_PERSP`, `D2_SUBPIXEL` and `D2_CAR_PERSP` by itself (they provide the per-vertex depth; their measured costs apply here, see D2-8/D2-8b). `D2_GROUND_RSP` stays off with Z. **Measured cost (mission 3 bench, ares-64): with `-DD2_ZBUFFER` (includes sub-pixel, perspective cars and perspective buildings) compute 34.1 -> 38.4 ms, fill D 12.2 -> 13.8 ms, total 62.7 ms/frame (15.9 fps); hence behind a flag.** Default verified: identical state over the 2169 steps and 8 identical image hashes. **Still without Z (declared, follows the PS1 OT order, i.e. still the PS1 ordering layer):** sprites and rectangles (`SPRT`/`TILE`), sky, HUD, debris, ground quads built by `drawMesh`, car triangles that do not take the `0xB6` path (untextured B3, near the camera plane, non-4-bit textures) and building quads/triangles that do not fit the texture window. **Slice 4 (decals with bias) blocked:** shadows, tyre marks and decals (`shadow.c` etc.) are primitives without per-vertex depth and enter the OT with different scales per type (`z>>3` at `shadow.c:405`, `(z0*2+z3*6)>>6` at `:469`, `z1` at `:878`); a Z derived from the OT bucket is not comparable with the per-vertex Z of ground/buildings, so a bias there would wrongly hide decals. They stay without Z (drawn in OT order, as on PS1); the way forward is capturing depth at each emitter's projection, separate work.
- **D2-B1, PS1 packets by type (audit counted per file and line)**: with `D2_LOG=1`, `setPoly*/setSprt/setTile/setLine` count per `file:line` (`[pks]`) and the dispatcher counts per code (`[codes]`). Mission 3 (ares-64), per frame: `cars.c:252` GT3 209, `cars.c:134` F3 21, `cars.c:190` FT3 15, `cars.c:575` FT4 29, `sky.c:908` FT4 45, `motion_c.c:595` FT4 17, `shadow.c:384` FT4 9, plus ~160 `0x2C` FT4 from `draw.c/tile.c` (the code travels in the colour word `plotContext.colour`). **Slice 1**: the cars gouraud triangle (GT3) is now a port-own packet `0xB7` (`D2_CARGT3_CODE`, same 9 words, handled by `d2_gt3_fast` without decoding a PS1 GPU command); `[codes]` shows `b7=209` and `34=0`. Proof against the baseline: 2169 steps and 8 hashes identical; normal boot ok. **Still PS1 layer**: the field layout is still that of POLY_GT3 (colour/xy/uv/clut/tpage per vertex) and the packet still goes through `g_PrimTab` and the bucket OT; only the command code is no longer a PS1 one. Pending: car F3/FT3 and remaining FT4 (code embedded in the colour), sprites/lines/HUD (few per frame). **Slices 2 and 3**: opaque car FT3 and F3 become `0xB8`/`0xB9` (`d2_direct_poly_c` with the fixed equivalent command, without reading a command from the packet) and the sky grid (`sky.c:908`) becomes `0xB3`; `[codes]` in mission 3: `b7=209 b8=15 b9=21 b3=45`, `34=0`. Baseline proof (2169 steps, 8 hashes identical) and a normal boot without exception for each slice; no FPS gain or loss measured (same drawing path). **Still PS1 (blocked for now, concrete reason)**: ~215 `0x2C` FT4 per frame (`draw.c/tile.c`: the 0x2C command is embedded in the colour word `plotContext.colour` and `setSemiTrans` flips it to 0x2E; changing it requires auditing each write), 24 semi-transparent `0x2E` FT4 (shadows/marks), `cars.c:575` FT4 (dynamic semi-transparency), `motion_c/shadow/debris` FT4, sprites `0x64/0x66`, lines, `DR_*`. `g_PrimTab1/2` (640 KB) and the 4224-bucket OT **remain in use**: no RAM was freed because every type is still written into them.
- **D2-B5 (slice 2), own F4/G3/GT3/G4/GT4 packets**: `setPolyF4` (0x28 -> 0xE8), `setPolyG3` (0x30 -> 0xF0), `setPolyGT3` (0x34 -> 0xF4), `setPolyG4` (0x38 -> 0xF8) and `setPolyGT4` (0x3C -> 0xFC) are born as own packets (bit 1 semi-transparent, bit 0 unshaded); also the shadow G3 (`shadow.c`), the debris GT4 and the far-building F4 (`d2_vtxcache.cpp`). `d2_native_dispatch` sends them to the same `d2_direct_poly_c` with the equivalent command. Proof: `ver.sh b5b` 0 differing lines over 3000 steps and 0 in the images; normal boot no exception. **Still a PS1 layer**: the POLY_* field layout (colour/xy/uv in GP0 format), non-car F3/FT3 (0x20/0x24), DR_MODE/DR_TPAGE/DR_ENV (GP0 command words `0xE1..0xE6` decoded in `d2_native_drawenv`), `g_PrimTab1/2` and the 4224-bucket OT. No FPS gain measured.
- **D2-B5 (slice 2b), DR_TPAGE (0xA6) and DR_ENV (0xA4) with own fields**: `setDrawTPage`/`SetDrawEnv` (PsyCross) no longer build GP0 command words (`0xE1..0xE5`); they store tpage, dtd/dfe flags, clip, offset and texture window in own fields, and `d2_native_drawenv_own` applies the same state change. Proof: `ver.sh b5g` 0 differing lines over 3000 steps and 0 in the images; normal boot no exception. Note: `P_LEN` is 2 longs (8-byte tag) on N64; the first attempt used the wrong offset and was fixed. **Still GP0**: `DR_MODE`/`DR_AREA`/`DR_MOVE`/`DR_LOAD` (unused by the game on the measured path, except the cluts DR_LOAD). **Lines (0x80..0x9F)**: only `overmap.c`, `director.c`, `motion_c.c` and `overlay.c` emit them; the measured boot/mission 3 scene generates none, so that path only passed the state proof. **Slice 4 blocked, concrete reason**: `g_PrimTab1/2` (640 KB) is the memory where packets of ALL types live (`current->primptr`) and the 4224-bucket OT is the GTE `OTZ` depth sort; freeing/simplifying needs a new own packet stream and re-proving draw order, which the current proof (identical state + images) does not cover without changing order. Nothing freed.
- **D2-B6 A1 (GTE, `plotCarPolyGT3Lit`)**: the dynamic-light car triangle now uses the projection cache (`d2_vc_car_b3`: xy, NCLIP and OTZ directly) and `D2X_PVL` for the camera-space position of the dynamic light; the dead `d2x_setrgbc` calls in `plotCarPolyB3/FT3/GT3/GT3Lit` are gone (colour comes from the packet, not a register). Proof: `ver.sh a1` 0 differing state lines over 3000 steps and 0 in the 10 images; normal boot with `D2_LOG=1` no exception, 2 captures. Note: the route barely exercises `GT3Lit` (only with `gEnableDlights`): the proof there is the same `d2x_proj` math. `plotCarPolyGT3nolight` is dead code (`DYNAMIC_LIGHTING` is defined; the linker drops it).
- **D2-B6 A2..A4 + B1**: (A2) `DisplaySmoke` and `DisplaySpark` (`debris.c`), (A3) `DrawRainDrops` and `DisplayLightReflections`, and the GTE FC register (`d2x_ldfc/stfc`, used by `rndrasm.c` and `D2VpPrepass`) become an own variable `d2_camvec`, (A4) `DrawTyreTracks` (`shadow.c`) use a local camera (`d2x_cam_mv` in `d2_xform.h`: own rotation + translation, nothing loaded into `d2xf.rot/tr`) and direct `D2X_PV` projection, with no `ldv/rtps/rtpt/stsxy/stsz` of the model. Proof (`ver.sh a2`, `ver.sh a3`): 0 differing state lines over 3000 steps; images 10/10 (a2) and 9/9 (a3: the route ended at 3000 steps and did not reach the 10th capture); normal boot with `D2_LOG=1` no exception. **B1, smaller packet tables**: new `[ORD]` instrument (measurement ROM only, `-DD2_STATE_HASH`): FNV hash of the sequence (bucket, size, 1st/2nd word) of every packet in the order `DrawOTag` dispatches them, per frame, plus packet count and bytes used. Measured over 3471 route frames: average 24 KB and **peak 40376 bytes per frame** (~550 packets). `g_PrimTab1/2` went from 0x50000 to 0x38000 bytes each (`D2_PRIMTAB_BYTES`, 229376): **-196608 bytes of BSS** (confirmed with `nm -S`: 0x38000 each). The engine limits (`draw.c`/`main.c`: "free < 40000..60000", relative to `PRIMTAB_SIZE`) now apply from 164..189 KB used, 4x the measured peak (the original PS1 buffer was 0x1e000). State and images identical (a3). **Caveat**: the peak was measured on this route (mission 50, daytime city), not every possible scene; if a scene goes past ~164 KB the engine cuts drawing through its own limits, as on the PS1. The boot `[heap] livre_aprox` metric did not move (7182000) because the heap has a fixed-size arena; the gain is BSS, not heap. **Not freed**: the 4224-bucket OT (66 KB) and the per-bucket linked storage: it already uses a bitmap (`d2_otbits`, 1 KB) to walk only used buckets; replacing it by a linear stream plus a sort would need a per-frame sort (more CPU) to gain 66 KB, and the order proof is not yet equal across runs because the route has opening frames that depend on the clock.
- **D2-B6 A5 + icopt + ORDER proof**: `ShowFlare`, `ShowLight`, `ShowGroundLight`, `RoundShadow`, `DisplayWater` (`debris.c`) and `TannerShadow` (`motion_c.c`) use a local camera (`d2x_cam_mv`) and `D2X_PV`, with no `SetRotMatrix/SetTransVector/ldv/rtpt/stsxy` of the model. Proof (`a5`, `[ORD]` ROM with recalibrated `hot.ld`): state 0 differences over 2976 steps; 9 identical images (the route stopped before the 10th capture, the hash measurement ROM is slower); **draw order `[ORD]` per step (hash of bucket/size/words, node count, bytes) identical over 2971 common steps against ROM `a4` (without A5, without icopt)**: 0 differences; normal boot no exception. icopt: bench 58.7 -> 52.1 ms/frame (I 13.5 -> 5.6 ms; D 11.2 ms, measured with another emulator run on the machine, so no compute gain/loss is attributable to the batches). **Still on the `d2xf` model (declared)**: `SetRotMatrix/SetTransVector` as a current camera shared by ~85 call sites (cars, `DoCivHead`/`newRotateBones`/`DrawSprite`, `PlacePoolForCar`, `ShowCarlight`, `HandleBirds`, `event.c`, `LIBGTE.C`): it is state hand-off between functions; changing it needs passing the camera as a parameter in each. **VRAM/SPU (code audit)**: VRAM x<512 and x>=512 already in RDP format, no shadow copy (`d2_vram.h`), palettes in a pool; the game data still addresses by PS1 VRAM coordinate (tpage/clut/UV). SPU: `SpuWrite` only returns the size (no SPU RAM), 24 voices in a table (`psyx_backend.cpp`), PS1 ADSR envelope approximated only with `-DD2_SPU_ADSR` (off). Nothing new implemented for these two.
- **D2-B7 slice 1 (non-car F3/FT3 become own packets)**: `setPolyF3` (0x20 -> 0xA8) and `setPolyFT3` (0x24 -> 0xAC) are born as own packets (bit 1 semi-transparent, bit 0 unshaded); car ones keep `0xB9/0xB8`. `d2_native_dispatch` sends them to the same `d2_direct_poly_c` with the equivalent command (code - 0x88). Proof: the state-hash code fold gained 0xA8..0xAF, so the state reference was regenerated with the same fold and the old code (new `s_ref3`); `ver.sh b7a2` = 0 differences over the 2965 common steps and identical images (only the 10th capture, absent in the slow-hash ROM, as before); normal boot `D2_LOG=1` no exception, 2 captures, `[codes]` shows `ac=2 ae=1`. **Still a PS1 layer**: POLY_* field layout (GP0 colour/xy/uv), DR_MODE/DR_AREA/DR_MOVE/DR_LOAD (GP0 words), `SetRotMatrix/SetTransVector` as current camera (~85 calls, `d2xf`), `g_PrimTab1/2` (0x38000 each) and the 4224-bucket OT. No FPS gain or loss measured (same drawing path); items 2 to 5 of the block remain pending (none proven this session).
- **D2-B5 (slice 3), FT4 transparency audit**: `cars.c:575` (wheels: `dim`/`bright`/`0xBC000000` words, always opaque), `motion_c.c:595` (plain `setPolyFT4`, opaque), `shadow.c:384` and `debris.c` (all via `setSemiTrans`/`SetSemiTrans`, which set bit 1 and become `0xBE`) checked in the code: none writes the code byte outside bit 1/0, so transparency follows the bit as on the PS1; indirect proof: identical state and 10 images (`ver.sh b5g`). No code change. **Next PS1 layer (not started)**: remaining GTE in `d2xf` (`plotCarPoly*`, `motion_c.c`, `debris.c`, `draw.c`, `rndrasm.c`, `LIBGTE.C`), 1024x512 VRAM, SPU.
- **D2-B5 (slice 1), own sprite and line packets (0xC0..0xDF, 0x80..0x9F)**: `setSprt/8/16` and `setTile/1/8/16` are now born as own packets `0xC0..0xDC` (= PS1 code + 0x60) and `setLineF2/G2/F3/G3/F4/G4` as `0x80..0x9C` (= PS1 code - 0x40); `setSemiTrans`/`setShadeTex` still toggle bits 1/0. `d2_native_dispatch` decodes them through the same rect/line path as before (no GPU emulation). Proof: `ver.sh b5a` = 0 differing lines in the first 3000 state steps vs the same-hash baseline and 0 image differences (the 8th image, cc=2400, is compared again: the bench route is now 300 s, ~3050 steps, 10 images); normal boot `D2_LOG=1` no exception, `[codes]` shows `c4=2 c6=36`. **Still a PS1 layer**: HUD F4/G4/GT4, debris G3, `DR_MODE/DR_ENV`, cars/motion/shadow FT4 transparency not yet audited, `g_PrimTab1/2` (640 KB) and the 4224-bucket OT remain in use (nothing freed). No FPS gain expected or measured.
- **D2-B4, per-frame FT4 (0xBC/0xBE)**: every `setPolyFT4` and the colour words `plotContext.colour`/`f4colourTable`/`spriteColour` (draw.c, tile.c, debris.c, cars.c, job_fx.c, shadow.c) are now born as port-own packet `0xBC` (opaque); `setSemiTrans` sets bit 1 giving `0xBE` (semi-transparent, handled by `d2_direct_poly_c` with the fixed equivalent command). `[codes]` in mission 3 (normal boot): `bc=210 be=24 2c=4` (before ~215 `2c` + 24 `2e`). Proof: 2169 identical state steps against a baseline using the same hash (the hash folds code byte 0xBC/0xBE to 0x2C/0x2E; baseline regenerated with it) and 7 of 8 images identical (the 8th, cc=2400, is reached neither by the hashing measurement ROM nor by the baseline: the route ends near 2399 steps); normal boot without exception. Still PS1 layer: POLY_FT4 field layout, `g_PrimTab`/bucket OT, static FT4 (loading screen, CD icon, `FEmain`) with command 0x2C, sprites 0x64/0x66, lines, `DR_*`, HUD F4/G4/GT4. `g_PrimTab1/2` remain in use (nothing freed).
- **icopt after D2-1i and the optional modes**: icache layout recalibrated (`hot.ld`): mission 3 bench 52.2 -> 50.9 ms/frame (3-VBlank pacing), I fill 10.2 -> 5.8 ms.
- **Pending (not started, no code change)**: optional z-buffer, variable line width in `SET_TEX_IMAGE` (VRAM area x<320, ~320 KB), texture batching, remaining PS1 packets and OT, cause of the +7.5 ms ADSR cost. None of this is claimed as native.
- **GTE D2-1k/D2-1l: `DrawExplosion` (`job_fx.c`) and pedestrian bones (`DrawCiv`, `motion_c.c`) project directly** (`D2X_PV`, no SXY/SZ/MAC register model): identical state over 2169 steps and 8 identical image hashes; compute 33.67 ms (no measurable difference, same as before within noise). Still PS1 layer (`d2x_*` model) in `tile.c`, `event.c`, `cars.c` (lighting), `sky.c`, `targets.c`, `DisplayWater` and the rest of `motion_c.c`.
- **GTE D2-1j: `ShowFlare` and the 4 glow/light functions in `debris.c` project directly** (`D2X_PV`, no V0..V2/SXY/SZ/MAC register model): identical state over 2169 steps and 8 identical image hashes; compute 33.69 -> 33.75 ms (noise: the test route barely exercises glows). Native counts even without a measured gain. Still PS1 layer: `d2x_*` register-model calls in `DisplayWater`, `tile.c`, `motion_c.c`, `cars.c` (lighting), `event.c`, `job_fx.c`, `targets.c`, `sky.c`.
- **GTE D2-1i: `sQuad` (traffic-light/light glow, `shadow.c`) projects directly** (`D2X_PV`, no LDV3/RTPT/RTPS/STSXY/STSZ of the `d2xf` model): identical state over 2169 steps, 8 identical image hashes, compute 31.93 -> 31.90 ms (noise). The test route may not exercise the glow (a night light): the proof here is equivalence of the math (`d2x_proj` is the one used in the previous batches, same vertex and Z order). Still on the `d2xf` model (**still emulated**): rest of `debris.c`, `job_fx.c`, `event.c`, `motion_c.c`, other parts of `shadow.c`, `targets.c`, `cars.c` lighting, sky (lens flare, dome) and the car B4/FT4/GT4 variants.
- **D2-6, SPU ADSR envelope (`-DD2_SPU_ADSR`, off by default)**: `SpuSetVoiceAR/DR/SR/RR/SL` and the modes are now stored per voice and a continuous envelope (linear attack, exponential or linear decay/sustain/release, using the PS1 hardware step and cycle formulas) multiplies the mixer voice volume; key-off goes through the release phase instead of cutting. It only acts on voices the game configured with ADSR. **Measured on the mission 3 bench: compute 31.93 -> 39.44 ms (+7.5 ms)** due to more active voices/volume changes in the mixer, cause not investigated in depth; so it stays off and **the SPU is still declared a facade** (PS1 ADSR, reverb and loop are not native; fixed master volume 0.22). The result could not be heard (ares-64 plays no sound): needs a test on a real console.
- **D2-3, VRAM status (measured with `-DD2_TEX_STATS`, mission 3)**: VRAM has no "shadow" copy, palettes live in a pool and textures already sit in RDP format; the ~1 MB of `d2_vramLc/R` is the **only** copy of the texture pages. Columns x < 320 (PS1 framebuffer area, 320 KB) get only 3-7 writes and 1-78 reads (from `MoveImage`/`StoreImage`) in 20 s + boot: candidates for removal, but they need the microcode to accept a row width other than 1024 bytes in `SET_TEX_IMAGE` (fixed width in `rsp_d2gpu.S`) and a menu/loading-screen test; **not done**. The gain would be RAM only, not FPS (1174 KB already free).
- **Building projection on the RSP** (`rsp_d2vp.S`, `d2_rspproj.cpp`): as soon as the frame's building list is ready, the CPU sets up each building's camera and the RSP, idle at that point of the frame, projects every vertex while the CPU draws animated objects, sprites and the ground. The math is the CPU's, bit for bit (the division becomes 17 subtraction steps, 8 vertices at a time): identical state over the 2169 route steps and all 8 captures with the same image hash. CPU projections per frame: 1724 → 763. Ground tiles on the RSP were measured and dropped (~6 vertices per model don't pay for the per-request fixed cost).
- **Data cache without stack conflicts**: the ares-64 per-address refill history showed the draw loops' stack on the same data-cache indices as the polygon submission tables (`s_cellPref`, `s_bank`, `d2_clut_cell`) and as libdragon's RSP queue variables; they evicted each other on every polygon. The tables moved to a fixed block right after the 8 KB anchor and the queue variables to the start of `.sbss` (`tools/icache_layout/data_sections.ld`). Data cache in mission 3: 9.6 → 8.1 ms per frame.
- **Divisions replaced by multiplication when splitting large quads** (`rsp_ft4_split`): exact for every possible numerator (exhaustively checked); they cost ~0.6 ms per frame.
- **Palettes without waiting for the RDP**: when a palette used in the last two frames must be rewritten, the new version goes into a ring of copies instead of waiting for the RDP to go idle (two ~0.8 ms waits per frame in mission 3).
- **Code order from an instruction-cache simulator** (`tools/icache_layout`): an exact ares-64 trace feeds a 16 KB cache simulator (matches the trace's refills within ~0.03%) and a search picks the order of all ~440 functions that run during the frame. With all of them in a fixed order, changing code outside the frame doesn't move the frame's code (tested: +1 KB of cold code, same result). Replaces `tools/hot_layout_a64.py`.
- **Audio mixer at most once per 1 ms**: the draw loops called the mixer ~500 times per frame; now it only works once 1 ms has passed. Still to be confirmed by ear on console.
- **Data-cache anchors**: `.data` and `.bss` start on 8 KB multiples, so the data-cache cost no longer changes from build to build just because the code size changed.
- **Mission 3 bench** (`-DD2_BENCH_IDLE`, the spot of a Chicago savestate, nobody at the controls): histogram of per-frame work every 60 frames (`[quadro]` in the log).
- **Result** (ares-64): mission 3, 20 s from the save point: 55.3 → 50.7 ms per frame (18.1 → 19.75 fps), instruction cache 8.7 → 5.2 ms, data cache 9.1 → 8.1 ms. Mission 50 route, 90 s: 19.10 → 19.82 fps. Around the save point, the average work per frame (60-frame windows) is 46.9 / 48.9 / 50.6 ms; the last window still has half its frames above 50 ms.
- **Per-frame state verification** (`-DD2_STATE_HASH`, measurement ROM only): every logic frame on the test route hashes the game variables (ranges taken from the `.map` by `tools/state_ranges.py`) and logs `[STATE] cc=N h=...`. Clock-dependent data is excluded (VBlank counters, sound engine, asynchronous texture-load tables); streaming slices by item instead of CPU time in that build. Two ROMs with the same code and different layouts give the same hash over all 2169 route steps.
- **Hot code layout from the exact ares-64 profile**: `hot.ld` is generated by `tools/hot_layout_a64.py` from the per-function profile (self time per byte, one 16 KB group). On the route: mean frame cost 53.4 → 52.3 ms, instruction cache 13.1 → 12.7 ms per frame, median 19.0 → 19.3 fps; identical state over 2169 steps and the 7 route captures with the same image hash.
- **Tested and dropped**: fixed data-cache positions for the stack, `heap` and `player` (three variants, all worse: +0.8 to +1.8 ms of data cache per frame). The remaining stack conflicts come from `g_PrimTab1/2` and `d2_ot_pool`, which sweep ~1000 lines each and cannot be fixed by placement. Palette and texture-window loads: a draw trace (`-DD2_UPTRACE`, `tools/upload_sim.py`) shows palette loads already within 5% of the theoretical minimum and window loads within 5% too (the rest would require scanning the OT before drawing); a shortcut in the palette fast path did not change the cost.
- **Menu background fixed on real hardware**: menu backgrounds were broken on the N64 (a piece was missing and showed up at the bottom) while looking fine in Ares. The `rsp_d2gpu.S` microcode now emits the `SYNC_TILE`/`SYNC_PIPE` the RDP requires around raw palette and texture-window commands, as rdpq does; the rdpq validator is clean in the menu.
- **Logos, menus and loading screens without swapped blocks on real hardware**: a piece of the image showed another block's content (the title's "D" at the top of the loading screen, a black rectangle over the legal text), only on a real N64. Outside gameplay the CPU now waits for the RDP to finish before each texture or palette load; the image in Ares is identical and gameplay is unchanged (−0.2%, noise). Confirmed on real hardware.
- **Sharper videos in the same space**: the 33 videos are converted to MPEG-1 with two passes, rate-distortion block decisions, a keyframe every 10 s and Lanczos downscaling (same 192×144 at 24 frames per second). Total space stayed the same (23.8 → 23.6 MB) and every video improved: on average +1.3 dB PSNR (31.7 → 33.0) and SSIM 0.900 → 0.921. Conversion runs single-threaded, so the same disc always produces the same file. The PS1 videos are true 30 frames per second, with no repeated frames to exploit.
- **Fewer RSP overlay switches**: palette loads (LoadTlut) and the texture-window image moved into the d2gpu overlay; microcode switches dropped from 507 to 110 per frame.
- **CPU optimization (Stage 1)**: `-ftrivial-auto-var-init=uninitialized` on hot files (−1.5% time on the test route); `-O3` was tested and rejected (+4.1%).
- **RAM recovered**: ordering-table (OT) bitmap now covers only the pool of the two OTs (128 KB → 1 KB) and the left half of VRAM is kept in a single copy (−512 KB); LEVPACK cache uses 4 blocks by default (−2.0%, p95 −4%). Identical image (same frame hash).
- **Car cap now also in mission 2**: the global traffic limit also applies during the recorded chase (13 → 6 traffic cars), with priority script > police > traffic.
- **Diagnostic HUD** (`-DD2_DPC_HUD=1`, diagnostic ROM only): 8 on-screen lines — FPS, % RDP busy, % TMEM busy, % of the frame spent on the CPU, minutes since power-on, wanted level (%), active police cars and active cars. L+R+Start toggles it. Lines 2 and 3 only measure on real hardware.
- **Experimental options, off by default**: selective RDP sync in the microcode (`-DD2_SYNC_SELETIVO`), atlas/VRAM statistics (`-DD2_TEX_STATS`), long looped session (`-DD2_BENCH_LOOP=N`) and mission/city switching with heap reports (`-DD2_DIAG_TROCA=N`). The last three are for measurement builds only.
- **Progressive slowdown investigated**: 20.7 minutes of continuous play in Ares showed no drop (last lap −0.2% vs the first); heap, texture cache, streaming queue, audio and car count stayed flat. The diagnostic HUD is there to confirm it on real hardware.
- **The play ROM is unchanged by all the options above**: they only take effect when the flag is passed.

To build the diagnostic ROM with the HUD:
```bash
bash build.sh D2_EXTRA="-DD2_DPC_HUD=1"
```
(on Windows: `build_d2.ps1 -Extra '-DD2_DPC_HUD=1'`)

### Recent Updates (November 2026)
- **Stable frame pacing**: The game is capped at 20 FPS by default (`FRAME_PACE=3`, minimum of 3 VBlanks per frame) for fewer ups and downs. `FRAME_PACE=0` uncaps it.
- **CPU/RSP optimizations**: Palettes validated per VRAM cell, level spooling sliced across frames, LEVPACK reads via DMA, factored RSP microcode (more free IMEM) and POLY_FT3 transformed on the RSP.
- **Balanced draw distance** (`DIST_BAL=1`, default): buildings visible up to 16,000 units and decided per whole map cell (no half-drawn buildings), street furniture (lamps, trees, smashables) up to 7,000, simplified building model from 6,000 and full detail up close. Ground on foot is unaffected. `DIST_BAL=0` restores the original distances.
- **Garbled texture fix**: Buildings that ended up with swapped textures after a long time in the same level (palette validation used the wrong position).
- **Readable menu text**: Frontend text is drawn solid, without the semi-transparency that made it look faded.
- **Clean play ROM**: No on-screen log during loading or videos, no hang warning and no FPS counter. These only exist in measurement builds (`-Log` / `-Bench`, `D2_LOG=1`).
- **Lean repository**: Only the files needed to build the ROM are kept (port code, engine patches, media converters and build scripts).

---

## Native vs. PS1 layer (audited 2026-12-22)

Project rule: **nothing emulated, everything native**. Something is only called native after proving in the code and the ELF what still runs as a layer of the original console. This section is the result of that audit; whatever is listed as "PS1 layer still active" **is not native**. The proof is reproducible: `nm` on the ELF (`d2_n64.elf`), `grep` on the patched engine (`port/redriver2`), and per-function call counts from ares-64 profile windows (`tools/audit_ps1_layer.py`, with `prof.js`/`idleprof.js`). Windows used: the mission 3 bench (20 s, and 70 s from boot) and a test ROM that plays all 33 videos (`-DD2_TEST_FMV`). Measured on ares-64, which is not real hardware; the console is the final proof.

**Honest summary.** What runs on the VR4300 is C compiled to MIPS, with no CPU interpreter or dynamic recompiler, and the CD, videos, XA and saves have no PS1 hardware layer left. But the port still carries **the PS1 interface and data formats** in three big places: the software model of GTE operations (RTPS/RTPT/NCLIP/AVSZ, in GTE fixed point), the PS1 GPU packets in 640 KB tables plus the OT, and the PS1 VRAM as a 1 MB image in RDRAM; the SPU is a facade that only forwards volume, pitch and key on/off to the mixer.

| Part | Proven native | PS1 layer still active | Not proven / gap |
|---|---|---|---|
| **GTE** (D2-1) | No `gte_*` left in the engine (0 occurrences in `Game/`); `PsyX_GTE.cpp` (961 lines, the register emulator) is not built and there is no `PsyX_GTE` symbol in the ELF; `gtereg/gtemac/inline_c` headers replaced by `d2_xf.h`; no numbered registers, no opcode decoding; `USE_PGXP=0`. Physics, collision and camera use `d2_xform.h` (direct matrix x vector product, 64-bit, stateless). | **The GTE operation set still exists as functions**: `d2x_rtps` (38 uses in the engine), `d2x_rtpt` (32), `d2x_nclip` (13), `d2x_avsz3/4` (14), `ncc*`, `mvmva`, over a `d2xf` state struct (200 bytes in the ELF: matrices, `MAC`, `IR`, 3-entry XY and 4-entry Z queues, `OTZ`). Arithmetic identical to the GTE: 12-bit fixed point, saturations, UNR division with a 257-byte table (`d2_unr_table`). **Measured detail:** the drawing projection (`vc_proj`, 773 per frame) does **not** use the model: it is custom math with one `divu` division (difference <= 1/65536 in h versus UNR), and the ~52 occurrences in `*_orig` code (originals replaced by the vertex cache) are not in the ELF (the linker drops them). The `d2xf` model is still executed by about 28 live functions (e.g. `DisplayDebris` 45 thousand calls in the windows, `FrustrumCheck16`, `Apply_InvCameraMatrix*`, `DrawWheelObject`, `plotCarPoly*`, `PlotModelSubdivNxN`, `PlotHorizonMDL`, `DrawLensFlare`, `DrawCiv`). `MulMatrix0` (92/frame) and `FrustrumCheck/FrustrumCheck16` (155/frame) already use a direct matrix product, bypassing the model (2026-12-22; identical state over the 2169 steps, 8 captures with the same hash, same speed: 50.7 -> 50.8 ms/frame, within noise). The PS1 libgte API is alive and executing (`RotTrans` 25/frame, `MulMatrix0` 92/frame, `RotTransPers`, `ApplyRotMatrixLV`, `SquareRoot0`, `ratan2`, sin/cos from a 4096-angle table). PS1 `SVECTOR/MATRIX` types (int16). | GTE overflow flags are not computed (they are 0): equality with hardware there was not proven, only against the previous version of the port. |
| **PsyCross** (D2-4) | Only 7 files are built (`ABS, LIBGTE, LIBAPI, LIBGPU, LIBSN, LIBMCRD, LIBSPU`) plus `half_float`. Removed from the build: `gpu/`, `render/`, `audio/`, `pad/`, `util/`, `LIBCD`, `LIBPAD`, `LIBETC`, `INLINE_C` (PsyCross's OpenGL/SDL/soft GPU). `LIBAPI.C` (61 functions: events, counters, threads, BIOS) has **0** functions in the ELF; `LIBSN.C` **0**. `LIBMCRD.C`: only `MemCardInit` (clears variables). | PsyQ PS1 API as the engine interface, with executing functions: `LIBGPU` 21 of 24 ELF functions executed (`PutDrawEnv`, `PutDispEnv`, `ClearOTagR`, `ResetGraph`, `SetDefDrawEnv`, `LoadClut`, `StoreImage`...), `LIBGTE` 14 of 20, `LIBSPU` 23 of 28. PsyX screen layer kept by the port: `PsyX_BeginScene/EndScene/WaitForTimestep`, `DrawOTag`, `DrawSync`, `VSync`/`VsyncProc` (1 per frame). Input: the PS1 `UpdatePadData`/`Pads` API on top of libdragon `joypad`. | The source PsyCross is itself the "PS1 emulator/compat": what remains of it was trimmed, not rewritten. |
| **CD / XA / FMV / saves** (D2-5) | **CD:** `USE_CD_FILESYSTEM=0`; **0** `Cd*` symbols in the ELF (`CdControl/CdRead/CdSync...`); no CdInit. **Data:** DragonFS + `LEVPACK.BIN` (LZ4; 98 sector reads and 180 LZ4 block reads in 70 s of boot). **FMV:** the 33 videos are converted to MPEG-1 offline and run on libdragon's RSP decoder (`rsp_mpeg1_*`, 562 thousand blocks in the tests); no MDEC, no STR at run time; 34 playbacks, 49-50 frames per video in 2 s. **XA:** tracks converted offline to WAV64 (`/XA64/B*_T*.wav64`) and played on one mixer channel; no XA-ADPCM decoder. **Saves:** 256 kbit SRAM, 2 slots of 8 KB with a checksum (`d2_save_read/write`; `d2_save_read` executed); the game does not go through a PS1 memory card. | The disc still defines **how data is requested**: the engine spool reads 2048-byte "sectors" of level files (`d2_read_sectors` 98 calls, `UpdateSpoolPC`), `InitCdIcon` (CD icon) executes, and `PrepareXA/PlayXA/HandleRequestedXA/XAPrepared/PrintXASubtitles` (the PS1 XA API, `XAPrepared` 0.6 per frame) drive the channel. **All data formats are PS1's** (models, 4/8-bit CLUT textures, maps). `MemCardInit` still executes (no effect). | XA audio and video quality on the real console: not verified by this audit (ares-64 plays no sound); the user's console is the proof. |
| **SPU** (D2-6) | No SPU RAM and no PS1 ADPCM at run time: SFX and XM music become `wav64` VADPCM offline (`tools/convert_*_wav64.py`) and play on libdragon's RSP mixer (`mixer_*`, 24 voices + 1 XA channel). `PsyX_SPUAL_Write` stores nothing. | **The PS1 SPU API is alive**: `SpuSetVoiceAttr` 7/frame, `SpuSetKey`, `SpuGetKeyStatus`, `SpuSetVoiceVolume/Pitch`, with `d2_spu_apply_voice` 13/frame (volume +-0x4000, pitch 4096 = 44.1 kHz, voice address tagged `0x40000000`/`0x20000000` instead of an SPU RAM address) and a 128 KB "SPU RAM" that is only an allocation counter (`PsyX_SPUAL_Alloc`). | **Unimplemented SPU features**: the ADSR envelope (`SpuSetVoiceAR/DR/SR/RR` arrive and are ignored), reverb (`SpuSetReverb*` empty), PS1 loop address (stored, unused), fixed master volume `0.22` (a port constant). The sound is not bit-exact with the PS1. |
| **GPU / OT / VRAM** (basis of D2-2 and D2-3) | No PsyCross packet converter (`PsyX_GPU.cpp`) and no OpenGL; OT as a bucket vector (`d2_ot_pool`) instead of a linked list; palettes become pool handles (`d2_clut_pool`); drawing through the custom `rsp_d2gpu.S` microcode and `psyx_rdp.cpp`; building projection on the RSP (`rsp_d2vp.S`). | **Primitive tables** `g_PrimTab1/2` (320 KB each, 640 KB): per frame in mission 3 (ares-64, `[prims]` log), ~90 ground quads and ~470 building quads already use a **port-own packet** (code `0xB3`/ground, 36 bytes, not a PS1 GPU command; `d2n_set_ft4` in `d2_vtxcache.cpp`), and ~200 are still **PS1 GPU packets** (`POLY_GT3`, `POLY_G4`, `SPRT`, `TILE`... from cars, sky, debris, HUD) and **two OTs of 4224 buckets** (`d2_ot_pool`, 66 KB) ordered by the GTE `OTZ`; `DrawOTag` walks the OT and `d2_native_dispatch` (777 per frame in mission 3) decodes each packet's code. **PS1 VRAM as a 1024x512 16-bit image** (`d2_vramLc` and `d2_vramR`, 512 KB each, ~1 MB), with `LoadImage` (107 calls in 70 s of boot), `StoreImage`, `MoveImage` by copy. Format conversion (nibbles/bytes for the RDP) happens once, in `LoadImage`; the per-polygon cost is managing the 64x64 window and palettes in TMEM (`upload_win` 757/frame, `upload_pal_bank` 770/frame). | Per-frame cost of this layer in mission 3 (ares-64): `d2_native_dispatch` 2.2 ms + `d2_native_ft4_inner` 3.5 + `upload_win` 2.3 + `upload_pal_bank` 1.6 + `rsp_ft4` 2.5 = ~12 ms of 50.7 ms. |

**Correction of earlier text.** The README said "GTE removed" and "direct RDP rendering with the Tiny3D engine". The first holds only for registers and opcodes (see the GTE row above); the second was wrong for the default build: the Tiny3D path (`D2_T3D_WORLD`) is off by default and drawing uses the custom `rsp_d2gpu.S` microcode and direct RDP (`psyx_rdp.cpp`).

---

## Technical Architecture

```
                    ┌────────────────────────────┐
                    │    REDRIVER2 Game Engine   │
                    │   (Physics, AI, Camera)    │
                    └─────────────┬──────────────┘
                                  │
                    ┌─────────────┴──────────────┐
                    │  N64 Platform / Native GTE │
                    │   (Vector Transformations) │
                    └──────┬──────────────┬──────┘
                           │              │
           ┌───────────────┴────┐   ┌─────┴────────────────┐
           │ Tiny3D / Direct RDP│   │  libdragon Subsystems│
           │   (Rasterization)  │   │ (DragonFS, Audio/SFX)│
           └────────────────────┘   └──────────────────────┘
```

1. **VR4300 CPU @ 93.75 MHz**: Executes native C code compiled by GCC MIPS64. PS1 Geometry Transformation Engine (GTE) operations have been replaced by native 32/64-bit matrix math routines, with critical function placement configured via linker script (`hot.ld`) to maximize the 16 KB L1 instruction cache.
2. **Reality Coprocessor (RCP - RSP / RDP)**: The RSP dispatches display lists via modern libdragon and Tiny3D microcodes, while the RDP renders 16-bit RGBA primitives with point sampling and perspective texture correction.
3. **Memory Management**: Originally designed for the PS1's 2 MB RAM layout, level heaps, model pointer arrays, and vertex queues were retuned to stay safely within the 8 MB N64 address space.
4. **DragonFS (DFS)**: The cartridge filesystem stores level lumps, models, textures, and converted audio, loaded with zero seek latency via cart DMA.

---

## System Requirements

### To Play
- **Original Hardware**: Nintendo 64 console with an **Expansion Pak (8 MB RAM)** installed + a compatible flashcart (EverDrive-64 v2.5+, X7, SummerCart64, or ED64Plus).
- **Emulator**: [Ares](https://ares-emulator.github.io/) (v138+ recommended with Expansion Pak enabled). Other emulators supporting modern libdragon RDPQ microcode (e.g. simple64) are also supported.

### To Build
- **Operating System**: Linux (Ubuntu 22.04 LTS / 24.04 LTS) or Windows 10/11 using **WSL2** (Ubuntu).
- **Toolchain & SDK**:
  - `mips64-elf-gcc` (GCC 14+ or GCC 16+ from the libdragon toolchain).
  - [libdragon](https://github.com/DragonMinded/libdragon) (preview branch, installed to `/opt/libdragon`).
- **Build Utilities**:
  - `python3` (for data extraction and asset patching).
  - `ffmpeg` & `ffprobe` (for XA audio and FMV video conversion).
  - `git` & `make`.

---

## Obtaining and Preparing Game Discs

To extract the original game data:

1. Obtain a raw binary CD image of **Driver 2 (PlayStation 1, Disc 1)** in `.bin` format (2352 bytes per sector).
2. Create the `data/` folder in the project root if it does not already exist.
3. Place and rename the file as:
   ```
   data/Driver2CD1.bin
   ```
4. *(Optional)* To include cutscenes from Disc 2, set the `CD2=/path/to/Driver2CD2.bin` variable during build.

---

## Build Instructions

### 1. Clone the Repository with Submodules

```bash
git clone --recurse-submodules https://github.com/Sunshinin11/Driver-2-N64.git
cd Driver-2-N64
```

If already cloned without recursive submodules:
```bash
git submodule update --init --recursive
```

### 2. Set Up the REDRIVER2 Engine

Run the engine setup script to download and patch upstream engine sources:

```bash
bash setup_engine.sh
```

This script:
- Fetches the pinned commits of REDRIVER2 and PsyCross.
- Replaces x86-specific trap calls with MIPS-safe equivalents.
- Executes `patch_engine.py` to adapt endianness, memory heaps, and rendering hooks.

### 3. Build the ROM

With `data/Driver2CD1.bin` in place, run:

```bash
bash build.sh
```

The build pipeline will:
1. Extract city maps, textures, and models from CD1 into `filesystem_d2/`.
2. Convert audio samples and XA voice lines into native WAV64 format.
3. Compile all C/C++ source files and link the ELF executable.
4. Pack the DragonFS cartridge filesystem and produce the output ROM: **`d2_n64.z64`**.

To clean intermediate build files:
```bash
bash build.sh clean
```

On Windows, `build_d2.ps1` runs the build through WSL. Useful options:
- `-Log`: enables telemetry (ISViewer/USB) and the FPS counter.
- `-Extra '-DFLAG'` / `-MakeVars 'VAR=value'`: extra flags (e.g. `-MakeVars 'DIST_BAL=0 FRAME_PACE=0'`).

---

## Controls & Gameplay

The Nintendo 64 controller layout maps closely to the classic Driver 2 controls:

| Nintendo 64 Controller | In-Game Action | Original PS1 Input |
|---|---|---|
| **Analog Stick / D-Pad** | Steering (Turn Left / Right) | D-Pad / Left Stick |
| **A Button** | Accelerate | ✕ (Cross) |
| **B Button** | Brake / Reverse | ◻ (Square) |
| **Z Trigger** or **C-Down Button** | Handbrake | △ (Triangle) / R1 |
| **C-Up Button** | Cycle Camera View | Camera Toggle |
| **C-Left / C-Right Buttons** | Look Left / Look Right / Rear View | L2 / R2 |
| **R Trigger** | Horn / Mission Actions | L1 / R1 |
| **L Trigger** | Burnout / Wheelspin | Accelerate + Brake |
| **Start Button** | Pause / Options Menu | Start |

---

## Emulation and Real Hardware

### Recommended Emulators
- **[Ares](https://ares-emulator.github.io/)**: Provides highest-accuracy emulation of modern RSP/RDP microcodes used by libdragon. Ensure the **Expansion Pak (8 MB)** option is enabled in system settings.
- **simple64**: High compatibility with recent libdragon homebrew titles.

### Flashcarts on Real Hardware
- The compiled ROM (`d2_n64.z64`) can be copied directly to the SD card of your **EverDrive-64** (v2.5+ or X7) or **SummerCart64**.
- An authentic or high-quality third-party **Expansion Pak** must be installed in the console's memory jumper bay.

---

## Gallery

> 📸 **Authorized Screenshots Pending**: The [`docs/media/`](docs/media/) directory is reserved for genuine in-game screenshots captured from hardware and high-accuracy Ares emulator runs. Gameplay captures are undergoing authorization and will be added directly to this folder by the developer. No simulated or third-party placeholder images are included.

---

## Credits & Licenses

- **[REDRIVER2 Team](https://github.com/OpenDriver2/REDRIVER2)**: Original reverse engineering and decompilation of Driver 2 for PC.
- **[PsyCross Team](https://github.com/OpenDriver2/PsyCross)**: Cross-platform implementation of PlayStation 1 system APIs.
- **[libdragon Team](https://github.com/DragonMinded/libdragon)**: Modern open-source software development kit for Nintendo 64.
- **[Tiny3D](https://github.com/sp1180/tiny3d)**: High-performance 3D rasterization library for libdragon.
- **Reflections Interactive & Ubisoft**: Original game designers, programmers, and copyright holders of Driver 2.


## Testado e descartado / Tested and discarded

- **FT4 rápido (`d2_ft4_fast`, branch `wip-ft4-fast`)**: CPU 34,13 -> 33,10 ms/quadro, mas total 50,78 vs 50,65 ms e preenchimentos de cache I 6,0 vs 5,2 ms (D 8,4 vs 8,1). Sem ganho líquido; não entrou na main.
- **FT4 fast path (`d2_ft4_fast`, branch `wip-ft4-fast`)**: CPU 34.13 -> 33.10 ms/frame, but total 50.78 vs 50.65 ms and I-cache fill 6.0 vs 5.2 ms (D 8.4 vs 8.1). No net gain; not merged to main.

- **Recalibração do layout do icache (icopt) na main de60d56**: bancada da missão 3, 51,0 -> 50,8 ms/quadro (19,60 -> 19,70 fps), preenchimento I 7,0 -> 5,5 ms (D 8,0). Novo `hot.ld`. / **I-cache layout recalibration (icopt) on main de60d56**: mission 3 bench 51.0 -> 50.8 ms/frame (19.60 -> 19.70 fps), I fill 7.0 -> 5.5 ms (D 8.0). New `hot.ld`.

- **icopt apos D2-1g/h**: bancada missao 3 limitada a 3 VBlanks (FRAME_PACE=3, ~50 ms): total 50,9 ms; trabalho real (computo+fill I+fill D) 47,6 (antes) -> 48,0 ms: computo 34,07 -> 33,47, mas fill I 5,5 -> 6,0 e D 8,0 -> 8,6. Sem ganho liquido medido no pacing de 3 VBlanks; as mudancas ficam por serem nativas. / Mission 3 bench is capped at 3 VBlanks: total 50.9 ms; real work 47.6 -> 48.0 ms (compute -0.6, fills +1.1). No measured net gain; kept because they are native.

- **GTE D2-1g/h (PlotModelSubdivNxN com cache de projecao; DisplayDebris, DrawWheelObject, DrawCarObject, PlotHorizonMDL projetam direto, sem V0..V2/SXY/SZ/MAC do modelo)**: estado identico em 2169 passos e 8 hashes de imagem identicos nos dois lotes; computo 34,07 -> 31,65 ms/quadro (o I fill sobe a ~11,9 ms ate recalibrar o layout com icopt). Ainda no modelo d2xf: demais funcoes de debris.c, job_fx, event, motion_c, shadow, targets, ComputeCarLightingLevels, variantes de iluminacao. / Direct projection for these functions; identical state and images; compute 34.07 -> 31.65 ms/frame (I fill ~11.9 ms until icopt is re-run). Still on the d2xf register model: remaining debris.c, job_fx, event, motion_c, shadow, targets, car lighting.

- **GTE D2-1d/e/f (plotCarPolyB3/FT3/GT3 diretos, `d2_vc_car_b3`)**: estado identico em 2169 passos, 8 hashes de imagem (angrylion) identicos; computo 34,13 -> 33,44 ms/quadro (total 51,04 ms: o I fill subiu para 7,0 ms por deslocamento do layout, pendente de novo icopt). / Direct car polys: identical state and image hashes; compute 34.13 -> 33.44 ms/frame; I fill rose to 7.0 ms due to layout shift (icopt re-run pending).
