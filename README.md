# Driver 2 — Nintendo 64 Port

[🇧🇷 Português](#-driver-2-para-nintendo-64) | [🇺🇸 English](#-driver-2-for-nintendo-64)

---

# 🇧🇷 Driver 2 para Nintendo 64

Port nativo de **Driver 2: The Wheelman Is Back** (PlayStation 1, 2000) para o console **Nintendo 64**, construído a partir da descompilação e engenharia reversa do projeto de código aberto [REDRIVER2](https://github.com/OpenDriver2/REDRIVER2) e utilizando o SDK moderno [libdragon](https://github.com/DragonMinded/libdragon).

O código original em C/C++ executa diretamente no processador MIPS VR4300 do N64 sem emulação de CPU, empregando transformações vetoriais nativas, renderização direta no RDP com o motor [Tiny3D](https://github.com/sp1180/tiny3d), áudio comprimido em VADPCM/WAV64 e armazenamento de ativos no sistema de arquivos de cartucho DragonFS.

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
- **Expansion Pak Obrigatório**: A memória padrão de 4 MB do console é insuficiente; o jogo exige a expansão de 8 MB RDRAM.
- **Taxa de Quadros em Cenas Complexas**: Dependendo da densidade poligonal de prédios e do número de viaturas em perseguição, quedas de framerate podem ocorrer. Otimizações de pipeline continuam em desenvolvimento ativo.
- **Suporte Multicidades**: O build padrão embute a cidade de Chicago para garantir estabilidade e tempos ágeis de compilação. As cidades de Havana, Rio de Janeiro e Las Vegas requerem ativação seletiva através de sinalizadores do Makefile.
- **Teto do hardware**: A RAM está no limite (cerca de 10 KB livres em jogo), por isso os menus continuam em 320x240; o modo 512x480 existe como experimento (`-DD2_HIRES_FE`), mas não cabe na memória.

### Atualizações Recentes (dezembro de 2026)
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

The game's original C/C++ logic runs natively on the N64's MIPS VR4300 processor without CPU emulation, featuring native vector transformations, direct RDP rasterization powered by [Tiny3D](https://github.com/sp1180/tiny3d), compressed VADPCM/WAV64 audio, and DragonFS cartridge-based asset storage.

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
- **Expansion Pak Required**: The console's base 4 MB memory is insufficient; the port requires the 8 MB RDRAM expansion.
- **Framerate in Dense Scenes**: In scenes with complex building clusters and multiple police cars in pursuit, framerate drops may occur. Profiling and microcode optimization remain ongoing.
- **Multi-City Configuration**: The default build targets Chicago to maintain fast compilation and stability. Havana, Rio de Janeiro, and Las Vegas can be enabled through Makefile flags.
- **Hardware ceiling**: RAM is at the limit (about 10 KB free in-game), so menus stay at 320x240; a 512x480 mode exists as an experiment (`-DD2_HIRES_FE`) but does not fit in memory.

### Recent Updates (December 2026)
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
