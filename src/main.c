#define _POSIX_C_SOURCE 200809L
#include "console.h"
#include "runtime.h"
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
    int err=platform_input_open();
    if (err) { fprintf(stderr,"HID: %s\n",strerror(err)); return 1; }
    capture_on_demand(1);
    int rc=runtime_start(argc==2?argv[1]:NULL);
    if (rc) fprintf(stderr,"capture_start: %s\n",strerror(rc));
    else {
        rc=http_run(&finish);
        capture_stop();
        console_tick();
    }
    platform_input_close();
    return rc?1:0;
}
