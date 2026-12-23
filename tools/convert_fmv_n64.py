"""Convert selected STR videos to MPEG-1 and synchronized WAV64 streams."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

MOVIE = re.compile(r"DRIVER2/FMV/\d+/RENDER(\d+)\.STR$", re.IGNORECASE)
SECTOR_SIZE = 2352


MPEG1_TAIL = bytes([0, 0, 1, 0xB7]) + bytes(16)


def convert_fmv(disc, sector_size, files, output, selection):
    if sector_size != SECTOR_SIZE:
        raise ValueError("FMV requires a raw disc image with 2352-byte sectors")
    output = Path(output) / "FMV64"
    output.mkdir(parents=True, exist_ok=True)
    audioconv = os.environ.get("AUDIOCONV64", "/opt/libdragon/bin/audioconv64")
    found = set()
    with tempfile.TemporaryDirectory() as tmp:
        raw = Path(tmp) / "movie.str"
        for path, lba, size in files:
            match = MOVIE.fullmatch(path)
            if not match:
                continue
            number = int(match[1])
            if selection is not None and number not in selection:
                continue
            stem = f"R{number:02}"
            video = output / f"{stem}.m1v"
            if video.exists():
                found.add(number)
                continue
            disc.seek(lba * SECTOR_SIZE)
            remaining = ((size + 2047) // 2048) * SECTOR_SIZE
            with raw.open("wb") as dest:
                while remaining:
                    data = disc.read(min(remaining, 1 << 20))
                    if not data:
                        raise ValueError(f"truncated video {path}")
                    dest.write(data)
                    remaining -= len(data)

            ffmpeg = ["ffmpeg", "-y", "-nostdin", "-loglevel", "error",
                      "-f", "psxstr", "-i", str(raw)]
            encoded = Path(tmp) / f"{stem}.m1v"
            # Duas passadas com decisao por taxa-distorcao (mbd rd, trellis, comparacao por SATD, busca de movimento maior),
            # quadro-chave so a cada 10 s e reducao Lanczos. Mesmo tamanho total da conversao anterior (64k numa passada,
            # que estourava para ~80k): 33 videos +1,2 dB de PSNR e +0,02 de SSIM em media, todos melhores.
            video_args = [
                "-map", "0:v:0", "-vf", "setpts=PTS/2,scale=192:144:flags=lanczos,setsar=1,fps=24",
                "-c:v", "mpeg1video", "-pix_fmt", "yuv420p", "-bf", "0",
                "-b:v", os.environ.get("D2_FMV_VBR", "71k"),
                "-mbd", "rd", "-trellis", "2", "-cmp", "2", "-subcmp", "2", "-dia_size", "2", "-last_pred", "3",
                "-mpv_flags", "+mv0", "-g", os.environ.get("D2_FMV_GOP", "240"), "-sc_threshold", "1000000000",
                "-threads", "1"]   # uma thread: o mesmo disco gera sempre o mesmo arquivo
            passlog = str(Path(tmp) / "passlog")
            subprocess.run(ffmpeg + video_args + ["-pass", "1", "-passlogfile", passlog, "-f", "mpeg1video", os.devnull],
                           check=True, cwd=tmp)
            subprocess.run(ffmpeg + video_args + ["-pass", "2", "-passlogfile", passlog, "-f", "mpeg1video", str(encoded)],
                           check=True, cwd=tmp)

            probe = subprocess.run([
                "ffprobe", "-v", "error", "-f", "psxstr", "-select_streams", "a:0",
                "-show_entries", "stream=index", "-of", "csv=p=0", str(raw)],
                check=True, capture_output=True)
            if probe.stdout.strip():
                audio = Path(tmp) / f"{stem}.wav"
                subprocess.run(ffmpeg + ["-map", "0:a:0", "-ac", "1", "-ar",
                                         os.environ.get("D2_FMV_AR", "16000"), str(audio)], check=True)
                subprocess.run([audioconv, "--wav-compress", os.environ.get("D2_FMV_ACOMP", "ulc,quality=45"), "-o", str(output), str(audio)],
                               check=True)
            # O decodificador do MPEG-1 da libdragon (pl_mpeg) le os bits com showbits(), que devolve 0 quando restam
            # menos de 8 bytes no arquivo: a ultima fatia do ultimo quadro era decodificada como lixo (macrobloco -1) e
            # escrevia 16 bytes ANTES do buffer de quadros, corrompendo o cabecalho do bloco do heap; o free() no fim da
            # abertura travava. Fim de sequencia (00 00 01 B7) + preenchimento garante >= 8 bytes depois da ultima fatia.
            video.write_bytes(encoded.read_bytes() + MPEG1_TAIL)
            found.add(number)
    return found
