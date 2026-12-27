#define _POSIX_C_SOURCE 200809L
#include "kvm_stats.h"
#include <pthread.h>
#include <time.h>
#include <string.h>

/* Ten complete 100 ms buckets. Readers never consume or reset counters. */
#define N 11
struct bucket { int64_t tick; uint64_t frames,bytes,us,convert; };
static struct bucket window[METRIC_COUNT][N];
static struct kvm_stats current;
static pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
int64_t kvm_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (int64_t)t.tv_sec*1000000+t.tv_nsec/1000;
}
void stats_record(enum kvm_metric m,size_t bytes,int64_t us,int64_t convert)
{
    if ((unsigned)m>=METRIC_COUNT) return;
    pthread_mutex_lock(&mutex);
    int64_t tick=kvm_us()/100000;
    struct bucket *b=&window[m][tick%N];
    if (b->tick!=tick) *b=(struct bucket){.tick=tick};
    b->frames++;
    b->bytes+=bytes;
    b->us+=us;
    b->convert+=convert;
    pthread_mutex_unlock(&mutex);
}
void stats_viewer(int avc,int diff)
{
    pthread_mutex_lock(&mutex);
    current.viewers+=diff;
    if (avc) current.avc_viewers+=diff;
    pthread_mutex_unlock(&mutex);
}
void stats_switch(void)
{
    pthread_mutex_lock(&mutex);
    current.switches++;
    pthread_mutex_unlock(&mutex);
}
void stats_snapshot(struct kvm_stats *out)
{
    pthread_mutex_lock(&mutex);
    *out=current;
    int64_t tick=kvm_us()/100000;
    for (unsigned i=0;i<METRIC_COUNT;i++) {
        double count=0,bytes=0,us=0,convert=0;
        for (unsigned k=0;k<N;k++) {
            const struct bucket *b=&window[i][k];
            int64_t age=tick-b->tick;
            if (age<1 || age>=N) continue;
            count+=b->frames; bytes+=b->bytes; us+=b->us; convert+=b->convert;
        }
        if (count) out->rate[i]=(struct metric_rate){
            count,bytes*8/1000000,us/count/1000,convert/count/1000};
    }
    pthread_mutex_unlock(&mutex);
}
