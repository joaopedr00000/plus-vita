#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Apply an independently implemented Vita worker-stack workaround."""
import pathlib
import re
import sys
root=pathlib.Path(sys.argv[1])
header=root/"libavutil/thread.h"
s=header.read_text()
needle="#include <pthread.h>"
if needle not in s:
    raise SystemExit("FFmpeg pthread header changed")
helper="""
static inline int pv_vita_pthread_create(pthread_t *thread, const pthread_attr_t *attr,
                                        void *(*start)(void *), void *arg)
{
    if (attr)
        return pthread_create(thread, attr, start, arg);
    pthread_attr_t local;
    int ret = pthread_attr_init(&local);
    if (ret)
        return ret;
    ret = pthread_attr_setstacksize(&local, 1024 * 1024);
    if (!ret)
        ret = pthread_create(thread, &local, start, arg);
    pthread_attr_destroy(&local);
    return ret;
}
"""
if "pv_vita_pthread_create" not in s:
    header.write_text(s.replace(needle,needle+"\n"+helper,1))
count=0
for name in ("libavcodec/pthread_frame.c","libavutil/slicethread.c","libavcodec/executor.c","libavutil/executor.c"):
    f=root/name
    if f.exists():
        s=f.read_text()
        s,n=re.subn(r"(?<![\w])pthread_create\(", "pv_vita_pthread_create(",s)
        if n:
            f.write_text(s)
            count+=n
if not count:
    raise SystemExit("No FFmpeg worker patch points found")
print("Patched worker creation calls:",count)
