/* SPDX-License-Identifier: MIT
 *
 * lwIP configuration of the IP stack comparison (performance_comparisons/net): the feature set
 * of net_footprint_rto5s.cpp - one Ethernet interface, ARP, IPv4, ICMP, UDP, TCP (4 connections,
 * 1 listener, MSS 1460), DHCP client with address conflict detection (rto5s probes every address,
 * RFC 5227), DNS, IGMP + mDNS responder, SNTP. NO_SYS raw API (rto5s: one network thread, no
 * locks), 16 pool buffers of 1536 bytes, no statistics, no debug output, no IP fragmentation
 * (rto5s neither reassembles nor fragments).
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
#define LWIP_DHCP                       1
#define LWIP_ACD                        1
#define LWIP_AUTOIP                     0
#define LWIP_IGMP                       1
#define LWIP_DNS                        1
#define DNS_TABLE_SIZE                  4
#define LWIP_NUM_NETIF_CLIENT_DATA      1   /* mDNS */
#define LWIP_MDNS_RESPONDER             1
#define MDNS_MAX_SERVICES               1
#define SNTP_SERVER_DNS                 1
#define IP_REASSEMBLY                   0
#define IP_FRAG                         0
#define LWIP_NETIF_HOSTNAME             1

#define MEM_ALIGNMENT                   4
#define MEM_SIZE                        (6 * 1024)   /* TCP transmit data (rto5s: from the pool) */
#define MEMP_NUM_PBUF                   8
#define MEMP_NUM_UDP_PCB                5           /* DHCP, DNS, mDNS, SNTP, echo */
#define MEMP_NUM_TCP_PCB                4
#define MEMP_NUM_TCP_PCB_LISTEN         1
#define MEMP_NUM_TCP_SEG                16
#define PBUF_POOL_SIZE                  16
#define PBUF_POOL_BUFSIZE               1536
#define TCP_MSS                         1460
#define TCP_SND_BUF                     (2 * TCP_MSS)
#define TCP_WND                         (4 * TCP_MSS)
#define TCP_QUEUE_OOSEQ                 0

#define LWIP_STATS                      0
#define LWIP_NETIF_STATUS_CALLBACK      0
#define LWIP_NETIF_LINK_CALLBACK        0
#define CHECKSUM_GEN_IP                 1
#define CHECKSUM_CHECK_IP               1
#define LWIP_TIMERS                     1
#define MEMP_NUM_SYS_TIMEOUT            (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 6)  /* mDNS, SNTP */

#ifdef __cplusplus
extern "C"
#endif
unsigned int perfcmp_lwip_rand(void);
#define LWIP_RAND()                     perfcmp_lwip_rand()

#endif
