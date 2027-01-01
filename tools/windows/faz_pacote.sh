#!/bin/bash
# faz_pacote.sh PECAS PROGRAMA DESTINO : monta o ZIP do gerador de ROM para Windows (roda no Linux, com o zip)
#   PECAS     tem python/ (CPython 3.12 para Windows) e tools/ (as da libdragon e o ffmpeg.exe).
#             As ferramentas sao compiladas com o mingw-w64 (-static) e o utf8.rc daqui, para aceitar pastas com acento.
#   PROGRAMA  tem d2_n64.elf.stripped, .elf.sym, libdragon.version e intro/*.sprite, como saem da compilacao da ROM
#             PECAS tem ainda lz4/ (o modulo lz4 do Python para Windows). Antes: bash setup_engine.sh, que baixa os textos do REDRIVER2
#   DESTINO   onde o ZIP fica
set -e; A=$(realpath "$1"); E=$(realpath "$2"); mkdir -p "$3"; Z=$(realpath "$3"); cd "$(dirname "$0")/../.."
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; P="$T/Driver 2 64 - ROM Builder"; mkdir -p "$P/bin/engine/intro" "$P/bin/scripts" "$P/bin/tools" "$P/bin/assets/lang" "$P/bin/assets/ltxt"
cp -rL "$A/python" "$P/bin/"; for t in mkdfs n64tool ed64romconfig audioconv64 ffmpeg; do cp "$A/tools/$t.exe" "$P/bin/tools/"; done
cp tools/windows/*.py "$P/bin/scripts/"; cp "tools/windows/BUILD ROM.bat" "$P/"; sed 's/$/\r/' tools/windows/README.txt > "$P/README.txt"
cp "$E/libdragon.version" "$P/bin/engine/"; cp "$E"/intro/dragon[1-4].sprite "$P/bin/engine/intro/"
cp "$E/d2_n64.elf.stripped" "$E/d2_n64.elf.sym" "$P/bin/engine/"
cp -rL "$A/lz4" "$P/bin/scripts/"; cp tools/{build_lang,convert_fmv_n64,convert_music_wav64,convert_sfx_wav64,convert_xa_wav64,extract_cd,pack_levels}.py "$P/bin/scripts/"
cp assets/lang/* "$P/bin/assets/lang/"; cp port/redriver2/data/DRIVER2/LANG/{EN,FR,GE,IT,SP}_*.LTXT "$P/bin/assets/ltxt/"
cd "$T"; rm -f "$Z/Driver-2-64-ROM-Builder-Windows.zip"; zip -9 -q -r "$Z/Driver-2-64-ROM-Builder-Windows.zip" *; ls -la "$Z/Driver-2-64-ROM-Builder-Windows.zip"
