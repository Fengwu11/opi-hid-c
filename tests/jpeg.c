/* Synthetic BGR bars, no dependence on the live HDMI or USB devices. */
#include "kvm_encoder.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <jpeglib.h>

enum { WIDTH=1920, HEIGHT=1080 };
static void check(const struct video_encoder *codec)
{
    const struct encoder_params params={WIDTH,HEIGHT,WIDTH*3,KVM_BGR24,82,120};
    unsigned char *src=malloc(WIDTH*HEIGHT*3);
    assert(src);
    void *ctx=codec->start(&params);
    assert(ctx);
    for (unsigned k=0;k<3;k++) {
        /* Change every frame to detect stale buffers and swapped channels. */
        for (unsigned y=0;y<HEIGHT;y++)
            for (unsigned x=0;x<WIDTH;x++)
                for (unsigned c=0;c<3;c++)
                    src[3*(y*WIDTH+x)+c]=(2-c==(k+x/(WIDTH/3))%3)?255:0;
        const void *buf=NULL;
        size_t n=0;
        assert(!codec->encode(ctx,src,-1,&buf,&n));
        struct jpeg_decompress_struct d={0};
        struct jpeg_error_mgr err;
        d.err=jpeg_std_error(&err);
        jpeg_create_decompress(&d);
        jpeg_mem_src(&d,buf,n);
        assert(jpeg_read_header(&d,TRUE)==JPEG_HEADER_OK);
        d.out_color_space=JCS_RGB;
        assert(jpeg_start_decompress(&d));
        assert(d.output_width==WIDTH && d.output_height==HEIGHT);
        unsigned char pixels[WIDTH*3];
        JSAMPROW row=pixels;
        while (d.output_scanline<d.output_height) {
            assert(jpeg_read_scanlines(&d,&row,1)==1);
            for (unsigned bar=0;bar<3;bar++) {
                unsigned x=WIDTH/6+bar*(WIDTH/3);
                for (unsigned c=0;c<3;c++) {
                    unsigned value=row[3*x+c];
                    assert(c==(bar+k)%3 ? value>220 : value<35);
                }
            }
        }
        assert(jpeg_finish_decompress(&d));
        jpeg_destroy_decompress(&d);
    }
    codec->stop(ctx);
    free(src);
    printf("%s: 3 BGR to JPEG color checks OK\n",codec->name);
}
int main(void)
{
    if (video_backend.software) check(video_backend.software);
    if (video_backend.jpeg) check(video_backend.jpeg);
    return 0;
}
