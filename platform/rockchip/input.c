#define _POSIX_C_SOURCE 200809L
#include "v4l_input.h"
#include <glob.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
/* Discover by receiver identity before opening anything. Never probe
 * unrelated cameras by starting video on an arbitrary /dev/videoN. */
static int discover(char path[64])
{
    glob_t g={0};
    int found=0;
    if (!glob("/sys/class/video4linux/video[0-9]*/name",0,NULL,&g)) {
        for (size_t i=0;i<g.gl_pathc && !found;i++) {
            FILE *f=fopen(g.gl_pathv[i],"r");
            if (!f) continue;
            char name[128];
            unsigned n;
            if (fgets(name,sizeof name,f) && strstr(name,"hdmirx") &&
                sscanf(g.gl_pathv[i],"/sys/class/video4linux/video%u/name",&n)==1) {
                snprintf(path,64,"/dev/video%u",n);
                found=1;
            }
            fclose(f);
        }
    }
    globfree(&g);
    return found;
}
/* Optional Linux extcon hint. On RK3588 the power control can remain 1
 * after unplug and QUERY_DV_TIMINGS logs an error for every failed poll. */
static int present(const char *path)
{
    char name[64];
    return path?access(path,F_OK)==0:discover(name);
}
static int disconnected(int fd)
{
    struct stat st;
    if (fstat(fd,&st)<0) return 0;
    char pattern[128];
    snprintf(pattern,sizeof pattern,"/sys/dev/char/%u:%u/device/extcon/extcon*/state",
             major(st.st_rdev),minor(st.st_rdev));
    glob_t g={0};
    int absent=0;
    if (!glob(pattern,0,NULL,&g)) {
        for (size_t i=0;i<g.gl_pathc;i++) {
            FILE *f=fopen(g.gl_pathv[i],"r");
            if (!f) continue;
            char line[64];
            while (fgets(line,sizeof line,f))
                if (!strcmp(line,"VIDEO-IN=0\n")) absent=1;
            fclose(f);
        }
    }
    globfree(&g);
    return absent;
}
static void *start(const char *path,struct frame_format *layout)
{
    char dev[64];
    if (!path) {
        if (!discover(dev)) return NULL;
        path=dev;
    }
    return v4l_input_open(path,layout,disconnected,WITH_DMA);
}
const struct raw_input kvm_raw_input={present,start,v4l_input_read,v4l_input_close};
