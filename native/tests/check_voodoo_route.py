# SPDX-License-Identifier: GPL-3.0-or-later
"""Check Voodoo2 translation eligibility before any costly snapshots."""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/parity'))
import host_build as b

code = r'''
#include "render_universal.h"
void __stdcall ExitProcess(unsigned);
#define CHECK(x) do { if (!(x)) ExitProcess(__LINE__); } while (0)
static BareGpuDriverCaps caps;
void start(void) {
    CHECK(!bare_gpu_voodoo_route(NULL, true));
    caps.backend = BARE_GPU_BACKEND_GEN8_HW;
    caps.can_3d_triangle = true;
    CHECK(!bare_gpu_voodoo_route(&caps, true));
    caps.is_probed = true;
    CHECK(!bare_gpu_voodoo_route(&caps, false));
    CHECK(bare_gpu_voodoo_route(&caps, true));
    caps.hw_ring_armed = true;
    CHECK(bare_gpu_voodoo_route(&caps, false));
    caps.can_3d_triangle = false;
    CHECK(!bare_gpu_voodoo_route(&caps, false));
    caps.hw_ring_armed = false;
    caps.backend = BARE_GPU_BACKEND_CPU_FALLBACK;
    CHECK(!bare_gpu_voodoo_route(&caps, true));
    caps.backend = BARE_GPU_BACKEND_VIRGL;
    CHECK(bare_gpu_voodoo_route(&caps, false));
    CHECK(!bare_gpu_needs_textured_w_workaround(NULL));
    caps.profile.arch = BARE_GPU_INTEL_GEN9;
    CHECK(!bare_gpu_needs_textured_w_workaround(&caps));
    caps.backend = BARE_GPU_BACKEND_INTEL_NATIVE;
    CHECK(bare_gpu_needs_textured_w_workaround(&caps));
    caps.profile.arch = BARE_GPU_INTEL_GEN9_5;
    CHECK(!bare_gpu_needs_textured_w_workaround(&caps));
    caps.backend = BARE_GPU_BACKEND_VIRGL;
    caps.quarantined = true;
    CHECK(!bare_gpu_voodoo_route(&caps, true));
    ExitProcess(0);
}
'''
with tempfile.TemporaryDirectory() as temp:
    directory = Path(temp)
    source = directory / 'voodoo_route.c'
    source.write_text(code)
    for arch, (machine, *flags) in b.ARCHES.items():
        obj = b.compile(source, directory / 'submit.obj', *flags, '-O2', '-ffreestanding',
                        '-nostdlibinc', '-Iefi/libc/include', '-Inative', '-Inative/gpu_universal', '-Iefi/include', '-Ipc', '-Iefi/platform',
                        '-DFENIX86_BUILD=1', '-ffunction-sections', '-fno-builtin')
        exe = directory / 'submit.exe'
        b.run('lld-link.exe', '-machine:' + machine, '-entry:start', '-nodefaultlib',
              '-subsystem:console', '-opt:ref', '-out:' + str(exe), obj, b.SDK / machine / 'kernel32.lib')
        subprocess.run([exe], check=True, timeout=5)
        print(arch, 'PASS: Voodoo2 route eligibility for VirGL, isolated Gen8 and universal rings')
