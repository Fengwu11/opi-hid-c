#include "hal/video_frame.h"

static int fits(size_t bytes,unsigned stride,unsigned rows)
{
    return stride && rows<=bytes/stride;
}

int frame_valid(const struct video_frame *f,const struct frame_format *expected)
{
    const struct frame_format *l=&f->layout;
    unsigned n=l->planes,w=l->width,h=l->height;
    if (!n || n>KVM_MAX_PLANES || !w || !h || !l->format ||
        w!=expected->width || h!=expected->height || n!=expected->planes ||
        l->format!=expected->format) return 0;
    size_t total=0;
    for (unsigned i=0;i<n;i++) {
        const struct frame_plane *p=&f->plane[i];
        if (p->size>SIZE_MAX-total) return 0;
        total+=p->size;
        if (!l->stride[i] || l->stride[i]!=expected->stride[i] ||
            !p->size || p->offset>SIZE_MAX-p->size ||
            (!p->data && p->dma_fd<0 && !f->opaque)) return 0;
    }
    unsigned s=l->stride[0];
    size_t size=f->plane[0].size;
    if (!fits(size,s,h)) return 0;
    if (l->format==KVM_BGR24 || l->format==KVM_RGB24)
        return n==1 && w<=s/3;
    if (l->format!=KVM_NV12 && l->format!=KVM_NV16 && l->format!=KVM_NV24)
        return 1; /* Provider validates private formats. */
    if (n>2 || (w|h)&1 || s<w) return 0;
    unsigned scale=l->format==KVM_NV24?2:1;
    unsigned rows=l->format==KVM_NV12?h/2:h;
    if (n==2) return l->stride[1]/scale>=w && fits(f->plane[1].size,l->stride[1],rows);
    return fits((size-(size_t)s*h)/scale,s,rows);
}
