# SPDX-License-Identifier: GPL-3.0-or-later
"""Simulate firmware GPE ownership, including events above 31, without I/O."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'native/laptop/acpi_ec_namespace.c').read_text()
events = (root / 'native/laptop/events.c').read_text()
code = r'''
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum { ACPI_GPE_BYTES=16, UACPI_STATUS_OK=0, BUTTON=256, EVENT_BUTTON=4 };
typedef uint64_t uacpi_u64;
static unsigned controller_count=4, ec_event[4], ec_nodes[]={0,1,2,3};
static uint64_t ids[]={110,31,32,127};
static int uacpi_eval_integer(unsigned i,const char *s,void *args,uint64_t *v){
    assert(!strcmp(s,"_GPE")); *v=ids[i]; return 0;
}
''' + source[source.index('void bare_laptop_ec_events('):source.index('bool bare_laptop_ec_dispatch(')] + r'''
static unsigned width=16, gpe_port=0x1880, status_port=0x1800, changes;
static uint8_t ports[32],ec_mask[16],edge_mask[16],enabled[16];
static struct {unsigned gpes,last_gpe;} counters;
static unsigned calls;
static uint16_t in16(unsigned p){return 0;}
static void out16(unsigned p,unsigned v){assert(false);}
static uint8_t in8(unsigned p){assert(p>=gpe_port && p<gpe_port+32);return ports[p-gpe_port];}
static void out8(unsigned p,uint8_t v){
    unsigned i=p-gpe_port; assert(i<32);
    if(i<16) ports[i]&=~v; else ports[i]=v;
}
static bool bare_laptop_ec_dispatch(unsigned gpe){
    assert(gpe==110 && ports[29]==0 && !(ports[13]&64));
    return ++calls==1;
}
static void method(char *s,bool edge,unsigned n){assert(false);}
static int uacpi_eval(void *a,char *s,void *b,void *c){assert(false);return 1;}
static void bare_serial(const char *s){}
''' + events[events.index('static void enable_bank('):events.index('/* PM1 sleep')] + events[
    events.index('static void dispatch('):events.index('unsigned bare_events_take(')] + r'''
int main(void){
    bare_laptop_ec_events(ec_mask,16);
    assert(ec_mask[13]==64 && ec_mask[3]==128 && ec_mask[4]==1 && ec_mask[15]==128);
    ids[3]=110; bare_laptop_ec_events(ec_mask,16); assert(!ec_mask[13]);
    ids[3]=128; bare_laptop_ec_events(ec_mask,16); assert(!ec_mask[15]);
    enabled[13]=64; ports[13]=65;
    dispatch(); assert(calls==1 && ports[13]==1 && ports[29]==64);
    dispatch(); assert(calls==1);
    ports[13]|=64; dispatch(); assert(calls==2 && !ports[29] && !enabled[13]);
    bare_laptop_ec_events(ec_mask,4); assert(ec_mask[3]==128 && ec_event[0]==UINT32_MAX);
    puts("GPE 31/32/110/127, duplicate, bounds, edge clear and failure masking PASS");
}
'''
with tempfile.TemporaryDirectory() as test:
    src = Path(test) / 'events.c'
    exe = Path(test) / 'events.exe'
    src.write_text(code)
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-O2', str(src), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
