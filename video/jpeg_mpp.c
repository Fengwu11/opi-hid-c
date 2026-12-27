#define _POSIX_C_SOURCE 200809L
#include "kvm_encoder.h"
#include "capture.h"
#include "kvm_stats.h"
#include "kvm_config.h"
#include <rga/im2d.h>
#include <stdio.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <rk_mpi.h>
#include <rk_venc_cfg.h>
#include <rk_venc_rc.h>
#include <mpp_buffer.h>
#include <mpp_frame.h>
#include <mpp_packet.h>

#define CHECK(x) do { \
    int rc=(x); \
    if (rc) { fprintf(stderr,#x " failed: %d\n",rc); goto fail; } \
} while (0)

struct hw;
#if WITH_H264
/* One persistent worker per AVC encoder, created only for simultaneous
 * output. The producer waits for both consumers before reusing NV12. */
struct pair_worker {
    pthread_t thread;
    pthread_mutex_t mutex;
    pthread_cond_t wake;
    int stop,pending;
    struct hw *encoder;
    struct encoded_packet *out;
    int64_t conversion;
};
static void worker_stop(struct pair_worker *w);
#endif
struct hw {
#if WITH_H264
    struct pair_worker *worker;
#endif
    MppBuffer nv12,staging;
    unsigned w,h,stride;
    int format,avc;
    MppCtx ctx;
    MppApi *api;
    MppFrame frame;
    MppPacket packet;
    MppEncCfg cfg;
};
static int init(struct hw *e,unsigned w,unsigned h,unsigned stride,unsigned quality,unsigned fps,MppFrameFormat fmt)
{
    RK_S64 timeout=400;
    CHECK(mpp_create(&e->ctx,&e->api));
    CHECK(e->api->control(e->ctx,MPP_SET_INPUT_TIMEOUT,&timeout));
    CHECK(e->api->control(e->ctx,MPP_SET_OUTPUT_TIMEOUT,&timeout));
    CHECK(mpp_init(e->ctx,MPP_CTX_ENC,e->avc?MPP_VIDEO_CodingAVC:MPP_VIDEO_CodingMJPEG));
    CHECK(mpp_enc_cfg_init(&e->cfg));
    CHECK(e->api->control(e->ctx,MPP_ENC_GET_CFG,e->cfg));
#define SET(k,v) CHECK(mpp_enc_cfg_set_s32(e->cfg,k,v))
    SET("prep:width",w);
    SET("prep:height",h);
    SET("prep:hor_stride",stride);
    SET("prep:ver_stride",h);
    SET("prep:format",fmt);
    SET("rc:mode",e->avc?MPP_ENC_RC_MODE_CBR:MPP_ENC_RC_MODE_FIXQP);
    SET("rc:fps_in_num",fps);
    SET("rc:fps_in_denom",1);
    SET("rc:fps_out_num",fps);
    SET("rc:fps_out_denom",1);
    if (e->avc) {
#if WITH_H264
        const char *s=getenv("KVM_H264_MBPS");
        char *end=NULL;
        long rate=s?strtol(s,&end,10):16;
        if (rate<1 || rate>80 || (end && *end)) rate=16;
        int bps=config_encoder()?(int)config_encoder()->bitrate:(int)rate*1000000;
        SET("rc:bps_target",bps);
        SET("rc:bps_min",bps/16*15);
        SET("rc:bps_max",bps/16*17);
        SET("rc:gop",fps);
        SET("rc:fps_in_flex",0);
        SET("rc:fps_out_flex",0);
        SET("rc:drop_mode",MPP_ENC_RC_DROP_FRM_DISABLED);
        SET("rc:qp_init",-1);
        SET("rc:qp_min",10); SET("rc:qp_max",51);
        SET("rc:qp_min_i",10); SET("rc:qp_max_i",51);
        SET("h264:profile",100);
        unsigned blocks=((w+15)/16)*((h+15)/16);
        unsigned load=blocks*fps;
        int level=(blocks<=8704 && load<=522240 && bps/16*17<=62500000)?42:
                  (blocks<=36864 && load<=983040)?51:
                  (blocks<=36864 && load<=2073600)?52:60;
        SET("h264:level",level);
        SET("h264:cabac_en",1);
        SET("h264:trans8x8",1);
#endif
    } else {
        SET("jpeg:q_factor",quality);
        SET("jpeg:qf_max",99);
        SET("jpeg:qf_min",1);
    }
#undef SET
    CHECK(e->api->control(e->ctx,MPP_ENC_SET_CFG,e->cfg));
#if WITH_H264
    if (e->avc) {
        MppEncHeaderMode mode=MPP_ENC_HEADER_MODE_EACH_IDR;
        CHECK(e->api->control(e->ctx,MPP_ENC_SET_HEADER_MODE,&mode));
    }
#endif
    CHECK(mpp_frame_init(&e->frame));
    mpp_frame_set_width(e->frame,w);
    mpp_frame_set_height(e->frame,h);
    mpp_frame_set_hor_stride(e->frame,stride);
    mpp_frame_set_ver_stride(e->frame,h);
    mpp_frame_set_fmt(e->frame,fmt);
    return 0;
fail:
    return -1;
}
static void stop(void *ctx)
{
    struct hw *e=ctx;
    if (e->packet) mpp_packet_deinit(&e->packet);
#if WITH_H264
    worker_stop(e->worker);
#endif
    if (e->ctx) mpp_destroy(e->ctx);
    if (e->frame) mpp_frame_deinit(&e->frame);
    if (e->cfg) mpp_enc_cfg_deinit(e->cfg);
    if (e->nv12) mpp_buffer_put(e->nv12);
    if (e->staging) mpp_buffer_put(e->staging);
    free(e);
}
static void *start_codec(const struct encoder_params *p,int avc)
{
    if (p->format!=KVM_BGR24 && p->format!=KVM_RGB24) return NULL;
    if (p->stride%3 || p->stride<3*p->width || p->width%16 || p->height%2) return NULL;
    struct hw *e=calloc(1,sizeof *e);
    if (!e) return NULL;
    e->avc=avc;
    e->w=p->width;
    e->h=p->height;
    e->stride=p->stride;
    e->format=p->format==KVM_BGR24 ? RK_FORMAT_BGR_888 : RK_FORMAT_RGB_888;
    size_t aligned_h=(e->h+15u)&~15u;
    if (init(e,e->w,e->h,e->w,p->quality,p->fps,MPP_FMT_YUV420SP) ||
        mpp_buffer_get(NULL,&e->nv12,e->w*aligned_h*3/2)) {
        stop(e);
        return NULL;
    }
    mpp_frame_set_buffer(e->frame,e->nv12);
    return e;
}
/* RGA is synchronous. The V4L2 buffer and the MPP packet stay valid until
    * the caller asks for the next frame. With DMA export the CPU only copies compressed data. */
static int convert(struct hw *e,int fd)
{
    rga_buffer_t x=wrapbuffer_fd_t(fd,e->w,e->h,e->stride/3,e->h,e->format);
    rga_buffer_t y=wrapbuffer_fd_t(mpp_buffer_get_fd(e->nv12),e->w,e->h,e->w,e->h,RK_FORMAT_YCbCr_420_SP);
    return imcvtcolor_t(x,y,x.format,y.format,IM_RGB_TO_YUV_BT601_FULL,1)==IM_STATUS_SUCCESS?0:-1;
}
static int prepare(struct hw *e,const void *src,int dma_fd,int64_t *duration)
{
    int64_t begin=kvm_us();
    if (e->staging || dma_fd<0 || convert(e,dma_fd)<0) {
        size_t n=(size_t)e->stride*e->h;
        if (!e->staging) {
            fprintf(stderr,"RGA: using staging buffer\n");
            CHECK(mpp_buffer_get(NULL,&e->staging,n));
        }
        unsigned char *p=mpp_buffer_get_ptr(e->staging);
        if (!p) return -1;
        CHECK(mpp_buffer_sync_begin(e->staging));
        memcpy(p,src,n);
        CHECK(mpp_buffer_sync_end(e->staging));
        if (convert(e,mpp_buffer_get_fd(e->staging))<0) return -1;
    }
    *duration=kvm_us()-begin;
    stats_record(RGA_FRAME,0,*duration,0);
    return 0;
fail:
    return -1;
}
static int encode_ready(struct hw *e,int64_t conversion,struct encoded_packet *out)
{
    *out=(struct encoded_packet){0};
    int64_t converted=kvm_us();
    if (e->packet) mpp_packet_deinit(&e->packet);
    CHECK(e->api->encode_put_frame(e->ctx,e->frame));
    CHECK(e->api->encode_get_packet(e->ctx,&e->packet));
    if (!e->packet) return -1;
    size_t n=mpp_packet_get_length(e->packet);
    const unsigned char *p=mpp_packet_get_pos(e->packet);
    if (!p || n<4 || n>MAX_JPEG || (!e->avc &&
        (p[0]!=255 || p[1]!=216 || p[n-2]!=255 || p[n-1]!=217))) return -1;
    stats_record(e->avc?HW_AVC:HW_JPEG,n,kvm_us()-converted,conversion);
    *out=(struct encoded_packet){p,n};
    return 0;
fail:
    return -1;
}
static int compress_frame(void *ctx,const void *src,int fd,const void **packet,size_t *size)
{
    struct hw *e=ctx;
    struct encoded_packet out;
    int64_t duration;
    if (prepare(e,src,fd,&duration) || encode_ready(e,duration,&out)) return -1;
    *packet=out.data;
    *size=out.size;
    return 0;
}
#if WITH_H264
static void *parallel_encode(void *ctx)
{
    struct pair_worker *w=ctx;
    pthread_mutex_lock(&w->mutex);
    for (;;) {
        while (!w->pending && !w->stop) pthread_cond_wait(&w->wake,&w->mutex);
        if (w->stop) break;
        pthread_mutex_unlock(&w->mutex);
        encode_ready(w->encoder,w->conversion,w->out);
        pthread_mutex_lock(&w->mutex);
        w->pending=0;
        pthread_cond_signal(&w->wake);
    }
    pthread_mutex_unlock(&w->mutex);
    return NULL;
}
static struct pair_worker *worker_create(struct hw *e)
{
    struct pair_worker *w=calloc(1,sizeof *w);
    if (!w) return NULL;
    w->encoder=e;
    if (pthread_mutex_init(&w->mutex,NULL)) goto fail;
    if (pthread_cond_init(&w->wake,NULL)) goto mutex;
    if (!pthread_create(&w->thread,NULL,parallel_encode,w)) return w;
    pthread_cond_destroy(&w->wake);
mutex:
    pthread_mutex_destroy(&w->mutex);
fail:
    free(w);
    return NULL;
}
static void worker_stop(struct pair_worker *w)
{
    if (!w) return;
    pthread_mutex_lock(&w->mutex);
    w->stop=1;
    pthread_cond_signal(&w->wake);
    pthread_mutex_unlock(&w->mutex);
    pthread_join(w->thread,NULL);
    pthread_cond_destroy(&w->wake);
    pthread_mutex_destroy(&w->mutex);
    free(w);
}
void mpp_encode_pair(void *jpeg,void *avc,const void *src,int fd,
                     struct encoded_packet *jpg,struct encoded_packet *video)
{
    struct hw *j=jpeg,*a=avc;
    int64_t duration;
    *jpg=*video=(struct encoded_packet){0};
    if (j->w!=a->w || j->h!=a->h || prepare(j,src,fd,&duration)) return;
    /* Each encoder owns a different MppFrame, both reference the same
     * read-only DMA buffer for exactly this frame. */
    mpp_frame_set_buffer(a->frame,j->nv12);
    if (!a->worker) a->worker=worker_create(a);
    struct pair_worker *w=a->worker;
    if (w) {
        pthread_mutex_lock(&w->mutex);
        w->out=video;
        w->conversion=duration;
        w->pending=1;
        pthread_cond_signal(&w->wake);
        pthread_mutex_unlock(&w->mutex);
    } else {
        encode_ready(a,duration,video);
    }
    encode_ready(j,duration,jpg);
    if (w) {
        pthread_mutex_lock(&w->mutex);
        while (w->pending) pthread_cond_wait(&w->wake,&w->mutex);
        pthread_mutex_unlock(&w->mutex);
    }
    mpp_frame_set_buffer(a->frame,a->nv12);
}
static void *start_avc(const struct encoder_params *p) { return start_codec(p,1); }
const struct video_encoder avc_rockchip={"MPP H.264",start_avc,compress_frame,stop};
#endif
static void *start(const struct encoder_params *p) { return start_codec(p,0); }
const struct video_encoder jpeg_rockchip={"RGA + MPP",start,compress_frame,stop};
