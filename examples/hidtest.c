#define _POSIX_C_SOURCE 200809L
#include "kvm_linux.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static volatile sig_atomic_t cancelled;
static void cancel(int signum) { (void)signum; cancelled=1; }
static int delay(int ms)
{
    struct timespec ts = {ms/1000, (ms%1000)*1000000L};
    while (!cancelled && nanosleep(&ts,&ts) && errno==EINTR) {}
    return cancelled ? -EINTR : 0;
}
static int number(const char *s, int *out)
{
    char *end;
    long n=strtol(s,&end,10);
    if (*end || end==s || n < -127 || n > 127) return -EINVAL;
    *out=(int)n;
    return 0;
}
static int tap(kvm_hid *h, uint8_t mods, uint8_t key)
{
    if (cancelled) return -EINTR;
    int rc=kvm_keyboard(h,mods,&key,1);
    if (!rc) rc=delay(65);
    int up=kvm_keyboard(h,0,NULL,0);
    return rc ? rc : up ? up : delay(45);
}
static int run(kvm_hid *h, int argc, char **argv)
{
    const char *cmd=argv[1];
    if (!strcmp(cmd,"probe") && argc==2) {
        int rc=tap(h,0,0x73); /* F24 */
        if (!rc) rc=kvm_mouse(h,0,12,0,0);
        if (!rc) rc=delay(150);
        return rc ? rc : kvm_mouse(h,0,-12,0,0);
    }
    if (!strcmp(cmd,"type") && argc<=3) {
        const char *text=argc==3 ? argv[2] : "opi5test";
        uint8_t mods,key;
        for (const char *s=text;*s;s++)
            if (kvm_us_key(*s,&mods,&key)) return -EINVAL;
        puts("Typing in 5 seconds. Focus an empty US-layout editor."); fflush(stdout);
        if (delay(5000)) return -EINTR;
        for (const char *s=text;*s;s++) {
            int rc=kvm_us_key(*s,&mods,&key);
            if (!rc) rc=tap(h,mods,key);
            if (rc) return rc;
        }
        return 0;
    }
    if (!strcmp(cmd,"move") && argc==2) {
        if (delay(3000)) return -EINTR;
        int rc=kvm_mouse(h,0,60,0,0);
        if (!rc) rc=delay(500);
        return rc ? rc : kvm_mouse(h,0,-60,0,0);
    }
    if (!strcmp(cmd,"move") && argc==4) {
        int x,y;
        if (number(argv[2],&x) || number(argv[3],&y)) return -EINVAL;
        return kvm_mouse(h,0,x,y,0);
    }
    if (!strcmp(cmd,"wheel") && argc==3) {
        int n;
        if (number(argv[2],&n)) return -EINVAL;
        return kvm_mouse(h,0,0,0,n);
    }
    if (!strcmp(cmd,"click") && argc==3) {
        int b = !strcmp(argv[2],"left") ? KVM_LEFT : !strcmp(argv[2],"right") ?
            KVM_RIGHT : !strcmp(argv[2],"middle") ? KVM_MIDDLE : 0;
        if (!b) return -EINVAL;
        int rc=kvm_mouse(h,(uint8_t)b,0,0,0);
        return rc ? rc : delay(65); /* main releases all */
    }
    if (!strcmp(cmd,"release") && argc==2) return 0;
    return -EINVAL;
}
int main(int argc,char **argv)
{
    if (argc<2 || !strcmp(argv[1],"--help")) {
        puts("hidtest probe | type [text] | move [dx dy] | wheel n | click left|right|middle | release");
        return argc<2 ? 2 : 0;
    }
    signal(SIGINT,cancel); signal(SIGTERM,cancel); signal(SIGHUP,cancel);
    kvm_linux io;
    const char *kbd=getenv("KVM_KBD"), *mouse=getenv("KVM_MOUSE");
    int rc=kvm_linux_open(&io,kbd?kbd:"/dev/hidg0",mouse?mouse:"/dev/hidg1",800);
    if (!rc) {
        rc=run(&io.hid,argc,argv);
        int up=kvm_release_all(&io.hid);
        if (!rc) rc=up;
        kvm_linux_close(&io);
    }
    if (rc) fprintf(stderr,"hidtest: %s\n",strerror(-rc));
    return rc ? 1 : 0;
}
