/* SPDX-License-Identifier: MIT
 *
 * IP stack footprint, lwIP (NO_SYS, raw API): the application of net_footprint_rtoos.cpp - one
 * Ethernet interface whose driver drops every frame, DHCP client, DNS query, mDNS responder,
 * SNTP client, a TCP echo server (port 7) and a UDP port with a receive callback. Configuration:
 * lwip/lwipopts.h. The console ends with "SIZE RESULT: PASS" after the same 5 s of timers.
 */
#include <string.h>

#include "lwip/apps/mdns.h"
#include "lwip/apps/sntp.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/etharp.h"
#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/tcp.h"
#include "lwip/timeouts.h"
#include "lwip/udp.h"
#include "netif/ethernet.h"

/* board console (boards/fcu, C++ with C linkage wrappers in net_footprint_lwip_board.cpp) */
void perfcmp_print(const char* text);

/* no kernel in this image */
void SVC_Handler(void) {}
void PendSV_Handler(void) {}
void SysTick_Handler(void) {}

static u32_t now_ms;
u32_t sys_now(void) { return now_ms; }

unsigned int perfcmp_lwip_rand(void) {
    static unsigned int x = 2463534242u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}

void perfcmp_lwip_assert(const char* msg) {
    perfcmp_print("lwIP assert: ");
    perfcmp_print(msg);
    perfcmp_print("\nSIZE RESULT: FAIL\n");
    for (;;) {
    }
}

static struct netif eth;
static volatile unsigned frames_sent;

static err_t null_linkoutput(struct netif* netif, struct pbuf* p) {
    (void)netif;
    (void)p;
    frames_sent = frames_sent + 1;
    return ERR_OK;
}

static err_t null_netif_init(struct netif* netif) {
    netif->name[0] = 'e';
    netif->name[1] = 't';
    netif->mtu = 1500;
    netif->hwaddr_len = 6;
    static const u8_t mac[6] = {0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
    memcpy(netif->hwaddr, mac, 6);
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET | NETIF_FLAG_IGMP;
    netif->output = etharp_output;
    netif->linkoutput = null_linkoutput;
    return ERR_OK;
}

/* TCP echo (port 7) */
static err_t echo_recv(void* arg, struct tcp_pcb* pcb, struct pbuf* p, err_t err) {
    (void)arg;
    (void)err;
    if (p == NULL) {
        tcp_close(pcb);
        return ERR_OK;
    }
    for (struct pbuf* q = p; q != NULL; q = q->next) {
        tcp_write(pcb, q->payload, q->len, TCP_WRITE_FLAG_COPY);
    }
    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);
    return tcp_output(pcb);
}

static err_t echo_accept(void* arg, struct tcp_pcb* pcb, err_t err) {
    (void)arg;
    (void)err;
    tcp_recv(pcb, echo_recv);
    return ERR_OK;
}

static volatile unsigned datagrams;
static void udp_received(void* arg, struct udp_pcb* pcb, struct pbuf* p, const ip_addr_t* addr, u16_t port) {
    (void)arg;
    (void)pcb;
    (void)addr;
    (void)port;
    datagrams = datagrams + 1;
    pbuf_free(p);
}

static void on_resolved(const char* name, const ip_addr_t* addr, void* arg) {
    (void)name;
    (void)addr;
    (void)arg;
}

void perfcmp_lwip_main(void) {
    perfcmp_print("\nlwIP " LWIP_VERSION_STRING " IP stack footprint (STM32H563 / Factory Control Unit)\n");
    lwip_init();
    netif_add(&eth, NULL, NULL, NULL, NULL, null_netif_init, ethernet_input);
    netif_set_default(&eth);
    netif_set_hostname(&eth, "fcu");
    netif_set_up(&eth);
    netif_set_link_up(&eth);
    dhcp_start(&eth);
    mdns_resp_init();
    mdns_resp_add_netif(&eth, "fcu");
    sntp_setoperatingmode(SNTP_OPMODE_POLL);
    sntp_setservername(0, "pool.ntp.org");
    sntp_init();

    struct tcp_pcb* listener = tcp_new();
    tcp_bind(listener, IP_ADDR_ANY, 7);
    listener = tcp_listen(listener);
    tcp_accept(listener, echo_accept);

    struct udp_pcb* udp = udp_new();
    udp_bind(udp, IP_ADDR_ANY, 9);
    udp_recv(udp, udp_received, NULL);

    ip_addr_t resolved;
    dns_gethostbyname("pool.ntp.org", &resolved, on_resolved, NULL);

    for (now_ms = 0; now_ms < 5000; now_ms += 10) {
        sys_check_timeouts();
    }
    perfcmp_print(frames_sent != 0 ? "SIZE RESULT: PASS\n" : "SIZE RESULT: FAIL (nothing sent)\n");
    for (;;) {
    }
}
