// Werte wie in der sdkconfig der Arduino-Bibliothek 3.3 für den ESP32-C3 (soweit für TCP wichtig)
#pragma once
#include <stdlib.h>
#define NO_SYS 1
#define SYS_LIGHTWEIGHT_PROT 0
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#define LWIP_IPV4 1
#define LWIP_IPV6 0
#define LWIP_TCP 1
#define LWIP_UDP 0
#define LWIP_RAW 0
#define LWIP_DNS 0
#define LWIP_DHCP 0
#define LWIP_ARP 0
#define LWIP_ETHERNET 0
#define LWIP_ICMP 0
#define MEM_LIBC_MALLOC 1
#define MEMP_MEM_MALLOC 1
#define MEM_ALIGNMENT 8
#define mem_clib_malloc host_malloc
#define mem_clib_free host_free
#define mem_clib_calloc host_calloc
#ifdef __cplusplus
extern "C" {
#endif
void* host_malloc(size_t n);
void* host_calloc(size_t a, size_t b);
void host_free(void* p);
#ifdef __cplusplus
}
#endif
#define TCP_MSS 1436
#define TCP_SND_BUF 5760
#define TCP_WND 5760
#define TCP_MSL 60000UL
#define TCP_FIN_WAIT_TIMEOUT 20000
#define TCP_MAXRTX 12
#define TCP_SYNMAXRTX 6
#define TCP_OVERSIZE TCP_MSS
#define TCP_QUEUE_OOSEQ 1
#define LWIP_TCP_RTO_TIME 3000
#define LWIP_TCP_KEEPALIVE 1
#define LWIP_TCP_SACK_OUT 1
#define MEMP_NUM_TCP_PCB 16
#define TCP_LISTEN_BACKLOG 1
#define LWIP_STATS 0
#define LWIP_NETIF_LOOPBACK 0
#define LWIP_TIMERS 0
#define LWIP_CHECKSUM_ON_COPY 0
#define LOCK_TCPIP_CORE() ((void)0)
#define UNLOCK_TCPIP_CORE() ((void)0)
