#include "../video/encoder.h"
#include "avc_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
/* Synthetic pattern only. Write an elementary stream for independent decoding. */
int main(int argc,char **argv)
{
    assert(argc==2 || argc==3);
    FILE *jpeg=argc==3?fopen(argv[2],"wb"):NULL;
    assert(argc==2 || jpeg);
    FILE *f=fopen(argv[1],"wb");
    assert(f);
    struct encoder_params p={1920,1080,5760,V4L2_PIX_FMT_BGR24,82,60};
    if (jpeg) p.fps=120;
    void *j=jpeg?jpeg_rockchip.start(&p):NULL;
    assert(!jpeg || j);
    void *ctx=avc_rockchip.start(&p);
    assert(ctx);
    unsigned char *src=calloc(p.stride,p.height);
    assert(src);
    struct avc_cursor c={0};
    uint64_t first=0;
    for (unsigned i=0;i<125;i++) {
        for (unsigned y=0;y<p.height;y++) {
            unsigned char *row=src+y*p.stride;
            memset(row,25,p.stride);
            memset(row+(i*12)*3,210,300);
        }
        const void *data;
        size_t n;
        if (jpeg && i%3!=1) {
            struct encoded_packet jpg,avc;
            mpp_encode_pair(j,ctx,src,-1,&jpg,&avc);
            assert(jpg.size && avc.size && fwrite(jpg.data,1,jpg.size,jpeg)==jpg.size);
            data=avc.data;
            n=avc.size;
        } else assert(!avc_rockchip.encode(ctx,src,-1,&data,&n));
        assert(!avc_publish(data,n,p.width,p.height,p.fps,1));
        if (!i) {
            void *copy;
            assert(avc_wait(&c,&copy)==n && !memcmp(copy,data,n));
            first=c.sequence;
            free(copy);
        } else if (i==p.fps) {
            void *copy;
            assert(avc_wait(&c,&copy)==n && c.sequence==first+p.fps);
            free(copy);
        }
        assert(fwrite(data,1,n,f)==n);
    }
    assert(!fclose(f));
    avc_reset();
    if (j) { jpeg_rockchip.stop(j); assert(!fclose(jpeg)); }
    avc_rockchip.stop(ctx);
    free(src);
    puts("125 AVC access units, IDR recovery OK");
}
