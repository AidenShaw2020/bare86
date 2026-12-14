# SPDX-License-Identifier: GPL-3.0-or-later
"""Hosted tests for Gen8 batch submission with a simulated GPU."""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/parity'))
import host_build as b

SOURCE = r'''
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "render_gen8.c"
void __stdcall ExitProcess(unsigned);
#define CHECK(x) do { if (!(x)) ExitProcess(__LINE__); } while (0)
int _fltused;
static uint8_t lfb[1024 * 1024], stage[STAGE_LARGE], tex[STAGE_SMALL];
static WgpuTextureTriangleCommand jobs[WGPU_TEXTURE_BATCH_LARGE_MAX];
static unsigned uploads, draws, commits, expected;
static bool fail;
void bare_serial(const char *s) { (void)s; }
bool gpu3d_probe(void) { return true; }
bool gpu3d_open(void) { return true; }
static unsigned cached_uploads;
static bool flat_pair;
static uint8_t snap[STAGE_SMALL], sampled[STAGE_SMALL];
static bool allocated;
void *malloc(size_t n) {
    if (allocated || n!=16384) return NULL;
    allocated=true;
    return snap;
}
void free(void *p) { CHECK(!p); }
void *gpu3d_alloc(uint32_t pages, uint32_t *gpu) {
    CHECK(pages==4);
    *gpu=3;
    return sampled;
}
void gpu3d_flush_cpu(const void *p, uint32_t size) {
    if(p==sampled) { CHECK(size==4096); cached_uploads++; }
    else if(p==tex) { CHECK(size==64 || size==256 || size==4096 || size==2048); if(size==256) uploads++; }
    else CHECK(p==stage && size<=sizeof(stage));
}
void *memcpy(void *dst,const void *src,size_t n) {
    for(size_t i=0;i<n;++i)((uint8_t*)dst)[i]=((const uint8_t*)src)[i];
    return dst;
}
void *memset(void *dst,int value,size_t n) {
    for(size_t i=0;i<n;++i)((uint8_t*)dst)[i]=(uint8_t)value;
    return dst;
}
int memcmp(const void *p,const void *q,size_t n) {
    for(size_t i=0;i<n;++i)if(((const uint8_t*)p)[i]!=((const uint8_t*)q)[i])return 1;
    return 0;
}
bool gpu3d_draw(const G3dTarget *t, const G3dVertex *v, unsigned count) {
    if (t->width==2 && t->texture_format) {
        CHECK(count==3 && t->texture==2 && t->color==1 && t->color_bgra8888);
        /* Simulate a bad 1555 device so that format falls back to expansion. */
        if (t->texture_format==G3D_TEX_ARGB4444) {
            CHECK(*(uint16_t*)tex==(t->bilinear?0x7f35:0x135f));
            *(uint32_t*)stage=t->bilinear?0x77ff3355u:0x113355ffu;
        }
        return true;
    }
    if (t->source_over && t->width==4) {
        CHECK(count==3 && !t->color_bgra8888 && t->pitch==64);
        CHECK(*(uint32_t*)tex==0x80ffffffu && t->alpha_compare==G3D_DEPTH_GREATER);
        if(t->alpha_test && t->alpha_ref>=128) return true;
        for(unsigned y=0;y<4;y++) for(unsigned x=0;x<4;x++)
            if(3*(2*x+1)+4*(2*y+1)<24)
                ((uint16_t*)(stage+y*t->pitch))[x]=(16u<<11)|(t->additive?31u:15u);
        return true;
    }
    if (t->additive) {
        CHECK(count==3 && !t->texture && t->source_over && t->alpha_test);
        CHECK(!t->color_bgra8888 && t->width==128 && t->height==12);
        CHECK(t->alpha_ref==10 && t->alpha_compare==G3D_DEPTH_GREATER);
        CHECK(v[0].a==1 && v[1].a==0 && v[2].a==1);
        CHECK(*(uint16_t*)stage==0xf00d);
        *(uint16_t*)stage=0xbabe;
        draws++;
        return !fail;
    }
    if (t->source_over) {
        CHECK(!t->color_bgra8888 && t->width==160 && t->height==12 && count==6);
        CHECK(t->alpha_test && t->alpha_ref==10 && t->alpha_compare==G3D_DEPTH_GREATER);
        CHECK(v[0].a==1 && v[1].a==0 && v[2].a==1 && v[3].x==32);
        CHECK(flat_pair ? !t->texture : t->texture && *(uint32_t*)tex==0x80abcdefu);
        CHECK(*(uint16_t*)stage==0xf00d);
        *(uint16_t*)stage=0xbabe;
        draws++;
        return !fail;
    }
    CHECK(count==expected*3 && t->texture==2 && t->color==1 && t->color_bgra8888);
    CHECK(t->width<=1024 && t->height<=1024 && !t->depth);
    for(unsigned i=0;i<expected;i++) {
        unsigned x=i%8*128, y=i/8*12;
        CHECK(v[3*i].x==(float)x && v[3*i].y==(float)y);
        CHECK(v[3*i+1].x==(float)(x+128) && v[3*i+2].y==(float)(y+12));
        CHECK(x+128<=t->width && y+12<=t->height);
        stage[y*t->pitch+x*4]=(uint8_t)(i+1);
    }
    draws++;
    return !fail;
}
void bare_render_commit_shaded(uint8_t *p,const WgpuTriangleCommand *c,const WgpuTriangleTexture *t,
                               const uint8_t *s,unsigned pitch,bool sampled) {
    CHECK(p==lfb && commits<expected && &jobs[commits].triangle==c && &jobs[commits].texture==t);
    CHECK(s[0]==commits+1 && pitch>=128*4 && !sampled);
    commits++;
}
void start(void) {
    for(unsigned b=2;b<=4;b+=2) {
        uint32_t rgb=b==2?0xa385u:0xf143ee56u;
        for(unsigned n=b;n<=68;n+=b) {
            for(unsigned x=0;x<n;x+=b) memcpy(stage+x,&rgb,b);
            CHECK(filled_row(stage,n,b,rgb));
            for(unsigned x=0;x<n;x++) {
                stage[x]^=1;
                CHECK(!filled_row(stage,n,b,rgb));
                stage[x]^=1;
            }
        }
    }
    enabled=initialized=true;
    color_qualification[1]=GEN8_PASSED;
    color_stage[0]=color_stage[1]=(Gen8Scratch){stage,1,false};
    texture_stage[0]=(Gen8Scratch){tex,2,false};
    for(unsigned i=0;i<24;i++) {
        WgpuTriangleCommand *c=&jobs[i].triangle;
        c->flags=WGPU_TRIANGLE_BLEND_DIFFUSE_ALPHA;
        c->color_pitch=1024;c->width=256;c->height=32;c->pixel_bytes=4;
        c->vertices[1].x=128*WGPU_TRIANGLE_SUBPIXEL;
        c->vertices[2].y=12*WGPU_TRIANGLE_SUBPIXEL;
        jobs[i].texture=(WgpuTriangleTexture){.offset=65536,.pitch=16,.width=4,.height=4,.pixel_bytes=4};
        for(unsigned j=0;j<3;j++) jobs[i].texture.vertices[j].q=1;
    }
    CHECK(!bare_gen8_texture_prefix(lfb,jobs,1));
    CHECK(!bare_gen8_texture_prefix(lfb,jobs,25));
    expected=24;
    CHECK(bare_gen8_texture_prefix(lfb,jobs,24)==24 && uploads==1 && commits==24 && draws==1);
    jobs[2].texture.offset+=16;
    expected=2;commits=0;
    CHECK(bare_gen8_texture_prefix(lfb,jobs,24)==2 && commits==2 && uploads==2);
    jobs[1].triangle.color_offset=65536;
    CHECK(!bare_gen8_texture_prefix(lfb,jobs,2) && draws==2);
    jobs[1].triangle.color_offset=0;
    jobs[1].texture.vertices[0].q=2;
    CHECK(!bare_gen8_texture_prefix(lfb,jobs,2) && draws==2);
    jobs[1].texture.vertices[0].q=1;
    fail=true;commits=0;
    CHECK(!bare_gen8_texture_prefix(lfb,jobs,2) && draws==3 && !enabled && !commits);
    enabled=true;fail=false;draws=uploads=0;
    color_qualification[0]=GEN8_PASSED;
    for(unsigned i=0;i<2;++i){
        WgpuTriangleCommand *c=&jobs[i].triangle;
        c->flags=WGPU_TRIANGLE_GOURAUD|WGPU_TRIANGLE_BLEND_DIFFUSE_ALPHA|WGPU_TRIANGLE_ALPHA_TEST|
            (WGPU_DEPTH_GREATER<<WGPU_TRIANGLE_ALPHA_COMPARE_SHIFT)|(10u<<WGPU_TRIANGLE_ALPHA_REF_SHIFT);
        c->pixel_bytes=2;
        c->color=c->color2=0xff000000u;
        for(unsigned j=0;j<3;++j) c->vertices[j].x+=(4+i*32)*WGPU_TRIANGLE_SUBPIXEL;
        jobs[i].texture.flags=WGPU_TEXTURE_BLEND_ALPHA;
    }
    *(uint32_t*)(lfb+65536)=0x80abcdefu;
    *(uint16_t*)(lfb+8)=0xf00d;
    CHECK(bare_gen8_texture_prefix(lfb,jobs,2)==2 && draws==1 && uploads==1 && !commits);
    CHECK(*(uint16_t*)(lfb+8)==0xbabe && !lfb[7] && !lfb[328]);
    *(uint16_t*)(lfb+8)=0xf00d;
    WgpuTextureTriangleCommand pair[2]={jobs[0],jobs[1]};
    pair[0].texture=pair[1].texture=(WgpuTriangleTexture){0};
    flat_pair=true;
    pair[1].triangle.color_offset=16;
    CHECK(!bare_gen8_texture_prefix(lfb,pair,2) && draws==1);
    pair[1].triangle.color_offset=0;
    CHECK(bare_gen8_texture_prefix(lfb,pair,2)==2 && draws==2 && uploads==1 && !commits);
    CHECK(*(uint16_t*)(lfb+8)==0xbabe && !lfb[7] && !lfb[328]);
    flat_pair=false;
    *(uint16_t*)(lfb+8)=0xf00d;
    WgpuTriangleCommand one=jobs[0].triangle;
    one.flags=(one.flags&~WGPU_TRIANGLE_BLEND_DIFFUSE_ALPHA)|WGPU_TRIANGLE_BLEND_ADDITIVE;
    CHECK(bare_gen8_triangle(lfb,&one,NULL) && draws==3 && !commits);
    CHECK(*(uint16_t*)(lfb+8)==0xbabe);
    *(uint16_t*)(lfb+8)=0xf00d;
    G3dTarget dst={.source_over=true};
    WgpuTriangleTexture t={.offset=65536,.pitch=132,.width=32,.height=32,.pixel_bytes=4,
                           .flags=WGPU_TEXTURE_BLEND_ALPHA};
    CHECK(stage_texture(lfb,&t,&dst) && dst.texture==3 && cached_uploads==1);
    CHECK(*(uint32_t*)sampled==0x80abcdefu);
    lfb[65536+128]=1;
    t.flags|=WGPU_TEXTURE_FILTER_LINEAR;
    CHECK(stage_texture(lfb,&t,&dst) && cached_uploads==1 && dst.bilinear);
    lfb[65536+31*132+127]=17;
    CHECK(stage_texture(lfb,&t,&dst) && cached_uploads==2 && sampled[4095]==17);
    t.offset+=16384;
    CHECK(stage_texture(lfb,&t,&dst) && dst.texture==2 && cached_uploads==2);
    t.offset-=16384;
    CHECK(stage_texture(lfb,&t,&dst) && dst.texture==3 && cached_uploads==2);
    dst.source_over=false;
    CHECK(stage_texture(lfb,&t,&dst) && dst.texture==2 && tex[3]==255);
    dst.source_over=true;
    t.pixel_bytes=2;
    t.flags=WGPU_TEXTURE_ARGB4444|WGPU_TEXTURE_BLEND_ALPHA;
    CHECK(stage_texture(lfb,&t,&dst) && dst.texture_format==G3D_TEX_ARGB4444);
    CHECK(dst.tex_pitch==64 && *(uint16_t*)tex==0xcdef);
    t.flags=WGPU_TEXTURE_ARGB1555|WGPU_TEXTURE_BLEND_ALPHA;
    CHECK(stage_texture(lfb,&t,&dst) && dst.texture_format==G3D_TEX_BGRA8888);
    CHECK(dst.tex_pitch==128 && *(uint32_t*)tex==bare_render_texel(lfb+t.offset,&t,0));
    fail=true;
    CHECK(!bare_gen8_texture_prefix(lfb,jobs,2) && draws==4 && !enabled && !commits);
    CHECK(*(uint16_t*)(lfb+8)==0xf00d);
    ExitProcess(0);
}
'''

with tempfile.TemporaryDirectory() as temp:
    directory = Path(temp)
    source = directory / 'gen8_batch_test.c'
    source.write_text(SOURCE)
    for arch, (machine, *flags) in b.ARCHES.items():
        obj = b.compile(source, directory / f'gen8_batch-{arch}.obj', *flags, '-O2', '-ffreestanding',
                        '-nostdlibinc', '-Iefi/libc/include', '-Inative', '-Ipc', '-Iefi/platform', '-DBARE86_BUILD=1', '-ffunction-sections', '-fno-builtin')
        exe = directory / f'gen8_batch-{arch}.exe'
        b.run('lld-link.exe', '-machine:' + machine, '-entry:start', '-nodefaultlib',
              '-subsystem:console', '-opt:ref', '-out:' + str(exe), obj, b.SDK / machine / 'kernel32.lib')
        subprocess.run([exe], check=True, timeout=5)
        print(arch, 'PASS: one upload per batch, ordering, RGB565 source-over, alpha test, packed formats, texture reuse and invalidation, boundaries and failure handling')
