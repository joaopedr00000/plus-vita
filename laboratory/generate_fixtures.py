#!/usr/bin/env python3
"""Generate public-domain synthetic AVC access units; no game or account data."""
import argparse
import pathlib
import re
import struct
import subprocess

def generate(out):
    out.mkdir(parents=True, exist_ok=True)
    for fps in (30, 60):
        for rate in (6, 10, 15):
            raw = subprocess.check_output([
                "ffmpeg", "-hide_banner", "-loglevel", "error", "-f", "lavfi",
                "-i", f"testsrc2=size=1280x720:rate={fps}", "-frames:v", str(fps*3),
                "-c:v", "libx264", "-pix_fmt", "yuv420p", "-profile:v", "main",
                "-level:v", "4.1", "-preset", "veryfast", "-tune", "zerolatency",
                "-b:v", f"{rate}M", "-minrate", f"{rate}M", "-maxrate", f"{rate}M",
                "-bufsize", f"{rate}M", "-x264-params",
                f"aud=1:repeat-headers=1:bframes=0:ref=1:keyint={fps}:min-keyint={fps}:scenecut=0:nal-hrd=cbr",
                "-f", "h264", "-"])
            # AUD delimiters separate complete access units (including SPS/PPS).
            starts = [m.start() for m in re.finditer(rb"\x00\x00(?:\x00)?\x01\x09", raw)]
            if len(starts) != fps*3 or starts[0] != 0:
                raise RuntimeError(f"Unexpected AUD layout: {fps}/{rate}: {len(starts)}")
            starts.append(len(raw))
            units = [raw[a:b] for a,b in zip(starts, starts[1:])]
            if max(map(len, units)) > 2*1024*1024:
                raise RuntimeError("Oversized access unit")
            with (out/f"clip-{fps}-{rate}.pvf").open("wb") as f:
                f.write(b"PVLAB001"+struct.pack("<III",fps,rate,len(units)))
                for unit in units:
                    f.write(struct.pack("<I",len(unit))+unit)
            print(f"{fps}fps {rate}Mbps {len(units)} access units {len(raw)} bytes")
if __name__ == "__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--out",type=pathlib.Path,default=pathlib.Path("laboratory/fixtures"))
    generate(p.parse_args().out)
