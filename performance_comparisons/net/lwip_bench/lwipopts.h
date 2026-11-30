/* SPDX-License-Identifier: MIT
 *
 * lwIP configuration of the on-the-wire comparison (net/net_bench_lwip.cpp): the counterpart of
 * net_bench_rto5s.cpp - IPv4, ARP, ICMP, UDP, TCP with the windows of rto5s' defaults (4
 * segments of 1460 bytes each way), static address, NO_SYS raw API, no statistics, no asserts
 * (their messages), software checksums like rto5s.
 */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H

#define NO_SYS                          1
#define SYS_LIGHTWEIGHT_PROT            0
#define LWIP_NETCONN                    0
#define LWIP_SOCKET                     0
#define LWIP_IPV4                       1
#define LWIP_IPV6                       0
#define LWIP_ARP                        1
#define ETHARP_TABLE_SIZE               8
#define LWIP_ICMP                       1
#define LWIP_RAW                        0
#define LWIP_UDP                        1
#define LWIP_TCP                        1
#define LWIP_DHCP                       0
#define LWIP_DNS                        0
#define LWIP_IGMP                       0
#define IP_REASSEMBLY                   0
#define IP_FRAG                         0
#define LWIP_SUPPORT_CUSTOM_PBUF        1   /* zero-copy receive: pbufs on the driver's buffers */
#define LWIP_DISABLE_TCP_SANITY_CHECKS  1   /* receive: custom pbufs, not PBUF_POOL (its check counts those) */

#define MEM_ALIGNMENT                   4
#define MEM_SIZE                        (PERFCMP_TCP_SEGMENTS * 4 * 1024)
#define MEMP_NUM_PBUF                   32
#define MEMP_NUM_UDP_PCB                2
#define MEMP_NUM_TCP_PCB                4
#define MEMP_NUM_TCP_PCB_LISTEN         2
#define MEMP_NUM_TCP_SEG                (8 * PERFCMP_TCP_SEGMENTS)
#define PBUF_POOL_SIZE                  8
#define PBUF_POOL_BUFSIZE               1536
#define TCP_MSS                         1460
#ifndef PERFCMP_TCP_SEGMENTS
#define PERFCMP_TCP_SEGMENTS            4   /* the rto5s default (tcp_rx/tx_segments) */
#endif
#define TCP_WND                         (PERFCMP_TCP_SEGMENTS * TCP_MSS)
#define TCP_SND_BUF                     (PERFCMP_TCP_SEGMENTS * TCP_MSS)
#define TCP_SND_QUEUELEN                (4 * TCP_SND_BUF / TCP_MSS)
#define TCP_QUEUE_OOSEQ                 0
#define LWIP_TCP_SACK_OUT               0

#define LWIP_STATS                      0
#define LWIP_NOASSERT                   1
#define LWIP_NETIF_STATUS_CALLBACK      0
#define LWIP_NETIF_LINK_CALLBACK        0
#define LWIP_TIMERS                     1

#ifdef __cplusplus
extern "C"
#endif
unsigned int perfcmp_lwip_rand(void);
#define LWIP_RAND()                     perfcmp_lwip_rand()

#endif
