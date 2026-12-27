#ifndef KVM_API_H
#define KVM_API_H
struct mg_connection;
int api_request(struct mg_connection *c);
#endif
