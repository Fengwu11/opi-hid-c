#ifndef KVM_TRANSPORT_H
#define KVM_TRANSPORT_H
struct mg_context;
void transport_register(struct mg_context *ctx);
#endif
