#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Generate reproducible local test clips; no private game footage."""
import pathlib
import re
import struct
import subprocess
import sys
out=pathlib.Path(sys.argv[1])
out.mkdir(parents=True,exist_ok=True)
for w,h in ((256,144),(426,240),(640,360),(854,480),(960,540),(1280,720)):
    for fps in (30,60):
        count=fps
        data=subprocess.check_output(["ffmpeg","-hide_banner","-loglevel","error","-f","lavfi","-i",f"testsrc2=size={w}x{h}:rate={fps}",
            "-frames:v",str(count),"-pix_fmt","yuv420p","-c:v","libx265","-preset","ultrafast","-tune","zerolatency",
            "-x265-params",f"aud=1:repeat-headers=1:bframes=0:open-gop=0:keyint={fps}:min-keyint={fps}:scenecut=0:pools=1:frame-threads=1:log-level=error",
            "-f","hevc","-"])
        starts=[m.start() for m in re.finditer(rb"\x00\x00(?:\x00)?\x01\x46[\x01-\x07]",data)]
        if len(starts)!=count or starts[0]!=0:
            raise RuntimeError(f"Unexpected HEVC access units {w}x{h}/{fps}: {len(starts)}")
        starts.append(len(data))
        with (out/f"hevc-{w}x{h}-{fps}.pvf").open("wb") as f:
            f.write(struct.pack("<III",count,w,h))
            for a,b in zip(starts,starts[1:]):
                f.write(struct.pack("<I",b-a)+data[a:b])
