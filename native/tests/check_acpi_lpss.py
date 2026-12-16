# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the actual LPSS namespace-load exception with simulated registers."""
from pathlib import Path
import tempfile
import subprocess
import os

root = Path(__file__).resolve().parents[2]


def extract(path, begin, end):
    source = (root / path).read_text()
    start = source.index(begin)
    return source[start:source.index(end, start)]


code = r'''
#include <stdbool.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint64_t uacpi_phys_addr;
typedef size_t uacpi_size;
typedef struct { uint64_t base,size; } BareSpan;
typedef struct { unsigned firmware,rsdp,range_count; struct { BareSpan span; } ranges[1]; } BareBoot;
typedef struct { uint32_t length; uint8_t pad[32]; } Header;
static struct { Header h; unsigned char body[38]; } dsdt;
typedef union { Header *hdr; const void *ptr; } uacpi_table;
static bool ready;
static unsigned refs;
static uint32_t regs[64];
enum { BARE_BIOS=0, BARE_UEFI=1, UACPI_STATUS_OK=0 };
#define UACPI_MAP_FAILED NULL
static bool bare_board_ssp_ready(void){return ready;}
static int uacpi_table_find_by_signature(const char *sig,uacpi_table *t){
    assert(!strcmp(sig,"DSDT")); t->hdr=&dsdt.h; refs++; return 0;
}
static void uacpi_table_unref(uacpi_table *t){assert(t->hdr==&dsdt.h); refs--;}
''' + extract('native/laptop/acpi_platform.c', 'static const BareBoot *platform_boot;',
              'bool bare_laptop_acpi_load(') + extract(
    'native/laptop/acpi_platform.c','void *uacpi_kernel_map(', 'void uacpi_kernel_unmap('
).replace('config = (const volatile uint32_t *)(uintptr_t)address;', 'config = regs;') + r'''
int main(void){
    BareBoot boot={0};
    platform_boot=&boot;
    const unsigned char data[]={
        0x5b,0x80,0x4c,0x50,0x53,0x32,0,0x50,0x31,0x31,0x41,0x0b,0,1,
        0x5b,0x81,0x16,0x4c,0x50,0x53,0x32,0x43,0,0x40,8,0x42,0x52,0x30,0x50,
        0x20,0,0x40,0x38,0x50,0x53,0x41,0x54,0x20
    };
    memcpy(dsdt.body,data,sizeof data);
    dsdt.h.length=sizeof(Header)+sizeof data;
    ready=true;
    assert(!known_lps2_layout(&boot));
    ready=false; boot.firmware=BARE_UEFI;
    assert(!known_lps2_layout(&boot));
    ready=true;
    for(unsigned i=0;i<sizeof data;i++){
        dsdt.body[i]^=1; assert(!known_lps2_layout(&boot)); dsdt.body[i]^=1;
    }
    dsdt.h.length--; assert(!known_lps2_layout(&boot)); dsdt.h.length++;
    unsigned base=0x9151a000;
    assert(!uacpi_kernel_map(base,256));
    loading_lps2=known_lps2_layout(&boot);
    assert(loading_lps2 && !refs);
    assert(!uacpi_kernel_map(base,255) && !uacpi_kernel_map(base,257));
    assert(!uacpi_kernel_map(base+1,256) && !uacpi_kernel_map(base-1,256));
    for(unsigned i=0;i<64;i++)regs[i]=i+1;
    uint32_t *p=uacpi_kernel_map(base,256);
    assert(p && p!=regs);
    for(unsigned i=0;i<64;i++)assert(p[i]==((i==4||i==33)?regs[i]:0));
    p[4]=0; assert(regs[4]==5);
    puts("LPSS layout, board, bounds, snapshot isolation PASS");
}
'''
with tempfile.TemporaryDirectory() as test:
    src = Path(test) / 'test.c'
    exe = Path(test) / 'test.exe'
    src.write_text(code)
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-O2', str(src), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
