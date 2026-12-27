#define _GNU_SOURCE
#include "v4l.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

int cam_ctl(int fd,unsigned long op,void *data)
{
    int ret;
    do ret=ioctl(fd,op,data); while(ret<0 && errno==EINTR);
    return ret;
}
int cam_open(struct camera *c,const char *path,enum v4l2_buf_type type)
{
    *c=(struct camera){.type=type,.held=-1,.fd=open(path,O_RDWR|O_NONBLOCK|O_CLOEXEC)};
    if (c->fd<0) return -1;
    struct v4l2_capability cap={0};
    if (cam_ctl(c->fd,VIDIOC_QUERYCAP,&cap)<0) return -1;
    unsigned flags=(cap.capabilities&V4L2_CAP_DEVICE_CAPS)?cap.device_caps:cap.capabilities;
    unsigned need=V4L2_CAP_STREAMING|(V4L2_TYPE_IS_MULTIPLANAR(type)?
        V4L2_CAP_VIDEO_CAPTURE_MPLANE:V4L2_CAP_VIDEO_CAPTURE);
    return (flags&need)==need ? 0 : -1;
}
static int buffer(struct camera *c,unsigned long op,unsigned index,
                  struct v4l2_buffer *b,struct v4l2_plane *plane)
{
    *b=(struct v4l2_buffer){.type=c->type,.memory=V4L2_MEMORY_MMAP,.index=index};
    if (V4L2_TYPE_IS_MULTIPLANAR(c->type)) {
        *plane=(struct v4l2_plane){0};
        b->m.planes=plane;
        b->length=1;
    }
    return cam_ctl(c->fd,op,b);
}
static int queue(struct camera *c,unsigned index)
{
    struct v4l2_buffer b;
    struct v4l2_plane plane;
    return buffer(c,VIDIOC_QBUF,index,&b,&plane);
}
int cam_start(struct camera *c)
{
    struct v4l2_requestbuffers req={.count=4,.type=c->type,.memory=V4L2_MEMORY_MMAP};
    if (cam_ctl(c->fd,VIDIOC_REQBUFS,&req)<0 || req.count<2 || req.count>4) return -1;
    c->count=req.count;
    for (unsigned i=0;i<c->count;i++) {
        struct v4l2_buffer b;
        struct v4l2_plane p;
        if (buffer(c,VIDIOC_QUERYBUF,i,&b,&p)<0) return -1;
        int mp=V4L2_TYPE_IS_MULTIPLANAR(c->type);
        size_t n=mp?p.length:b.length;
        off_t offset=mp?p.m.mem_offset:b.m.offset;
        c->map[i].size=n;
        c->map[i].addr=mmap(NULL,n,PROT_READ|PROT_WRITE,MAP_SHARED,c->fd,offset);
        if (c->map[i].addr==MAP_FAILED || queue(c,i)<0) return -1;
    }
    if (cam_ctl(c->fd,VIDIOC_STREAMON,&c->type)<0) return -1;
    c->streaming=1;
    return 0;
}
int cam_release(struct camera *c)
{
    if (c->held>=0 && queue(c,(unsigned)c->held)<0) return -1;
    c->held=-1;
    return 0;
}
int cam_read(struct camera *c,const void **buf,size_t *size)
{
    if (cam_release(c)<0) return -1;
    struct pollfd pfd={.fd=c->fd,.events=POLLIN|POLLPRI};
    int rc=poll(&pfd,1,200);
    if (!rc || (rc<0 && errno==EINTR)) return 0;
    if (rc<0 || (pfd.revents&POLLPRI) || !(pfd.revents&POLLIN)) return -1;
    struct v4l2_buffer b;
    struct v4l2_plane p;
    if (buffer(c,VIDIOC_DQBUF,0,&b,&p)<0) return errno==EAGAIN?0:-1;
    if (b.index>=c->count) return -1;
    c->held=(int)b.index;
    if (b.flags&V4L2_BUF_FLAG_ERROR) return 0;
    int mp=V4L2_TYPE_IS_MULTIPLANAR(c->type);
    size_t used=mp?p.bytesused:b.bytesused, offset=mp?p.data_offset:0;
    if (used>c->map[b.index].size || used<=offset) return 0;
    *buf=(unsigned char *)c->map[b.index].addr+offset;
    *size=used-offset;
    return 1;
}
void cam_close(struct camera *c)
{
    if (c->streaming) cam_ctl(c->fd,VIDIOC_STREAMOFF,&c->type);
    for (unsigned i=0;i<c->count;i++)
        if (c->map[i].addr && c->map[i].addr!=MAP_FAILED)
            munmap(c->map[i].addr,c->map[i].size);
    if (c->fd>=0) close(c->fd);
}
