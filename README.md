# Driver 2 para Nintendo 64

![Versão](https://img.shields.io/badge/vers%C3%A3o-1.0.0-c8102e) ![Plataforma](https://img.shields.io/badge/plataforma-Nintendo%2064-2b2b2b) ![SDK](https://img.shields.io/badge/SDK-libdragon-e03c31)

[![Listed on PlayPorted](https://playported.com/badge.svg)](https://playported.com/ports/4549-driver-2-back-on-the-streets/)

[Português](#português) | [English](#english)

![Modo PS1 e modo N64 em Chicago](docs/media/comparacao_chicago_dia.png)

## Português

Port de **Driver 2** (PlayStation, 2000) para o Nintendo 64, feito a partir da descompilação [REDRIVER2](https://github.com/OpenDriver2/REDRIVER2) com a [libdragon](https://github.com/DragonMinded/libdragon).

> Este repositório não contém a ROM nem os arquivos do jogo. Para compilar, você precisa do seu próprio disco 1 de Driver 2 (PlayStation).

### O que tem na versão 1.0.0
- As quatro cidades, a campanha e os modos de jogo em uma única ROM de 64 MB.
- **Dois modos gráficos**, trocados no menu: **N64** (padrão), com correção de perspectiva, z-buffer, anti-aliasing e neblina, e **PS1**, fiel ao original.
- **Português e inglês**, trocados no menu, sem depender do idioma do disco.
- 33 vídeos em H.264, a 320x176 e 30 quadros por segundo.
- Menus em 640x480.
- Vibração com o Rumble Pak.
- Configurações e progresso salvos no cartucho.

### Imagens

| Chicago | Havana | Chicago à noite |
|---|---|---|
| ![Chicago](docs/media/n64_chicago_dia.png) | ![Havana](docs/media/n64_havana.png) | ![Chicago à noite](docs/media/n64_chicago_noite.png) |

| Menu principal | Gráficos | Idioma |
|---|---|---|
| ![Menu principal](docs/media/menu_principal.png) | ![Opção de gráficos](docs/media/menu_graficos.png) | ![Opção de idioma](docs/media/menu_idioma.png) |

**PS1 (esquerda) e N64 (direita)**

![Comparação em Havana](docs/media/comparacao_havana.png)
![Comparação em Chicago à noite](docs/media/comparacao_chicago_noite.png)

### Desempenho
Tempo médio por quadro no ares64, em milissegundos. 33,3 ms equivalem a 30 quadros por segundo.

| Rota | PS1 | N64 |
|---|---|---|
| Chicago, dia | 33,5 | 33,6 |
| Chicago, noite | 33,8 | 33,9 |
| Havana | 35,0 | 36,4 |

### Para jogar
- Nintendo 64 com **Expansion Pak** e um flashcart, ou o emulador [ares](https://ares-emu.net/).
- Rumble Pak opcional, em Opções > Jogabilidade > Vibração.

| Controle | No carro |
|---|---|
| Analógico ou direcional | Dirigir |
| A | Acelerar |
| B | Frear e dar ré |
| C cima | Freio de mão |
| C baixo | Queimar pneu |
| L | Virar mais rápido |
| R | Buzina ou sirene |
| Z / C esquerda | Olhar para a esquerda / direita |
| C direita | Trocar a câmera |
| Cima + C cima | Sair do carro |
| Start | Pausar |

### Para compilar
Linux ou Windows com WSL2, com a libdragon (branch `preview`) em `/opt/libdragon`, `python3`, `ffmpeg`, `git` e `make`.

```bash
git clone --recurse-submodules https://github.com/Sunshinin11/Driver-2-N64.git
cd Driver-2-N64
bash tools/libdragon_rspq.sh      # uma vez: ajusta e reinstala a libdragon
mkdir -p data                     # coloque aqui o disco 1 como data/Driver2CD1.bin
bash setup_engine.sh
bash build.sh                     # gera d2_n64.z64
```

### Limitações
- Exige o Expansion Pak.
- O reverb e o envelope de som do PS1 não são reproduzidos.
- Cenas pesadas podem ficar abaixo de 30 quadros por segundo.

O registro técnico completo está em [docs/HISTORICO.md](docs/HISTORICO.md).

---

## English

Port of **Driver 2** (PlayStation, 2000) to the Nintendo 64, built on the [REDRIVER2](https://github.com/OpenDriver2/REDRIVER2) decompilation with [libdragon](https://github.com/DragonMinded/libdragon).

> This repository does not contain the ROM or any game files. To build it you need your own Driver 2 disc 1 (PlayStation).

### What is in version 1.0.0
- All four cities, the campaign and the game modes in a single 64 MB ROM.
- **Two graphics modes**, switched in the menu: **N64** (default), with perspective correction, z-buffer, anti-aliasing and fog, and **PS1**, faithful to the original.
- **Portuguese and English**, switched in the menu, regardless of the disc language.
- 33 H.264 videos at 320x176 and 30 frames per second.
- 640x480 menus.
- Rumble Pak vibration.
- Settings and progress saved to the cartridge.

### Performance
Average frame time in ares64, in milliseconds. 33.3 ms equals 30 frames per second.

| Route | PS1 | N64 |
|---|---|---|
| Chicago, day | 33.5 | 33.6 |
| Chicago, night | 33.8 | 33.9 |
| Havana | 35.0 | 36.4 |

### Playing
- Nintendo 64 with an **Expansion Pak** and a flashcart, or the [ares](https://ares-emu.net/) emulator.
- Optional Rumble Pak, under Options > Gameplay > Vibration.

| Controller | In the car |
|---|---|
| Stick or D-pad | Steer |
| A | Accelerate |
| B | Brake and reverse |
| C up | Handbrake |
| C down | Burnout |
| L | Steer faster |
| R | Horn or siren |
| Z / C left | Look left / right |
| C right | Change camera |
| Up + C up | Leave the car |
| Start | Pause |

### Building
Linux or Windows with WSL2, with libdragon (`preview` branch) in `/opt/libdragon`, `python3`, `ffmpeg`, `git` and `make`.

```bash
git clone --recurse-submodules https://github.com/Sunshinin11/Driver-2-N64.git
cd Driver-2-N64
bash tools/libdragon_rspq.sh      # once: adjusts and reinstalls libdragon
mkdir -p data                     # put disc 1 here as data/Driver2CD1.bin
bash setup_engine.sh
bash build.sh                     # creates d2_n64.z64
```

### Limitations
- The Expansion Pak is required.
- The PS1 sound reverb and envelopes are not reproduced.
- Heavy scenes may drop below 30 frames per second.

The full technical log is in [docs/HISTORICO.md](docs/HISTORICO.md).

---

## Créditos / Credits
- [REDRIVER2](https://github.com/OpenDriver2/REDRIVER2) e/and [PsyCross](https://github.com/OpenDriver2/PsyCross): descompilação e compatibilidade / decompilation and compatibility.
- [libdragon](https://github.com/DragonMinded/libdragon): SDK do Nintendo 64.
- [Tiny3D](https://github.com/HailToDodongo/tiny3d): biblioteca 3D / 3D library.
- Rafael Silva (Mistura de Bits): tradução PT-BR usada como referência / PT-BR translation used as reference.
- Reflections Interactive e/and Infogrames: Driver 2 original.

Projeto de fã, sem ligação com os detentores dos direitos. / Fan project, not affiliated with the rights holders.
