#define _POSIX_C_SOURCE 200809L
#include "capture.h"
#include "kvm_stats.h"
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LIMIT 8
#define STALE_MS 1200
struct slot {
    pthread_t thread;
    struct video_input input;
    size_t rank;
};
static struct slot slots[LIMIT];
static size_t running;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t updated=PTHREAD_COND_INITIALIZER;
static atomic_bool done,demand_mode;
static atomic_int jpeg_clients;
static atomic_int_fast64_t pull_until;
void capture_on_demand(int enabled) { demand_mode=enabled!=0; }
void capture_jpeg_subscribe(int delta) { atomic_fetch_add(&jpeg_clients,delta); }
int capture_jpeg_wanted(void)
{
    return !demand_mode || jpeg_clients>0 || clock_ms()<pull_until;
}
static struct slot *active;
static unsigned char latest[MAX_JPEG];
static size_t length;
static uint64_t seq,generation;
static int64_t stamp;

int64_t clock_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (int64_t)t.tv_sec*1000 + t.tv_nsec/1000000;
}

/* All selection and frame metadata change under the same lock. */
static void select_source(struct slot *s)
{
    if (active==s) return;
    active=s;
    generation++;
    stats_switch();
    length=0;
    fprintf(stderr,"video: %s\n",s ? s->input.ops->name : "waiting");
}
static void expire(void)
{
    if (active && clock_ms()-stamp>=STALE_MS) select_source(NULL);
}
const struct video_source *capture_active(void)
{
    pthread_mutex_lock(&lock);
    expire();
    const struct video_source *name=active?active->input.ops:NULL;
    pthread_mutex_unlock(&lock);
    return name;
}
const char *capture_source_name(void)
{
    const struct video_source *ops=capture_active();
    return ops?ops->name:NULL;
}
uint64_t capture_generation(void) { return capture_generation_for(NULL); }
uint64_t capture_generation_for(const struct video_source *ops)
{
    pthread_mutex_lock(&lock);
    expire();
    uint64_t g=active && (!ops || active->input.ops==ops) ? generation : 0;
    pthread_mutex_unlock(&lock);
    return g;
}
size_t capture_copy(void **jpeg,struct video_cursor *cursor)
{
    return capture_wait(jpeg,cursor,0);
}
size_t capture_wait(void **jpeg,struct video_cursor *cursor,unsigned timeout_ms)
{
    /* Keep the pull API and legacy /console working without subscriptions. */
    if (demand_mode && !jpeg_clients) pull_until=clock_ms()+timeout_ms+250;
    *jpeg=NULL;
    size_t n=0;
    pthread_mutex_lock(&lock);
    if (timeout_ms && (!length || cursor->sequence==seq)) {
        struct timespec deadline;
        clock_gettime(CLOCK_REALTIME,&deadline);
        deadline.tv_sec+=timeout_ms/1000;
        deadline.tv_nsec+=(timeout_ms%1000)*1000000L;
        if (deadline.tv_nsec>=1000000000L) {
            deadline.tv_nsec-=1000000000L;
            deadline.tv_sec++;
        }
        while (!done && (!length || cursor->sequence==seq))
            if (pthread_cond_timedwait(&updated,&lock,&deadline)) break;
    }
    expire();
    if (length && cursor->sequence!=seq && (*jpeg=malloc(length))) {
        memcpy(*jpeg,latest,length);
        n=length;
        *cursor=(struct video_cursor){seq,generation,active->input.ops->name};
    }
    pthread_mutex_unlock(&lock);
    return n;
}
static int eligible(struct slot *s)
{
    return !active || s->rank<=active->rank;
}
static void publish(struct slot *s,const void *buf,size_t len)
{
    pthread_mutex_lock(&lock);
    if (eligible(s)) {
        select_source(s);
        stamp=clock_ms();
        if (len) {
            memcpy(latest,buf,len);
            length=len;
            seq++;
            stats_record(PUBLISHED,len,0,0);
            pthread_cond_broadcast(&updated);
        } else if (!capture_jpeg_wanted()) length=0;
    }
    pthread_mutex_unlock(&lock);
}
static void *worker(void *arg)
{
    struct slot *s=arg;
    const struct video_source *ops=s->input.ops;
    void *ctx=NULL;
    /* Give the primary a short head start without blocking fallback if
     * its open() or first read() stalls. */
    int64_t last=0,retry=clock_ms()+150*(int64_t)s->rank;
    while (!done) {
        pthread_mutex_lock(&lock);
        expire();
        int run=eligible(s);
        pthread_mutex_unlock(&lock);
        if (!run || clock_ms()<retry) {
            if (ctx) { ops->close(ctx); ctx=NULL; }
            nanosleep(&(struct timespec){0,50000000},NULL);
            continue;
        }
        if (!ctx) {
            ctx=ops->open(s->input.path);
            if (!ctx) { retry=clock_ms()+2000; continue; }
            last=clock_ms();
        }
        const void *buf=NULL;
        size_t n=0;
        int rc=ops->read(ctx,&buf,&n);
        const unsigned char *p=buf;
        if (rc==CAPTURE_ALIVE) {
            publish(s,NULL,0);
            last=clock_ms();
        } else if (rc>0 && p && n>=4 && n<=MAX_JPEG && p[0]==0xff && p[1]==0xd8) {
            publish(s,buf,n);
            last=clock_ms();
        } else if (rc<0 || clock_ms()-last>=STALE_MS) {
            pthread_mutex_lock(&lock);
            if (active==s) select_source(NULL);
            pthread_mutex_unlock(&lock);
            ops->close(ctx);
            ctx=NULL;
            retry=clock_ms()+2000;
        }
    }
    if (ctx) ops->close(ctx);
    return NULL;
}
int capture_start(const struct video_input *inputs,size_t count)
{
    if (!inputs || !count || count>LIMIT) return EINVAL;
    if (running) return EBUSY;
    done=0;
    for (size_t i=0;i<count;i++) {
        struct slot *s=&slots[i];
        s->input=inputs[i];
        s->rank=i;
        const struct video_source *ops=s->input.ops;
        if (!ops || !ops->name || !ops->open || !ops->read || !ops->close) {
            capture_stop();
            return EINVAL;
        }
        int rc=pthread_create(&s->thread,NULL,worker,s);
        if (rc) { capture_stop(); return rc; }
        running++;
    }
    return 0;
}
void capture_stop(void)
{
    done=1;
    pthread_mutex_lock(&lock);
    pthread_cond_broadcast(&updated);
    pthread_mutex_unlock(&lock);
    while (running) pthread_join(slots[--running].thread,NULL);
    pthread_mutex_lock(&lock);
    select_source(NULL);
    pthread_mutex_unlock(&lock);
}
