#include "kvm_encoder.h"
#include "capture.h"
#include "kvm_stats.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jpeglib.h>

struct sw {
    unsigned w,h,stride,fourcc;
    unsigned quality;
    const unsigned char *chroma;
    unsigned chroma_stride;
    struct jpeg_compress_struct enc;
    struct jpeg_error_mgr errors;
    jmp_buf abort_encode;
    unsigned char *jpeg,*row,*pixels;
    unsigned long length;
};


static void jpeg_error(j_common_ptr c)
{
    struct sw *r=c->client_data;
    (*c->err->output_message)(c);
    longjmp(r->abort_encode,1);
}
static void stop(void *ctx)
{
    struct sw *r=ctx;
    if (r->enc.mem) jpeg_destroy_compress(&r->enc);
    free(r->jpeg);
    free(r->row);
    free(r->pixels);
    free(r);
}
static int init_encoder(struct sw *r)
{
    struct jpeg_compress_struct *c=&r->enc;
    c->err=jpeg_std_error(&r->errors);
    c->err->error_exit=jpeg_error;
    c->client_data=r;
    if (setjmp(r->abort_encode)) return -1;
    jpeg_create_compress(c);
    c->image_width=r->w;
    c->image_height=r->h;
    c->input_components=3;
    c->in_color_space=JCS_RGB;
#ifdef JCS_EXTENSIONS
    if (r->fourcc==KVM_BGR24) c->in_color_space=JCS_EXT_BGR;
#endif
    jpeg_set_defaults(c);
    jpeg_set_quality(c,(int)r->quality,TRUE);
    return 0;
}

static unsigned char clamp(int x) { return x<0?0:x>255?255:(unsigned char)x; }
static JSAMPROW scanline(struct sw *r,const unsigned char *src,unsigned y)
{
    const unsigned char *line=src+(size_t)y*r->stride;
    if (r->fourcc==KVM_RGB24) return (JSAMPROW)line;
    if (r->fourcc==KVM_BGR24) {
#ifdef JCS_EXTENSIONS
        return (JSAMPROW)line;
#else
        for (unsigned x=0;x<3*r->w;x+=3) {
            r->row[x]=line[x+2]; r->row[x+1]=line[x+1]; r->row[x+2]=line[x];
        }
        return r->row;
#endif
    }
    /* Contiguous NV12/16/24, limited-range BT.709. */
    int full=r->fourcc==KVM_NV24;
    unsigned cy=r->fourcc==KVM_NV12?y/2:y;
    const unsigned char *uv=r->chroma?r->chroma+(size_t)cy*r->chroma_stride:
        src+(size_t)r->stride*(r->h+cy*(full?2:1));
    for (unsigned x=0;x<r->w;x++) {
        unsigned i=full?2*x:(x&~1u);
        int l=298*(line[x]-16)+128, u=uv[i]-128,v=uv[i+1]-128;
        r->row[3*x]=clamp((l+459*v)>>8);
        r->row[3*x+1]=clamp((l-55*u-136*v)>>8);
        r->row[3*x+2]=clamp((l+541*u)>>8);
    }
    return r->row;
}
static int encode(struct sw *r,const void *src)
{
    struct jpeg_compress_struct *c=&r->enc;
    if (setjmp(r->abort_encode)) return -1;
    free(r->jpeg);
    r->jpeg=NULL;
    r->length=0;
    jpeg_mem_dest(c,&r->jpeg,&r->length);
    jpeg_start_compress(c,TRUE);
    while (c->next_scanline<c->image_height) {
        JSAMPROW row=scanline(r,src,c->next_scanline);
        jpeg_write_scanlines(c,&row,1);
    }
    jpeg_finish_compress(c);
    return 1;
}

static void *start(const struct encoder_params *p)
{
    if (p->format!=KVM_RGB24 && p->format!=KVM_BGR24 &&
        p->format!=KVM_NV12 && p->format!=KVM_NV16 && p->format!=KVM_NV24) return NULL;
    struct sw *r=calloc(1,sizeof *r);
    if (!r) return NULL;
    r->w=p->width;
    r->h=p->height;
    r->stride=p->stride;
    r->fourcc=p->format;
    r->quality=p->quality;
    r->row=malloc(r->w*3);
    if (r->fourcc==KVM_BGR24 || r->fourcc==KVM_RGB24)
        r->pixels=malloc((size_t)r->stride*r->h);
    if (!r->row || init_encoder(r)<0) { stop(r); return NULL; }
    return r;
}
static int compress_frame(void *ctx,const void *src,int dma_fd,const void **jpeg,size_t *size)
{
    struct sw *r=ctx;
    int64_t begin=kvm_us();
    (void)dma_fd;
    if (r->pixels) {
        memcpy(r->pixels,src,(size_t)r->stride*r->h);
        src=r->pixels;
    }
    if (encode(r,src)<0) return -1;
    *jpeg=r->jpeg;
    *size=r->length;
    stats_record(SW_JPEG,r->length,kvm_us()-begin,0);
    return 0;
}
static int compress_planes(void *ctx,const struct video_frame *f,struct encoded_packet *out)
{
    struct sw *r=ctx;
    if (!f->plane[0].data || (f->layout.planes==2 && !f->plane[1].data)) return -1;
    r->chroma=f->layout.planes==2?f->plane[1].data:NULL;
    r->chroma_stride=f->layout.stride[1];
    int rc=compress_frame(ctx,f->plane[0].data,-1,&out->data,&out->size);
    r->chroma=NULL;
    return rc;
}
const struct video_encoder jpeg_software={
    .name="libjpeg",.start=start,.encode=compress_frame,.stop=stop,.encode_frame=compress_planes
};
