#include "dw3_mp_transport.h"

int dw3_mp_transport_start(const char *url, const char *role, const char *resume_token) { (void)url; (void)role; (void)resume_token; return 0; }
void dw3_mp_transport_stop(void) {}
int dw3_mp_transport_send(const char *frame) { (void)frame; return 0; }
int dw3_mp_transport_poll(char *out, size_t out_size) { (void)out; (void)out_size; return 0; }
int dw3_mp_transport_send_movement(const char *frame) { return dw3_mp_transport_send(frame); }
int dw3_mp_transport_udp_start(const char *url, const char *role, const char *token, int port) { (void)url; (void)role; (void)token; (void)port; return 0; }
void dw3_mp_transport_udp_stop(void) {}
int dw3_mp_transport_udp_send(const char *frame) { (void)frame; return 0; }
int dw3_mp_transport_udp_ready(void) { return 0; }
int dw3_mp_transport_udp_poll(char *out, size_t out_size) { (void)out; (void)out_size; return 0; }
