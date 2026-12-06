#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
import pathlib, struct, sys, zipfile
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
    assert identity(cloud)[b"TITLE_ID"]==b"VTRP00001"
    assert identity(cloud)[b"APP_VER"]==b"00.04"
    assert identity(rp)[b"TITLE_ID"]==b"VRPS50001"
    assert "eboot.bin" in c and "eboot.bin" in r
    assert "assets/psn-ca-bundle.pem" in r
    assert not any(n.startswith("remoteplay/") or n=="remoteplay.self" for n in c)
    with zipfile.ZipFile(sys.argv[3],"w",zipfile.ZIP_DEFLATED) as out:
        for n in sorted(c):out.writestr(n,cloud.read(n))
        out.writestr("remoteplay.self",rp.read("eboot.bin"))
        for n in sorted(r):
            if n.startswith("assets/"):out.writestr("remoteplay/"+n,rp.read(n))
with zipfile.ZipFile(sys.argv[3]) as z:
    entries(z);assert identity(z)[b"TITLE_ID"]==b"VTRP00001"
    assert z.getinfo("remoteplay.self").file_size>0
