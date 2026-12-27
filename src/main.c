#define _POSIX_C_SOURCE 200809L
#include "kvm.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "kvm_platform.h"
#include "kvm_http.h"

static volatile sig_atomic_t finish;
static void quit(int sig) { (void)sig; finish=1; }

int main(int argc,char **argv)
{
    if (!geteuid()) { fprintf(stderr,"Run as an unprivileged user.\n"); return 1; }
    if (argc>2) return 1;
    signal(SIGTERM,quit);
    signal(SIGINT,quit);
    signal(SIGPIPE,SIG_IGN);
    struct kvm_platform platform;
    int rc=platform_init(&platform,argc==2?argv[1]:NULL);
    if (!rc) {
        platform.http=&kvm_http;
        rc=kvm_init(&platform);
    }
    if (!rc) rc=kvm_start();
    if (!rc) rc=kvm_run(&finish);
    kvm_stop();
    if (rc) fprintf(stderr,"KVM: %s\n",strerror(rc));
    return rc?1:0;
}
