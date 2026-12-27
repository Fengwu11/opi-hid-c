#ifndef KVM_V4L_H
#define KVM_V4L_H
#include "capture.h"
#include <time.h>
#include <linux/videodev2.h>

struct camera {
    int fd,streaming,held;
    enum v4l2_buf_type type;
    struct { void *addr; size_t size; } map[4];
    unsigned count;
};
int cam_ctl(int fd,unsigned long op,void *data);
int cam_open(struct camera *c,const char *path,enum v4l2_buf_type type);
int cam_start(struct camera *c);
int cam_release(struct camera *c);
int cam_read(struct camera *c,const void **buf,size_t *size);
void cam_close(struct camera *c);
#endif
