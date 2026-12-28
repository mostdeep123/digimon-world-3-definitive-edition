#ifndef DW3_MP_TRANSPORT_H
#define DW3_MP_TRANSPORT_H

#include <stddef.h>

/* Transport calls are non-blocking from the game thread. poll copies and removes one received UTF-8 JSON frame. */
int dw3_mp_transport_start(const char *url, const char *role, const char *resume_token);
void dw3_mp_transport_stop(void);
int dw3_mp_transport_send(const char *frame);
int dw3_mp_transport_send_movement(const char *frame);
int dw3_mp_transport_udp_start(const char *url, const char *role, const char *token, int port);
void dw3_mp_transport_udp_stop(void);
int dw3_mp_transport_udp_send(const char *frame);
int dw3_mp_transport_udp_ready(void);
int dw3_mp_transport_udp_poll(char *out, size_t out_size);
int dw3_mp_transport_poll(char *out, size_t out_size);

#endif
