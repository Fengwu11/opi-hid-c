#define _POSIX_C_SOURCE 200809L
#include "kvm_config.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int config_load(const char *path,struct kvm_config *c)
{
    FILE *f=fopen(path,"rb");
    if (!f) return errno==ENOENT?1:-1;
    char json[CONFIG_MAX+1];
    size_t n=fread(json,1,sizeof json,f);
    int bad=ferror(f) || n>CONFIG_MAX || memchr(json,0,n);
    fclose(f);
    if (bad) return -1;
    json[n]=0;
    return config_patch(c,json);
}
int config_save(const char *path,const struct kvm_config *c)
{
    char json[CONFIG_MAX],tmp[4096];
    int n=config_json(c,json,sizeof json);
    int m=snprintf(tmp,sizeof tmp,"%s.XXXXXX",path);
    if (n<0 || m<0 || (size_t)m>=sizeof tmp) return -1;
    int fd=mkstemp(tmp);
    if (fd<0) return -1;
    int ok=write(fd,json,(size_t)n)==n && !fsync(fd);
    if (close(fd)) ok=0;
    if (ok && !rename(tmp,path)) return 0;
    unlink(tmp);
    return -1;
}
