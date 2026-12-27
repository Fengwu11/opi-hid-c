#define _POSIX_C_SOURCE 200809L
#include "avc_stream.h"
#include "capture.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>

/* Inter-frame codecs cannot use the MJPEG latest-frame mailbox. */
#define DEPTH 16
struct unit {
    void *data;
    size_t length;
    int idr;
    struct avc_cursor info;
};
static struct unit queue[DEPTH];
static uint64_t head,epoch=1;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
static atomic_int subscriptions;
void avc_subscribe(int delta) { atomic_fetch_add(&subscriptions,delta); }
int avc_wanted(void) { return atomic_load(&subscriptions)>0; }
void avc_reset(void)
{
    pthread_mutex_lock(&lock);
    for (unsigned i=0;i<DEPTH;i++) free(queue[i].data);
    memset(queue,0,sizeof queue);
    head=0;
    epoch++;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}
int avc_publish(const void *data,size_t n,unsigned w,unsigned h,unsigned fps,uint64_t gen)
{
    const unsigned char *p=data;
    if (!p || !n || n>MAX_JPEG || !w || !h || !fps) return -1;
    int flags=0;
    for (size_t i=2;i+1<n;i++) {
        if (p[i]!=1 || p[i-1] || p[i-2]) continue;
        switch (p[i+1]&31) {
        case 7: flags|=1; break;
        case 8: flags|=2; break;
        case 5: flags|=4; break;
        case 1: flags|=8; break;
        }
    }
    if (!(flags&12) || ((flags&4) && (flags&7)!=7)) return -1;
    if (!gen) return 0;
    void *copy=malloc(n);
    if (!copy) return -1;
    memcpy(copy,data,n);
    pthread_mutex_lock(&lock);
    struct unit *u=&queue[++head%DEPTH];
    free(u->data);
    *u=(struct unit){copy,n,flags&4,{head,epoch,gen,w,h,fps}};
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
    return 0;
}
size_t avc_wait(struct avc_cursor *c,void **out)
{
    *out=NULL;
    size_t n=0;
    pthread_mutex_lock(&lock);
    struct timespec limit;
    clock_gettime(CLOCK_REALTIME,&limit);
    limit.tv_nsec+=100000000;
    if (limit.tv_nsec>=1000000000) { limit.tv_sec++; limit.tv_nsec-=1000000000; }
    for (;;) {
        uint64_t next=c->sequence+1;
        int sync=c->epoch!=epoch || !c->sequence || head>=next+DEPTH;
        if (sync) next=head;
        if (next && next<=head) {
            const struct unit *u=&queue[next%DEPTH];
            if ((!sync || u->idr) && (*out=malloc(u->length))) {
                memcpy(*out,u->data,u->length);
                *c=u->info;
                n=u->length;
                break;
            }
        }
        if (pthread_cond_timedwait(&changed,&lock,&limit)) break;
    }
    pthread_mutex_unlock(&lock);
    return n;
}
