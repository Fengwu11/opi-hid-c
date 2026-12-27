#ifndef KVM_HAL_HTTP_H
#define KVM_HAL_HTTP_H
#include <stddef.h>
#include <stdint.h>

/* The HTTP adapter authenticates the request and validates host/origin.
 * Invoke dispatch only for GET/POST. session_allowed is mandatory on writes.
 * read returns bytes read. reply emits a JSON response and returns its status. */
struct kvm_request {
    void *ctx;
    const char *method,*path,*content_type;
    int64_t content_length;
    int transfer_encoded,session_allowed;
    const char *listen,*server_version;
    int auth;
    int (*read)(void *ctx,char *buf,size_t n);
    int (*reply)(void *ctx,int status,const char *json);
};
int kvm_api_dispatch(const struct kvm_request *request);

struct kvm_socket;
/* Returns number of bytes sent, or negative on error. Video writes may
 * originate from a producer thread. Close must finish before freeing ctx. */
typedef int (*kvm_send_fn)(void *ctx,int binary,const void *data,size_t n);
struct kvm_socket *kvm_ws_open(const char *path,void *ctx,kvm_send_fn send);
int kvm_ws_message(struct kvm_socket *s,int bits,const char *data,size_t n);
void kvm_ws_close(struct kvm_socket *s);
#endif
