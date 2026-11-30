// SPDX-License-Identifier: MIT
//
// IP stack on the wire, lwIP: the services of net_bench_rto5s.cpp (UDP 7 echo, TCP 9 discard,
// TCP 19 chargen, ICMP echo, 192.168.250.2/24) with lwIP (NO_SYS, raw API, lwip_bench/lwipopts.h)
// on the same rto5s Ethernet driver and packet pool, so that only the stack differs.
//
// The glue is what a good lwIP port does: receive without copying (a custom pbuf on the driver's
// buffer, released to the pool when lwIP frees it), transmit by copying the pbuf chain into one
// driver buffer (the DMA needs the frame in the non-cacheable DMA region in one piece), chargen
// from a static pattern without copying (tcp_write without TCP_WRITE_FLAG_COPY).
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "lwip/etharp.h"
#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/tcp.h"
#include "lwip/timeouts.h"
#include "lwip/udp.h"
#include "netif/ethernet.h"

#include "board/chip.hpp"
#include "board/fcu.hpp"
#include "net_load.hpp"
#include "rtos/net/packet.hpp"


namespace {

namespace net = rtos::net;
using board::CycleCounter;
using Pool = net::PacketPool<16 + 2 * 2 * PERFCMP_TCP_SEGMENTS>;
// TX ring: one descriptor per window segment, so that a full window never meets a full ring
using Ethernet = board::Ethernet<Pool, 8, PERFCMP_TCP_SEGMENTS < 8 ? 8 : PERFCMP_TCP_SEGMENTS>;

RTOS_DMA_BUFFER Pool pool;
RTOS_DMA_BUFFER Ethernet ethernet{pool, board::mac_address(), board::phy_address};
netif eth{};

std::uint32_t now_ms() noexcept {
    static std::uint64_t cycles = 0;
    static std::uint32_t last = 0;
    const std::uint32_t c = CycleCounter::now();
    cycles += c - last;
    last = c;
    return static_cast<std::uint32_t>(cycles / (board::sysclk_hz / 1000));
}

// ---- receive: pbufs on the driver's buffers ---------------------------------------------------

struct RxPbuf {
    pbuf_custom custom{};
    net::PacketRef frame;
    bool used = false;
};
std::array<RxPbuf, 32> rx_pbufs;

void free_rx_pbuf(pbuf* p) {
    auto* slot = reinterpret_cast<RxPbuf*>(p);  // custom is the first member
    slot->frame.reset();
    slot->used = false;
}

void poll_receive() {
    for (;;) {
        net::PacketRef frame = ethernet.receive();
        if (!frame) {
            return;
        }
        RxPbuf* slot = nullptr;
        for (RxPbuf& s : rx_pbufs) {
            if (!s.used) {
                slot = &s;
                break;
            }
        }
        if (slot == nullptr) {
            continue;  // drop
        }
        slot->used = true;
        slot->custom.custom_free_function = &free_rx_pbuf;
        const auto length = static_cast<u16_t>(frame->size());
        void* payload = frame->data();
        slot->frame = std::move(frame);
        pbuf* p = pbuf_alloced_custom(PBUF_RAW, length, PBUF_REF, &slot->custom, payload, length);
        if (eth.input(p, &eth) != ERR_OK) {
            pbuf_free(p);
        }
    }
}

// ---- transmit: one driver buffer per frame -----------------------------------------------------

err_t link_output(netif*, pbuf* p) {
    net::PacketRef frame = pool.allocate(0);
    if (!frame) {
        return ERR_MEM;
    }
    std::byte* data = frame->append(p->tot_len);
    pbuf_copy_partial(p, data, p->tot_len, 0);
    return ethernet.transmit(std::move(frame)) ? ERR_OK : ERR_IF;
}

err_t netif_setup(netif* n) {
    n->name[0] = 'e';
    n->name[1] = 't';
    n->mtu = 1500;
    n->hwaddr_len = 6;
    const auto mac = ethernet.mac();
    std::memcpy(n->hwaddr, mac.octets.data(), 6);
    n->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    n->output = etharp_output;
    n->linkoutput = link_output;
    return ERR_OK;
}

// ---- services --------------------------------------------------------------------------------

err_t discard_recv(void*, tcp_pcb* pcb, pbuf* p, err_t) {
    if (p == nullptr) {
        tcp_close(pcb);
        return ERR_OK;
    }
    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);
    return ERR_OK;
}
err_t discard_accept(void*, tcp_pcb* pcb, err_t) {
    tcp_recv(pcb, discard_recv);
    return ERR_OK;
}

const std::array<char, 1460> pattern = [] {
    std::array<char, 1460> p{};
    for (std::size_t i = 0; i < p.size(); ++i) {
        p[i] = static_cast<char>(' ' + i % 95);
    }
    return p;
}();
void chargen_fill(tcp_pcb* pcb) {
    while (tcp_sndbuf(pcb) >= pattern.size() && tcp_sndqueuelen(pcb) < TCP_SND_QUEUELEN) {
        if (tcp_write(pcb, pattern.data(), pattern.size(), 0) != ERR_OK) {
            break;
        }
    }
    tcp_output(pcb);
}
err_t chargen_sent(void*, tcp_pcb* pcb, u16_t) {
    chargen_fill(pcb);
    return ERR_OK;
}
err_t chargen_recv(void*, tcp_pcb* pcb, pbuf* p, err_t) {
    if (p == nullptr) {
        tcp_close(pcb);
        return ERR_OK;
    }
    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);
    return ERR_OK;
}
err_t chargen_accept(void*, tcp_pcb* pcb, err_t) {
    tcp_sent(pcb, chargen_sent);
    tcp_recv(pcb, chargen_recv);
    chargen_fill(pcb);
    return ERR_OK;
}

void echo_recv(void*, udp_pcb* pcb, pbuf* p, const ip_addr_t* addr, u16_t port) {
    udp_sendto(pcb, p, addr, port);
    pbuf_free(p);
}

}  // namespace

extern "C" {
u32_t sys_now(void) { return now_ms(); }
unsigned int perfcmp_lwip_rand(void) { return CycleCounter::now() * 2654435761u; }
void perfcmp_lwip_assert(const char*) {}
}

int main() {
    board::init();
    CycleCounter::enable();
    board::print("\nlwIP " LWIP_VERSION_STRING " net bench (");
    board::print(board::mcu_name);
    board::print(" / Factory Control Unit)\n");
    board::init_ethernet();
    if (!ethernet.init(board::hclk_hz)) {
        board::print("NET FAIL: ETH DMA reset timed out (no RMII reference clock?)\n");
        for (;;) {
        }
    }
    lwip_init();
    ip4_addr_t address, netmask, gateway;
    IP4_ADDR(&address, 192, 168, 250, 2);
    IP4_ADDR(&netmask, 255, 255, 255, 0);
    IP4_ADDR(&gateway, 192, 168, 250, 1);
    netif_add(&eth, &address, &netmask, &gateway, nullptr, netif_setup, ethernet_input);
    netif_set_default(&eth);
    netif_set_up(&eth);

    tcp_pcb* d = tcp_new();
    tcp_bind(d, IP_ADDR_ANY, 9);
    d = tcp_listen(d);
    tcp_accept(d, discard_accept);
    tcp_pcb* c = tcp_new();
    tcp_bind(c, IP_ADDR_ANY, 19);
    c = tcp_listen(c);
    tcp_accept(c, chargen_accept);
    udp_pcb* u = udp_new();
    udp_bind(u, IP_ADDR_ANY, 7);
    udp_recv(u, echo_recv, nullptr);

    bool link = false;
    std::uint32_t next_link = 0;
    net_load::Meter load;
    for (;;) {
        const std::uint32_t now = now_ms();
        if (static_cast<std::int32_t>(now - next_link) >= 0) {
            next_link = now + 100;
            if (ethernet.poll_link() != link) {
                link = !link;
                if (link) {
                    netif_set_link_up(&eth);
                    board::print("NET READY 192.168.250.2 (lwIP)\n");
                } else {
                    netif_set_link_down(&eth);
                }
            }
        }
        load.pass_begin();
        poll_receive();
        sys_check_timeouts();
        load.pass_end();
    }
}

// no kernel in this image (at the end: GCC names the static initializer after the first function,
// and tools/check_vectors.py takes a name like _GLOBAL__sub_I_SVC_Handler for a handler)
extern "C" {
void SVC_Handler() noexcept {}
void PendSV_Handler() noexcept {}
void SysTick_Handler() noexcept {}
}
