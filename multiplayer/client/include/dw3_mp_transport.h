#ifndef DW3_MP_TRANSPORT_H
#define DW3_MP_TRANSPORT_H

#include <stddef.h>

/* Transport calls are non-blocking from the game thread. poll copies and removes one received UTF-8 JSON frame. */
int dw3_mp_transport_start(const char *url, const char *role);
void dw3_mp_transport_stop(void);
int dw3_mp_transport_send(const char *frame);
int dw3_mp_transport_poll(char *out, size_t out_size);

#endif
