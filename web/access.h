#ifndef OPI_KVM_ACCESS_H
#define OPI_KVM_ACCESS_H
struct mg_connection;
int kvm_auth_enabled(void);
int kvm_access_init(void);
const char *kvm_listen(void);
int kvm_local_host(struct mg_connection *c, char host[24]);
int kvm_login(struct mg_connection *c);
const char *kvm_session(void);
int kvm_session_allowed(struct mg_connection *c);
#endif
