"""Convert selected STR videos to H.264 (decoded by the RSP, libdragon h264.h) and synchronized WAV64 streams."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

MOVIE = re.compile(r"DRIVER2/FMV/\d+/RENDER(\d+)\.STR$", re.IGNORECASE)
SECTOR_SIZE = 2352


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
            video = output / f"{stem}.h264"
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
            encoded = Path(tmp) / f"{stem}.h264"
            # Formato original: 320x176 em tela larga, 30 quadros/s (o ffmpeg le o STR na metade da velocidade: PTS/2), sem reducao.
            # Qualidade constante (CRF) para todos os videos, em vez de taxa fixa: as cenas dificeis recebem mais bits. Limites do
            # decodificador da libdragon: baseline, sem CABAC, sem quadros B e sem filtro de blocos.
            fps = os.environ.get("D2_FMV_FPS", "30")
            subprocess.run(ffmpeg + [
                "-map", "0:v:0", "-vf", f"setpts=PTS/2,setsar=1,fps={fps}",
                "-c:v", "libx264", "-profile:v", "baseline", "-pix_fmt", "yuv420p", "-preset", "veryslow", "-tune", "film",
                "-crf", os.environ.get("D2_FMV_CRF", "26"),
                "-x264-params", "no-deblock=1:cabac=0:bframes=0:ref=1:weightp=0:keyint=300:vbv-maxrate=450:vbv-bufsize=900",
                "-threads", "1", "-f", "h264", str(encoded)], check=True, cwd=tmp)   # uma thread: o mesmo disco gera sempre o mesmo arquivo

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
            video.write_bytes(encoded.read_bytes())
            found.add(number)
    return found
