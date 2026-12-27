/* Privileged Orange Pi 5 Plus BSP tool. Not linked into applications. */
#define _POSIX_C_SOURCE 200809L
#include "kvm_hid.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define G "/sys/kernel/config/usb_gadget/rockchip/"
#define C "configs/b.1/"
#define U "fc000000.usb"
#define STATE "/sys/class/udc/" U "/state"
#define RUN "/run/opi5-hid"
#define SAVE RUN "/original.json"
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
#define TRY(expr) do { int rc_ = (expr); if (rc_) return rc_; } while (0)

/* Preserve the existing local lab profile. Use assigned IDs for production. */
static const struct { const char *key, *value; } attr[] = {
    {"idVendor","0x1d6b"}, {"idProduct","0x0104"}, {"bcdDevice","0x0101"},
    {"strings/0x409/manufacturer","Orange Pi Lab"},
    {"strings/0x409/product","OPi5 Plus HID Keyboard and Mouse"},
    {"strings/0x409/serialnumber","OPI5PHID002"},
    {C "bmAttributes","0xc0"}, {C "MaxPower","2"},
    {C "strings/0x409/configuration","Keyboard + Mouse"}
};
static char original[COUNT(attr)][256];
static const struct {
    const char *fn, *link, *node, *protocol, *length;
    const uint8_t *desc;
    const size_t *size;
} func[] = {
    {"functions/hid.keyboard",C "hid.keyboard","/dev/hidg0","1","8",
     kvm_keyboard_desc,&kvm_keyboard_desc_len},
    {"functions/hid.mouse",C "hid.mouse","/dev/hidg1","2","4",
     kvm_mouse_desc,&kvm_mouse_desc_len},
    {"functions/hid.absolute",C "hid.absolute","/dev/hidg2","0","6",
     kvm_absolute_desc,&kvm_absolute_desc_len}
};

static int getval(const char *path, char *out, size_t size)
{
    int fd = open(path,O_RDONLY|O_CLOEXEC);
    if (fd < 0) return -errno;
    ssize_t n = read(fd,out,size-1);
    int err = errno;
    close(fd);
    if (n < 0) return -err;
    if ((size_t)n == size-1) return -EOVERFLOW;
    if (n && out[n-1]=='\n') --n;
    out[n] = 0;
    return 0;
}

static int put(const char *path, const void *buf, size_t len)
{
    int fd = open(path,O_WRONLY|O_CLOEXEC);
    if (fd < 0) return -errno;
    ssize_t n = write(fd,buf,len);
    int rc = n < 0 ? -errno : (size_t)n == len ? 0 : -EIO;
    if (close(fd) < 0 && !rc) rc = -errno;
    if (rc) fprintf(stderr,"Write failed at %s\n",path);
    return rc;
}

static int setval(const char *path, const char *value)
{
    char line[260];
    int n = snprintf(line,sizeof line,"%s\n",value);
    if (n < 0 || (size_t)n >= sizeof line) return -EOVERFLOW;
    return put(path,line,(size_t)n);
}

static int service(const char *action)
{
    pid_t child = fork();
    if (child < 0) return -errno;
    if (!child) {
        execl("/usr/bin/systemctl","systemctl","--quiet",action,"usbdevice.service",(char *)NULL);
        _exit(127);
    }
    int status;
    while (waitpid(child,&status,0) < 0)
        if (errno != EINTR) return -errno;
    return WIFEXITED(status) && !WEXITSTATUS(status) ? 0 : -EIO;
}

/* Only the nine ordered ASCII attributes of the stock profile are accepted.
 * Compatible with the existing lab snapshot, never interpret keys as paths. */
static int save_profile(void)
{
    for (size_t i=0; i<COUNT(attr); i++) {
        TRY(getval(attr[i].key,original[i],sizeof original[i]));
        const unsigned char *s = (unsigned char *)original[i];
        if (!*s) return -EINVAL;
        for (; *s; s++)
            if (*s < 32 || *s > 126 || *s=='"' || *s=='\\') return -EINVAL;
    }
    FILE *f = fopen(SAVE ".tmp","w");
    if (!f) return -errno;
    for (size_t i=0; i<COUNT(attr); i++)
        fprintf(f,"%s\"%s\": \"%s\"", i?", ":"{",attr[i].key,original[i]);
    fputs("}",f);
    int err = ferror(f);
    if (fclose(f) || err) return -EIO;
    if (rename(SAVE ".tmp",SAVE)) return -errno;
    return 0;
}

static int load_profile(void)
{
    FILE *f = fopen(SAVE,"r");
    if (!f) return -errno;
    int rc = -EINVAL;
    for (size_t i=0; i<COUNT(attr); i++) {
        char key[128];
        if (fgetc(f) != (i?',':'{') ||
            fscanf(f," \"%127[^\"]\": \"%255[^\"]",key,original[i]) != 2 ||
            fgetc(f) != '"' || strcmp(key,attr[i].key) ||
            strpbrk(original[i],"\\\n\r")) goto done;
    }
    if (fgetc(f)=='}' && fgetc(f)==EOF && !ferror(f)) rc=0;
done:
    fclose(f);
    return rc;
}

/* Return a bitmask of the only interfaces this tool may manage. */
enum { ADB=1, KEY=2, MOUSE=4, ABSOLUTE=8, HID=KEY|MOUSE|ABSOLUTE };
static int links(void)
{
    DIR *d = opendir(C);
    if (!d) return -errno;
    int mask=0;
    struct dirent *e;
    while ((e = readdir(d))) {
        struct stat st;
        if (fstatat(dirfd(d),e->d_name,&st,AT_SYMLINK_NOFOLLOW)) {mask=-errno; break;}
        if (!S_ISLNK(st.st_mode)) continue;
        if (!strcmp(e->d_name,"f-ffs.adb")) mask |= ADB;
        else if (!strcmp(e->d_name,"hid.keyboard")) mask |= KEY;
        else if (!strcmp(e->d_name,"hid.mouse")) mask |= MOUSE;
        else if (!strcmp(e->d_name,"hid.absolute")) mask |= ABSOLUTE;
        else {mask=-EBUSY; break;}
    }
    closedir(d);
    return mask;
}

static int nodes_ready(void)
{
    for (size_t i=0; i<COUNT(func); i++) {
        char path[128], value[64];
        struct stat st;
        unsigned a,b;
        snprintf(path,sizeof path,"%s/dev",func[i].fn);
        if (getval(path,value,sizeof value) || sscanf(value,"%u:%u",&a,&b)!=2 ||
            stat(func[i].node,&st) || !S_ISCHR(st.st_mode) || st.st_rdev!=makedev(a,b))
            return 0;
    }
    return 1;
}

static int configure(int upgrade)
{
    if (!upgrade) TRY(service("stop"));
    char udc[64];
    TRY(getval("UDC",udc,sizeof udc));
    if (upgrade) {
        if (links()!=(KEY|MOUSE)) return -EBUSY;
        if (*udc) TRY(setval("UDC",""));
    } else if (*udc || links()!=0) return -EBUSY;
    for (size_t i=0; i<COUNT(attr); i++)
        TRY(setval(attr[i].key,attr[i].value));
    for (size_t i=upgrade ? 2 : 0; i<COUNT(func); i++) {
        if (mkdir(func[i].fn,0755)) return -errno;
        char path[128], target[256];
        const char *keys[]={"protocol","subclass","report_length"};
        const char *values[]={func[i].protocol,i==2?"0":"1",func[i].length};
        for (size_t j=0; j<COUNT(keys); j++) {
            snprintf(path,sizeof path,"%s/%s",func[i].fn,keys[j]);
            TRY(setval(path,values[j]));
        }
        snprintf(path,sizeof path,"%s/report_desc",func[i].fn);
        TRY(put(path,func[i].desc,*func[i].size));
        snprintf(target,sizeof target,"%s%s",G,func[i].fn);
        if (symlink(target,func[i].link)) return -errno;
    }
    return setval("UDC",U);
}

static int restore(void)
{
    if (access(SAVE,F_OK)) return errno==ENOENT ? 0 : -errno;
    TRY(load_profile());
    char udc[64];
    TRY(getval("UDC",udc,sizeof udc));
    int mask = links();
    if (mask < 0 || (*udc && strcmp(udc,U))) return -EBUSY;
    if (mask != ADB) {
        if (mask & ADB) return -EBUSY;
        if (*udc) TRY(setval("UDC",""));
        for (size_t i=0; i<COUNT(func); i++) {
            if (unlink(func[i].link) && errno!=ENOENT) return -errno;
            if (rmdir(func[i].fn) && errno!=ENOENT) return -errno;
        }
        for (size_t i=0; i<COUNT(attr); i++)
            TRY(setval(attr[i].key,original[i]));
    }
    TRY(service("start"));
    if (links()!=ADB) return -EIO;
    return unlink(SAVE) ? -errno : 0;
}

static int start(void)
{
    char udc[64], state[64];
    TRY(getval(STATE,state,sizeof state));
    TRY(getval("UDC",udc,sizeof udc));
    if (*udc && strcmp(udc,U)) return -EBUSY;
    if (!access(SAVE,F_OK)) {
        TRY(load_profile());
        int mask=links();
        if (mask==(KEY|MOUSE)) {
            if (!access(func[2].fn,F_OK) || !access(func[2].node,F_OK)) return -EBUSY;
            int rc=configure(1);
            if (rc) {
                if (links()&ABSOLUTE) unlink(func[2].link);
                rmdir(func[2].fn);
                setval("bcdDevice","0x0100");
                setval("strings/0x409/serialnumber","OPI5PHID001");
                if (*udc) setval("UDC",U);
                return rc;
            }
        } else if (mask!=HID) return -EBUSY;
        else if (!*udc) TRY(setval("UDC",U));
    } else {
        if (links()!=ADB) return -EBUSY;
        for (size_t i=0;i<COUNT(func);i++)
            if (!access(func[i].fn,F_OK) || !access(func[i].node,F_OK)) return -EBUSY;
        TRY(service("is-active"));
        TRY(save_profile());
        int rc=configure(0);
        if (rc) {
            int back=restore();
            if (back) fprintf(stderr,"Restore failed (%s). Retry stop.\n",strerror(-back));
            return rc;
        }
    }
    for (int i=0;i<50;i++) {
        if (!getval(STATE,state,sizeof state) && !strcmp(state,"configured") && nodes_ready())
            return 0;
        nanosleep(&(struct timespec){0,100000000},NULL);
    }
    fprintf(stderr,"Not configured. Check cable or use stop to restore ADB.\n");
    return -ETIMEDOUT;
}

int main(int argc, char **argv)
{
    if (argc!=2 || (strcmp(argv[1],"start") && strcmp(argv[1],"stop") && strcmp(argv[1],"status"))) {
        fprintf(stderr,"Usage: hidctl start|stop|status\n"); return 2;
    }
    if (geteuid()) {fprintf(stderr,"Use sudo for board management.\n"); return 1;}
    if (chdir(G)) {perror(G);return 1;}
    umask(0077);
    if (mkdir(RUN,0700) && errno!=EEXIST) {perror(RUN);return 1;}
    int fd=open(RUN "/lock",O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0600);
    if (fd<0 || flock(fd,LOCK_EX|LOCK_NB)) {perror("lock"); return 1;}
    int rc = !strcmp(argv[1],"start") ? start() : !strcmp(argv[1],"stop") ? restore() : 0;
    char state[64]="absent", udc[64]="";
    getval(STATE,state,sizeof state);
    getval("UDC",udc,sizeof udc);
    int mask=links();
    printf("profile=%s udc=%s state=%s nodes=%s backup=%s\n",
           mask==ADB?"adb":mask==HID?"hid":mask==(KEY|MOUSE)?"legacy":"other", *udc?udc:"unbound",state,
           nodes_ready()?"ok":"absent",access(SAVE,F_OK)?"no":"yes");
    if (rc) fprintf(stderr,"%s: %s\n",argv[1],strerror(-rc));
    close(fd);
    return rc ? 1 : 0;
}
