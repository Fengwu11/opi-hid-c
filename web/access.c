#define _POSIX_C_SOURCE 200809L
#include "access.h"
#include <arpa/inet.h>
#include <civetweb.h>
#include <ifaddrs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define REALM "OrangePi-KVM"
static const char *password_file;
static char listener[24], session[65];
static int port;

/* Password mode is opt-in. Invalid settings or missing credentials fail closed. */
int kvm_access_init(void)
{
    const char *s=getenv("KVM_PORT");
    if (!s) s="80";
    if (!*s || strlen(s)>5 || strspn(s,"0123456789")!=strlen(s) ||
        (port=atoi(s))<1 || port>65535) {
        fprintf(stderr,"Invalid KVM_PORT\n");
        return 0;
    }
    snprintf(listener,sizeof listener,"0.0.0.0:%d",port);
    const char *mode=getenv("KVM_AUTH");
    if (mode && strcmp(mode,"0") && strcmp(mode,"1")) return 0;
    int auth=mode && !strcmp(mode,"1");
    password_file=auth?getenv("KVM_AUTH_FILE"):NULL;
    struct stat st;
    if (auth && (!password_file || stat(password_file,&st) || !S_ISREG(st.st_mode) ||
        st.st_uid!=geteuid() || (st.st_mode&077) || !st.st_size || access(password_file,R_OK))) {
        fprintf(stderr,"Set KVM_AUTH_FILE to a private digest file (make web-password)\n");
        return 0;
    }
    unsigned char bytes[32];
    FILE *f=fopen("/dev/urandom","rb");
    if (!f) return 0;
    size_t n=fread(bytes,1,sizeof bytes,f);
    fclose(f);
    if (n!=sizeof bytes) return 0;
    for (size_t i=0;i<n;i++) snprintf(session+2*i,3,"%02x",bytes[i]);
    return 1;
}
const char *kvm_listen(void) { return listener; }
const char *kvm_session(void) { return session; }

int kvm_auth_enabled(void) { return password_file!=NULL; }
static int local_ip(struct in_addr ip)
{
    uint32_t a=ntohl(ip.s_addr);
    return (a>>24)==10 || (a>>24)==127 || (a>>20)==0xac1 || (a>>16)==0xc0a8;
}

/* Recheck live interface addresses when a page or socket opens. Restrict
 * clients to directly connected subnets, including private virtual LANs. */
int kvm_local_host(struct mg_connection *c,char host[24])
{
    const char *h=mg_get_header(c,"Host");
    struct in_addr dst,src;
    if (!h || strlen(h)>=24 ||
        inet_pton(AF_INET,mg_get_request_info(c)->remote_addr,&src)!=1) return 0;
    char addr[24];
    strcpy(addr,h);
    char *suffix=strchr(addr,':');
    if (suffix) *suffix=0;
    if (inet_pton(AF_INET,addr,&dst)!=1) return 0;
    if (!password_file && (!local_ip(src) || !local_ip(dst))) return 0;
    char full[32];
    snprintf(full,sizeof full,"%s:%d",addr,port);
    if (strcmp(h,full) && (port!=80 || strcmp(h,addr))) return 0;
    strcpy(host,port==80?addr:h);
    struct ifaddrs *list;
    if (getifaddrs(&list)) return 0;
    int ok=0;
    for (struct ifaddrs *p=list;p;p=p->ifa_next) {
        if (!p->ifa_addr || p->ifa_addr->sa_family!=AF_INET || !p->ifa_netmask) continue;
        struct sockaddr_in *a=(struct sockaddr_in *)p->ifa_addr;
        struct sockaddr_in *m=(struct sockaddr_in *)p->ifa_netmask;
        if (dst.s_addr==a->sin_addr.s_addr && m->sin_addr.s_addr &&
            !((src.s_addr^dst.s_addr)&m->sin_addr.s_addr)) { ok=1; break; }
    }
    freeifaddrs(list);
    return ok;
}

int kvm_login(struct mg_connection *c)
{
    if (!password_file) return 1;
    if (mg_check_digest_access_authentication(c,REALM,password_file)>0) return 1;
    mg_send_digest_access_authentication_request(c,REALM);
    return 0;
}

/* Browsers cannot set custom authorization headers on WebSocket upgrades.
 * Use a process-lifetime random cookie issued only on the local root page. */
int kvm_session_allowed(struct mg_connection *c)
{
    char host[24],origin[40],value[sizeof session];
    const char *header=mg_get_header(c,"Origin");
    if (!header || !kvm_local_host(c,host)) return 0;
    snprintf(origin,sizeof origin,"http://%s",host);
    if (strcmp(origin,header) ||
        mg_get_cookie(mg_get_header(c,"Cookie"),"opi_session",value,sizeof value)!=64) return 0;
    unsigned diff=0;
    for (size_t i=0;i<64;i++) diff|=(unsigned char)value[i]^(unsigned char)session[i];
    return !diff;
}
