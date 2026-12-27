#include "pipeline.h"
#include "kvm_stats.h"
#include <stdio.h>
#if WITH_H264
#include "avc_stream.h"
#endif

static void close_lane(struct encode_lane *lane)
{
    if (!lane->ctx) return;
    fprintf(stderr,"Encoder stopped: %s\n",lane->ops->name);
    packet_release(&lane->packet);
    lane->ops->stop(lane->ctx);
    lane->ctx=NULL;
    lane->next=0;
#if WITH_H264
    if (lane->is_avc) avc_reset();
#endif
}
static int open_lane(struct encode_lane *lane,const struct video_encoder *ops,
                     const struct encode_pipeline *p)
{
    if (!ops || (!ops->open && !ops->start) || !ops->stop ||
        (!ops->encode && !ops->encode_frame && !(ops->submit && ops->receive))) return -1;
    struct encoder_params params=p->input;
    params.fps=lane->fps;
    lane->ops=ops;
    lane->ctx=ops->open?ops->open(&params,&p->layout,p->bitrate):ops->start(&params);
    if (!lane->ctx) return -1;
    fprintf(stderr,"Encoder started: %s target=%u\n",ops->name,lane->fps);
    return 0;
}
static int due(struct encode_lane *lane,int64_t now)
{
    if (now<lane->retry) return 0;
    /* At native rate every dequeued frame is eligible, including those
     * delivered in a burst after scheduling jitter. */
    if (lane->unpaced) return 1;
    if (now+2000<lane->next) return 0;
    int64_t interval=1000000/lane->fps;
    if (now-lane->next>=interval) lane->next=now;
    lane->next+=interval;
    return 1;
}
static int jpeg_open(struct encode_pipeline *p)
{
    if (!p->software && p->backend->jpeg &&
        !open_lane(&p->jpeg,p->backend->jpeg,p)) return 0;
    if (p->forced) return -1;
    p->software=1;
    return open_lane(&p->jpeg,p->backend->software,p);
}
void pipeline_stop(struct encode_pipeline *p)
{
    close_lane(&p->avc);
    close_lane(&p->jpeg);
}
/* Packet leases are kept until the next encode or stop. The capture
 * worker copies the previous JPEG before it requests another frame. */
static int encode_one(struct encode_lane *lane,const struct video_frame *frame,
                      struct encoded_packet *out)
{
    const struct video_encoder *ops=lane->ops;
    packet_release(&lane->packet);
    int rc;
    if (ops->submit && ops->receive) {
        if (ops->submit(lane->ctx,frame)) return -1;
        rc=ops->receive(lane->ctx,&lane->packet,100);
        if (rc<=0) return rc;
        *out=lane->packet.bytes;
    } else if (ops->encode_frame) {
        if (ops->encode_frame(lane->ctx,frame,out)) return -1;
    } else {
        const struct frame_plane *plane=frame->plane;
        if (frame->layout.planes!=1 || !plane->data ||
            ops->encode(lane->ctx,plane->data,plane->offset?-1:plane->dma_fd,
                        &out->data,&out->size)<0) return -1;
    }
    return out->data && out->size?1:-1;
}

int pipeline_process_frame(struct encode_pipeline *p,const struct video_frame *frame,
                           const void **jpeg,size_t *size)
{
    int64_t now=kvm_us();
    struct encode_lane *j=&p->jpeg;
    int want_jpeg=capture_jpeg_wanted();
    if (!want_jpeg) close_lane(j);
    int send_jpeg=want_jpeg && due(j,now);
    if (send_jpeg && !j->ctx && jpeg_open(p)) return -1;
    struct encoded_packet jpg={0};
    int jrc=0;
#if WITH_H264
    struct encode_lane *a=&p->avc;
    int want_avc=avc_wanted();
    if (!want_avc) close_lane(a);
    uint64_t gen=want_avc?capture_generation_for(p->source):0;
    int send_avc=gen && due(a,now);
    struct encoded_packet avc={0};
    if (send_avc && !a->ctx && open_lane(a,p->backend->avc,p)) {
        a->retry=now+3000000;
        send_avc=0;
    }
    int arc=0;
    if (send_avc && send_jpeg && j->ops==p->backend->jpeg &&
        (p->backend->pair_frame || (p->backend->pair && frame->layout.planes==1 &&
                                                      frame->plane[0].data))) {
        if (p->backend->pair_frame)
            p->backend->pair_frame(j->ctx,a->ctx,frame,&jpg,&avc);
        else
            p->backend->pair(j->ctx,a->ctx,frame->plane[0].data,
                frame->plane[0].offset?-1:frame->plane[0].dma_fd,&jpg,&avc);
        arc=avc.data && avc.size?1:-1;
        jrc=jpg.data && jpg.size?1:-1;
    } else {
        if (send_avc) arc=encode_one(a,frame,&avc);
        if (send_jpeg) jrc=encode_one(j,frame,&jpg);
    }
    if (arc<0 || (arc>0 && avc_publish(avc.data,avc.size,p->input.width,
                                              p->input.height,a->fps,gen)<0)) {
        fprintf(stderr,"AVC failed, retrying independently\n");
        close_lane(a);
        a->retry=now+3000000;
    }
#else
    if (send_jpeg) jrc=encode_one(j,frame,&jpg);
#endif
    if (!jrc) return CAPTURE_ALIVE;
    if (jrc<0) {
        if (p->forced || j->ops==p->backend->software) return -1;
        close_lane(j);
        p->software=1;
        if (jpeg_open(p) || encode_one(j,frame,&jpg)!=1) return -1;
    }
    *jpeg=jpg.data;
    *size=jpg.size;
    return 1;
}

/* Compatibility entry for previously validated, contiguous input. */
int pipeline_process(struct encode_pipeline *p,const void *src,int fd,
                     const void **jpeg,size_t *size)
{
    if (p->layout.planes!=1) return -1;
    size_t bytes=(size_t)p->input.stride*p->input.height;
    switch (p->input.format) {
    case KVM_NV12: bytes+=bytes/2; break;
    case KVM_NV16: bytes*=2; break;
    case KVM_NV24: bytes*=3; break;
    }
    const struct video_frame frame={
        .layout=p->layout,.plane={{src,bytes,fd,0}},.timestamp_us=kvm_us()
    };
    return pipeline_process_frame(p,&frame,jpeg,size);
}
