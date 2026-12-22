/* Test stub: the part of lwIP-CE that web.c uses. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef enum { LWIP_OK, LWIP_ERR_ARG, LWIP_ERR_STATE, LWIP_ERR_MEM, LWIP_ERR_NETIF, LWIP_ERR_DNS, LWIP_ERR_CONNECT,
    LWIP_ERR_PROTO, LWIP_ERR_CLOSED, LWIP_ERR_INTERNAL, LWIP_ERR_SERVICES } lwip_error_t;
typedef enum { LWIP_SOCKET_TCP, LWIP_SOCKET_UDP, LWIP_SOCKET_ALTCP, LWIP_SOCKET_ALTCP_TLS } lwip_socket_type_t;
typedef enum { LWIP_NETIF_ANY, LWIP_NETIF_LOOP, LWIP_NETIF_EXT } lwip_socket_bind_descriptor_t;
typedef enum { LWIP_STATUS_INIT, LWIP_STATUS_WAITING_SERVICES, LWIP_STATUS_RESOLVING, LWIP_STATUS_CONNECTING,
    LWIP_STATUS_CONNECTED, LWIP_STATUS_CLOSING, LWIP_STATUS_CLOSED, LWIP_STATUS_RESET, LWIP_STATUS_ERROR } lwip_status_t;
typedef struct { bool has_netif, up, link_up, has_ipv4_gateway; uint8_t ipv4_gateway[4]; } lwip_netif_info_t;
enum { LWIP_EV_INFO, LWIP_EV_DEBUG, LWIP_EV_WARN, LWIP_EV_ERROR };
enum { LWIP_DBG_MOD_LWIP = 1, LWIP_DBG_MOD_TLS = 4 };
enum { LWIP_FILE_TLS = 1, LWIP_FILE_HANDSHAKE };
struct lwip_traceback_entry { uint8_t module, kind, file; uint32_t line; uint16_t extra; };
const struct lwip_traceback_entry *lwip_get_traceback(uint8_t *count);
struct lwip_socket;
bool lwip_start(void);
char *lwip_get_start_errstring(void);
bool lwip_network_up(void);
void lwip_stop(void);
void lwip_service_events(void);
uint32_t lwip_now_ms(void);
bool lwip_default_netif_info(lwip_netif_info_t *info);
struct lwip_socket *lwip_socket_create(lwip_socket_type_t type, lwip_socket_bind_descriptor_t bind, const void *addrinfo,
                                       uint32_t timeout_ms);
lwip_error_t lwip_socket_destroy(struct lwip_socket *socket);
lwip_error_t lwip_socket_connect(struct lwip_socket *socket, const char *host, uint16_t port);
lwip_error_t lwip_socket_write(struct lwip_socket *socket, const uint8_t *data, size_t len);
size_t lwip_socket_read(struct lwip_socket *socket, uint8_t *data, size_t len);
lwip_status_t lwip_socket_status(const struct lwip_socket *socket);
lwip_error_t lwip_socket_last_error(const struct lwip_socket *socket);
