#include "kvm_encoder.h"
#include <assert.h>
/* Protocol sentinels for queue tests only, not a decodable bitstream. */
static const unsigned char idr[]={0,0,1,7,0,0,1,8,0,0,1,5};
static const unsigned char jpeg[]={255,216,255,217};
static int j,a;
unsigned packets,returned;
static void *open_jpeg(const struct encoder_params *p)
{
    assert(p->format==KVM_NV12);
    return &j;
}
static int encode(void *ctx,const struct video_frame *f,struct encoded_packet *out)
{
    assert(ctx==&j && f->layout.planes==2 && f->plane[1].size==8);
    *out=(struct encoded_packet){jpeg,sizeof jpeg};
    return 0;
}
static void *open_avc(const struct encoder_params *p,const struct frame_format *l,unsigned bitrate)
{
    assert(l->planes==2 && p->fps<=l->fps && bitrate==16000000);
    return &a;
}
static void release(void *ctx) { assert(ctx==&a); returned++; }
static int submit(void *ctx,const struct video_frame *frame)
{
    assert(ctx==&a && frame->timestamp_us && frame->plane[1].data);
    assert(packets==returned);
    a++;
    return 0;
}
static int receive(void *ctx,struct kvm_packet *out,unsigned timeout)
{
    assert(timeout && ctx==&a);
    if (a==1) return 0;
    packets++;
    *out=(struct kvm_packet){.bytes={idr,sizeof idr},.opaque=ctx,.release=release};
    return 1;
}
static void close_encoder(void *ctx)
{
    if (ctx==&a) assert(packets==returned);
}
static const struct video_encoder jpg_ops={
    .name="memory JPEG",.start=open_jpeg,.encode_frame=encode,.stop=close_encoder
};
static const struct video_encoder avc_ops={
    .name="memory AVC",.open=open_avc,.submit=submit,.receive=receive,.stop=close_encoder
};
const struct encoder_backend video_backend={.software=&jpg_ops,.avc=&avc_ops};
