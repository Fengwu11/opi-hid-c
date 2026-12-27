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
    lane->ops->stop(lane->ctx);
    lane->ctx=NULL;
    lane->next=0;
#if WITH_H264
    if (lane->ops==video_backend.avc) avc_reset();
#endif
}
static int open_lane(struct encode_lane *lane,const struct video_encoder *ops,
                     struct encoder_params params)
{
    params.fps=lane->fps;
    lane->ops=ops;
    lane->ctx=ops->start(&params);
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
    if (!p->software && video_backend.jpeg &&
        !open_lane(&p->jpeg,video_backend.jpeg,p->input)) return 0;
    if (p->forced) return -1;
    p->software=1;
    return open_lane(&p->jpeg,video_backend.software,p->input);
}
void pipeline_stop(struct encode_pipeline *p)
{
    close_lane(&p->avc);
    close_lane(&p->jpeg);
}
static void encode_one(struct encode_lane *lane,const void *src,int fd,
                       struct encoded_packet *out)
{
    if (lane->ops->encode(lane->ctx,src,fd,&out->data,&out->size)<0) out->size=0;
}

/* Both outputs borrow the same input only until this call returns. */
static void encode_selected(struct encode_lane *j,struct encode_lane *a,
                            const void *src,int fd,
                            struct encoded_packet *jpg,struct encoded_packet *avc)
{
    if (a && j && video_backend.pair && j->ops==video_backend.jpeg) {
        video_backend.pair(j->ctx,a->ctx,src,fd,jpg,avc);
        return;
    }
    if (a) encode_one(a,src,fd,avc);
    if (j) encode_one(j,src,fd,jpg);
}

int pipeline_process(struct encode_pipeline *p,const void *src,int fd,
                     const void **jpeg,size_t *size)
{
    int64_t now=kvm_us();
    struct encode_lane *j=&p->jpeg;
    int want_jpeg=capture_jpeg_wanted();
    if (!want_jpeg) close_lane(j);
    int send_jpeg=want_jpeg && due(j,now);
    if (send_jpeg && !j->ctx && jpeg_open(p)) return -1;
    struct encoded_packet jpg={0};
#if WITH_H264
    struct encode_lane *a=&p->avc;
    int want_avc=avc_wanted();
    if (!want_avc) close_lane(a);
    uint64_t gen=want_avc?capture_generation_for(p->source):0;
    int send_avc=gen && due(a,now);
    struct encoded_packet avc={0};
    if (send_avc && !a->ctx && open_lane(a,video_backend.avc,p->input)) {
        a->retry=now+3000000;
        send_avc=0;
    }
    encode_selected(send_jpeg?j:NULL,send_avc?a:NULL,src,fd,&jpg,&avc);
    if (send_avc && (!avc.size || avc_publish(avc.data,avc.size,p->input.width,
                                              p->input.height,a->fps,gen)<0)) {
        fprintf(stderr,"AVC failed, retrying independently\n");
        close_lane(a);
        a->retry=now+3000000;
    }
#else
    if (send_jpeg) encode_selected(j,NULL,src,fd,&jpg,NULL);
#endif
    if (!send_jpeg) return CAPTURE_ALIVE;
    if (!jpg.size) {
        if (p->forced || j->ops==video_backend.software) return -1;
        close_lane(j);
        p->software=1;
        if (jpeg_open(p) || j->ops->encode(j->ctx,src,-1,&jpg.data,&jpg.size)<0) return -1;
    }
    *jpeg=jpg.data;
    *size=jpg.size;
    return 1;
}
