#define _POSIX_C_SOURCE 200809L
#include "kvm_http.h"
#include "console.h"
#include <civetweb.h>
#include "access.h"
#include "transport.h"
#include "api.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static char page[65536];
static int page_len;

static void wait_ms(long ms) { nanosleep(&(struct timespec){0,ms*1000000},NULL); }
static int match(const char *v,const char *s) { return v && !strcmp(v,s); }

static int http(struct mg_connection *c,void *unused)
{
    (void)unused;
    const struct mg_request_info *r=mg_get_request_info(c);
    char host[24];
    int api=r->local_uri && !strncmp(r->local_uri,"/api/",5);
    if (!kvm_local_host(c,host) || (!match(r->request_method,"GET") && !(api && match(r->request_method,"POST"))) || (!api && !match(r->local_uri,"/"))) {
        mg_send_http_error(c,404,"Not found");
        return 404;
    }
    if (!kvm_login(c)) return 401;
    if (api) return api_request(c);
    mg_printf(c,"HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
              "Set-Cookie: opi_session=%s; Path=/; HttpOnly; SameSite=Strict\r\n"
              "X-Frame-Options: DENY\r\nX-Content-Type-Options: nosniff\r\n"
              "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; "
              "style-src 'unsafe-inline'; connect-src 'self' ws://%s; media-src blob:; img-src blob: data:; "
              "base-uri 'none'; frame-ancestors 'none'; form-action 'none'\r\n"
              "Cache-Control: no-store\r\nContent-Length: %d\r\n\r\n",kvm_session(),host,page_len);
    mg_write(c,page,(size_t)page_len);
    return 200;
}
int http_run(volatile sig_atomic_t *finish)
{
    if (!geteuid()) { fprintf(stderr,"Run as an unprivileged user.\n"); return 1; }
    FILE *fp=fopen("build/index.html","rb");
    if (!fp) { perror("build/index.html"); return 1; }
    page_len=(int)fread(page,1,sizeof page,fp);
    fclose(fp);
    if (page_len<=0 || page_len==(int)sizeof page) return 1;
    if (!kvm_access_init()) return 1;
    const char *options[]={"listening_ports",kvm_listen(),"num_threads","16","tcp_nodelay","1",
        "request_timeout_ms","5000","websocket_timeout_ms","10000",
        "enable_directory_listing","no",NULL};
    mg_init_library(0);
    struct mg_context *ctx=mg_start(NULL,NULL,options);
    if (!ctx) { fprintf(stderr,"Cannot start CivetWeb\n"); return 1; }
    transport_register(ctx);
    mg_set_request_handler(ctx,"/",http,NULL);
    fprintf(stderr,"CivetWeb %s listening on %s (%s)\n",mg_version(),kvm_listen(),kvm_auth_enabled()?"Digest":"LAN without password");
    while (!*finish) {
        wait_ms(100);
        console_tick();
    }
    mg_stop(ctx);
    mg_exit_library();
    return 0;
}

const struct kvm_http_ops kvm_http={http_run};
