#include "dw3_mp_transport.h"

int dw3_mp_transport_start(const char *url, const char *role) { (void)url; (void)role; return 0; }
void dw3_mp_transport_stop(void) {}
int dw3_mp_transport_send(const char *frame) { (void)frame; return 0; }
int dw3_mp_transport_poll(char *out, size_t out_size) { (void)out; (void)out_size; return 0; }
