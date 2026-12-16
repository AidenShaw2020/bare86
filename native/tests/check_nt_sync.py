# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the actual NT5 descriptor sender with a simulated WGPU aperture."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
src = (root / "drivers/nt/wgpu_nt.c").read_text()
sender = src[src.index("static NTSTATUS wgpu_coherent_submit("):
             src.index("static NTSTATUS wgpu_coherent_rectangle(")]
fixture = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "wgpu_triangle.h"
typedef unsigned int ULONG;
typedef unsigned char UCHAR;
typedef int NTSTATUS, BOOL;
enum { WGPU_READY=1, WGPU_BUSY=4, WGPU_ERROR=2, WGPU_NT_BATCH=64, WGPU_NT_DESCRIPTOR=16,
       STATUS_NOT_SUPPORTED=-4, STATUS_SUCCESS=0, STATUS_DEVICE_NOT_READY=-1, STATUS_DEVICE_CONFIGURATION_ERROR=-2,
       STATUS_IO_DEVICE_ERROR=-3 };
typedef struct {
    ULONG coherent_fence, sync_submit, aperture_bytes;
    volatile ULONG aperture[32];
} WgpuNtDevice;
typedef struct { ULONG fence; } WgpuNtFillResult;
#define RtlCopyMemory memcpy
static ULONG submitted, completed, reads, writes, fail, status;
static ULONG wgpu_next_fence(ULONG n) { return n+1 ? n+1 : 1; }
static ULONG wgpu_read(WgpuNtDevice *d, ULONG reg) {
    ++reads;
    assert(reg==12 || reg==40 || reg==44 || reg==36);
    return reg==12 ? status : reg==40 ? submitted : reg==44 ? completed : 0;
}
static void wgpu_write(WgpuNtDevice *d, ULONG reg, ULONG value) {
    if (reg==32) {assert(!d->sync_submit && !value); return;}
    assert(value==16 && reg==(d->sync_submit ? WGPU_REG_SYNC_SUBMIT : 36));
    if (d->aperture[7]==WGPU_FLAG_RESIDENT_DRAW ||
        d->aperture[7]==WGPU_FLAG_RESIDENT_FLAT_BATCH) {
        assert(d->sync_submit && d->aperture[4]==64 && d->aperture[5]==4);
        ++writes;
        if (!fail) submitted=d->aperture[6];
        d->aperture[4]=WGPU_SYNC_RESULT_TAG | fail;
        return;
    }
    assert(d->aperture[4]==64 && d->aperture[5]==4 && d->aperture[7]==29);
    assert(d->aperture[16]==123 && d->aperture[6]==wgpu_next_fence(submitted));
    ++writes;
    if (fail==1) return;
    submitted=d->aperture[6];
    if (fail!=2) d->aperture[0]=completed=submitted;
    d->aperture[4]=WGPU_SYNC_RESULT_TAG | (fail==3);
}
static void wgpu_surface_result(WgpuNtFillResult *r, ULONG n) { r->fence=n; }
''' + sender + r'''
int main(void) {
    ULONG data=123;
    WgpuNtFillResult result={0};
    WgpuNtDevice dev={0,1,128};
    #define SEND() wgpu_coherent_submit(&dev,&data,4,29,&result)
    assert(SEND()==STATUS_DEVICE_NOT_READY && !writes);
    status=WGPU_READY;
    assert(!SEND() && result.fence==1);
    reads=0;
    assert(!SEND() && result.fence==2 && !reads);
    for(fail=1;fail<=3;fail++){
        unsigned prior=writes;
        assert(SEND()==STATUS_IO_DEVICE_ERROR && !dev.coherent_fence);
        assert(writes==prior+1 && result.fence==2);
        completed=submitted;
    }
    fail=0;
    assert(!wgpu_coherent_submit(&dev,&data,4,WGPU_FLAG_RESIDENT_DRAW,&result));
    assert(result.fence==submitted && completed!=submitted);
    fail=1;
    assert(wgpu_coherent_submit(&dev,&data,4,WGPU_FLAG_RESIDENT_FLAT_BATCH,&result)==STATUS_NOT_SUPPORTED);
    assert(dev.coherent_fence==submitted);
    fail=2;
    assert(wgpu_coherent_submit(&dev,&data,4,WGPU_FLAG_RESIDENT_DRAW,&result)==STATUS_IO_DEVICE_ERROR);
    assert(!dev.coherent_fence);
    completed=submitted;
    fail=0;
    dev.aperture_bytes=64;
    assert(SEND()==STATUS_DEVICE_CONFIGURATION_ERROR);
    dev.aperture_bytes=128;
    dev.sync_submit=0;
    submitted=completed=~0u;
    assert(!SEND() && result.fence==1 && !dev.coherent_fence);
    puts("NT5 synchronous and legacy completion, failure handling and bounds PASS");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / "probe.c"
    exe = path.with_suffix(".exe")
    path.write_text(fixture)
    subprocess.run([os.environ.get("CC", "cc"), "-O2", "-std=c11",
                    "-I", str(root / "pc"), str(path), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
