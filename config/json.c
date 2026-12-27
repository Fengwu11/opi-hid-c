#include "kvm_config.h"
#include <stdio.h>
#include <string.h>
#include <limits.h>

/* The configuration schema only uses fixed ASCII keys, enum values,
 * booleans and unsigned integers. Reject unknown and duplicate keys. */
static const char *sources[]={"auto","hdmi","uvc",NULL};
static const char *codecs[]={"mjpeg","h264",NULL};
const char *config_source(unsigned i) { return i<=SOURCE_UVC?sources[i]:"invalid"; }
const char *config_codec(unsigned i) { return i<=CODEC_H264?codecs[i]:"invalid"; }

int config_json(const struct kvm_config *c,char *buf,size_t n)
{
    int len=snprintf(buf,n,
        "{\"video\":{\"source\":\"%s\",\"codec\":\"%s\",\"fps\":%u,"
        "\"jpeg_quality\":%u,\"h264_fps\":%u,\"h264_bitrate\":%u},"
        "\"hdmi\":{\"refresh\":%u},\"usb\":{\"keyboard\":%s,\"mouse\":%s}}",
        config_source(c->source),config_codec(c->codec),c->fps,c->quality,
        c->h264_fps,c->bitrate,c->refresh,c->keyboard?"true":"false",c->mouse?"true":"false");
    return len>=0 && (size_t)len<n?len:-1;
}
static void space(const char **p) { *p+=strspn(*p," \t\r\n"); }
static int take(const char **p,char c)
{
    space(p);
    if (**p!=c) return 0;
    (*p)++;
    return 1;
}
static int choice(const char **p,const char *const names[])
{
    if (!take(p,'"')) return -1;
    for (int i=0;names[i];i++) {
        size_t n=strlen(names[i]);
        if (!strncmp(*p,names[i],n) && (*p)[n]=='"') {
            *p+=n+1;
            return i;
        }
    }
    return -1;
}
static int number(const char **p,unsigned *out)
{
    space(p);
    unsigned v=0;
    if (**p<'0' || **p>'9') return 0;
    if (**p=='0' && (*p)[1]>='0' && (*p)[1]<='9') return 0;
    do {
        unsigned d=(unsigned)(*(*p)++-'0');
        if (v>(UINT_MAX-d)/10) return 0;
        v=v*10+d;
    } while (**p>='0' && **p<='9');
    *out=v;
    return 1;
}
static int boolean(const char **p,unsigned *out)
{
    space(p);
    if (!strncmp(*p,"true",4)) { *p+=4; *out=1; return 1; }
    if (!strncmp(*p,"false",5)) { *p+=5; *out=0; return 1; }
    return 0;
}
int config_patch(struct kvm_config *c,const char *p)
{
    const char *groups[]={"video","hdmi","usb",NULL};
    const char *keys[]={"source","codec","fps","jpeg_quality","h264_fps","h264_bitrate",
                        "refresh","keyboard","mouse",NULL};
    struct kvm_config v=*c;
    unsigned *fields[]={&v.source,&v.codec,&v.fps,&v.quality,&v.h264_fps,&v.bitrate,
                        &v.refresh,&v.keyboard,&v.mouse};
    unsigned seen=0,sections=0;
    if (!p || strlen(p)>CONFIG_MAX || !take(&p,'{')) return -1;
    do {
        int g=choice(&p,groups);
        if (g<0 || (sections&(1u<<g)) || !take(&p,':') || !take(&p,'{')) return -1;
        sections|=1u<<g;
        do {
            int i=choice(&p,keys);
            if (i<0 || (i<6?0:i==6?1:2)!=g || (seen&(1u<<i)) || !take(&p,':')) return -1;
            seen|=1u<<i;
            if (i<=1) {
                int id=choice(&p,i?codecs:sources);
                if (id<0) return -1;
                *fields[i]=(unsigned)id;
            } else if (!(g==2?boolean(&p,fields[i]):number(&p,fields[i]))) return -1;
        } while (take(&p,','));
        if (!take(&p,'}')) return -1;
    } while (take(&p,','));
    if (!take(&p,'}')) return -1;
    space(&p);
    if (*p) return -1;
    *c=v;
    return 0;
}
