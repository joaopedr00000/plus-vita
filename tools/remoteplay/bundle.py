#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
import pathlib, struct, sys, zipfile
modern=pathlib.Path(sys.argv[4]) if len(sys.argv)>4 else None
if modern:
    for n in ("icon0.png","ps3.png","ps4.png","ps5.png"):
        assert (modern/n).read_bytes()[:8]==b"\x89PNG\r\n\x1a\n"
def entries(z):
    names=[n for n in z.namelist() if not n.endswith("/")]
    assert len(names)==len(set(names))
    for n in names:
        p=pathlib.PurePosixPath(n)
        assert not p.is_absolute() and ".." not in p.parts and "\\" not in n
    assert z.testzip() is None
    return names
def identity(z):
    d=z.read("sce_sys/param.sfo")
    assert d[:4]==b"\0PSF"
    k,v,n=struct.unpack_from("<III",d,8)
    result={}
    for i in range(n):
        ko,fmt,size,cap,off=struct.unpack_from("<HHIII",d,20+16*i)
        key=d[k+ko:d.index(b"\0",k+ko)]
        result[key]=d[v+off:v+off+size].rstrip(b"\0")
    return result
with zipfile.ZipFile(sys.argv[1]) as cloud,zipfile.ZipFile(sys.argv[2]) as rp:
    c=entries(cloud);r=entries(rp)
    assert identity(cloud)[b"TITLE_ID"]==b"PLVTB0001"
    assert identity(cloud)[b"APP_VER"]==b"00.52"
    assert identity(rp)[b"TITLE_ID"]==b"VRPS50001"
    assert "eboot.bin" in c and "eboot.bin" in r
    assert "assets/psn-ca-bundle.pem" in r
    assert rp.read("eboot.bin")[:4] == b"SCE\0", "Remote Play is not a SELF"
    assert not any(n.startswith("branding/remoteplay/") or n=="remoteplay.self" for n in c)
    with zipfile.ZipFile(sys.argv[3],"w",zipfile.ZIP_DEFLATED) as out:
        for n in sorted(c):
            replacement={"sce_sys/icon0.png":"icon0.png","sce_sys/livearea/contents/bg.png":"bg.png","sce_sys/livearea/contents/startup.png":"startup.png","branding/splash.pvi":"splash.pvi","branding/wordmark.pvi":"wordmark.pvi"}
            if modern and n in replacement:out.writestr(n,(modern/replacement[n]).read_bytes())
            else:out.writestr(n,cloud.read(n))
        if modern:
            out.writestr("branding/modern-icon.jpg",(modern/"modern-icon.jpg").read_bytes())
            for n in ("ps3.png","ps4.png","ps5.png"):
                out.writestr("branding/remoteplay/assets/modern/"+n,(modern/n).read_bytes())
            out.writestr("licenses/CONSOLE-PHOTOS-NOTICE.txt",(modern/"CONSOLE-PHOTOS-NOTICE.txt").read_bytes())
        out.writestr("remoteplay.self",rp.read("eboot.bin"))
        for n in sorted(r):
            if n.startswith("assets/"):out.writestr("branding/remoteplay/"+n,rp.read(n))
with zipfile.ZipFile(sys.argv[3]) as z:
    entries(z);assert identity(z)[b"TITLE_ID"]==b"PLVTB0001"
    assert z.getinfo("remoteplay.self").file_size>0
    assert z.read("remoteplay.self")[:4] == b"SCE\0"
    assert z.getinfo("branding/remoteplay/assets/psn-ca-bundle.pem").file_size>0
    if modern:
        for name,asset in replacement.items():
            assert z.read(name)==(modern/asset).read_bytes(),name
        assert z.read("branding/modern-icon.jpg")== (modern/"modern-icon.jpg").read_bytes()
    # Current B13 updater constraints. Earlier versions require manual installation.
    assert len(entries(z))<=128
    assert sum(z.getinfo(n).file_size for n in entries(z))<=128*1024*1024
    import re
    for n in entries(z):
        assert len(n)<=180 and re.fullmatch(r"[A-Za-z0-9_./-]+",n)
        assert n in ("eboot.bin","cacert.pem","remoteplay.self") or n.startswith(("sce_sys/","branding/","fonts/","licenses/"))
        assert all(part not in ("",".","..") for part in n.split("/"))
