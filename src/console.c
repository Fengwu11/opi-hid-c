#define _POSIX_C_SOURCE 200809L
#include "console.h"
#include <errno.h>
#include <pthread.h>
#include <time.h>

static kvm_hid *hid;
static pthread_mutex_t control=PTHREAD_MUTEX_INITIALIZER;
static struct viewer *owner;
static int allow_keyboard=1,allow_mouse=1;
static int pointer_x,pointer_y,pressed;
static int64_t last_input;

static uint64_t owner_generation;
void console_init(kvm_hid *device) { hid=device; }
int console_readonly(void)
{
    pthread_mutex_lock(&control);
    int ro=!hid || (!allow_keyboard && !allow_mouse);
    pthread_mutex_unlock(&control);
    return ro;
}
static void wait_ms(long ms) { nanosleep(&(struct timespec){0,ms*1000000},NULL); }

static void release(void)
{
    if (owner) {
        kvm_keyboard(hid,0,NULL,0);
        if (pressed) kvm_absolute(hid,0,pointer_x,pointer_y,0);
    }
    pressed=0;
    owner=NULL;
}

void console_devices(int keyboard,int mouse)
{
    pthread_mutex_lock(&control);
    if (allow_keyboard!=keyboard || allow_mouse!=mouse) release();
    allow_keyboard=keyboard;
    allow_mouse=mouse;
    pthread_mutex_unlock(&control);
}

void console_disconnect(struct viewer *v)
{
    pthread_mutex_lock(&control);
    if (v==owner) release();
    pthread_mutex_unlock(&control);
}
void console_tick(void)
{
    pthread_mutex_lock(&control);
    if (owner && (clock_ms()-last_input>2000 || owner_generation!=capture_generation()))
        release();
    pthread_mutex_unlock(&control);
}

static int tap(uint8_t mods,uint8_t usage)
{
    int rc=kvm_keyboard(hid,mods,usage?&usage:NULL,usage?1:0);
    if (!rc) wait_ms(24);
    int up=kvm_keyboard(hid,0,NULL,0);
    wait_ms(16);
    return rc ? rc : up;
}

/* Release buttons at the last coordinate. A zero-filled absolute report
 * would otherwise teleport the cursor to the corner on every blur. */
static int event(int op,const uint8_t *p,size_t n)
{
    if (op) {
        if (n==KVM_ABS_BYTES) {
            int x=p[1]|(p[2]<<8), y=p[3]|(p[4]<<8);
            int rc=kvm_absolute(hid,p[0],x,y,(int8_t)p[5]);
            if (!rc) {pointer_x=x; pointer_y=y; pressed=p[0];}
            return rc;
        }
        if (n==8 && !p[1]) {
            while (n>2 && p[n-1]==0) n--;
            return kvm_keyboard(hid,p[0],p+2,n-2);
        }
        return -EINVAL;
    }
    if (n==1 && *p=='W') return tap(KVM_LSHIFT,0);
    if (n==1 && *p=='E') return tap(0,40);
    if (n==1 && *p=='B') return tap(0,42);
    if (n==1 && *p=='X') return tap(0,41);
    return -EINVAL;
}


const char *console_input(struct viewer *v,int binary,const uint8_t *data,size_t n)
{
    if (!v || !data || !n || n>8) return "error";
    const char *msg=NULL;
    pthread_mutex_lock(&control);
    uint64_t current=capture_generation();
    if (owner && current!=owner_generation) release();
    if (!binary && n==1 && *data=='R') {
        if (owner==v) release();
    } else if (!binary && n==1 && *data=='P') {
        if (owner==v && clock_ms()-v->frame<1500) last_input=clock_ms();
    } else if (!hid) {
        msg="readonly";
    } else if ((binary && n==KVM_ABS_BYTES)?!allow_mouse:!allow_keyboard) {
        msg="disabled";
    } else if (owner && owner!=v) {
        msg="busy";
    } else if (!current || current!=v->video.generation || !v->frame || clock_ms()-v->frame>1800) {
        msg="stale";
    } else {
        owner=v;
        owner_generation=current;
        int rc=event(binary,(uint8_t *)data,n);
        last_input=clock_ms();
        if (rc) { release(); msg="error"; }
        else if (!binary) msg="ok";
    }
    pthread_mutex_unlock(&control);
    return msg;
}
