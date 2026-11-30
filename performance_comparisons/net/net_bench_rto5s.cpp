// SPDX-License-Identifier: MIT
//
// IP stack on the wire, rto5s: the board's Ethernet (STM32H743 ETH + LAN8742A) with the rto5s
// stack, static address 192.168.250.2/24. net_bench_lwip.cpp is the same with lwIP on the same
// driver; performance_comparisons/net_bench.py measures both from the PC (192.168.250.1):
//
//   UDP 7   echo        round-trip time
//   TCP 9   discard     receive throughput (the PC sends)
//   TCP 19  chargen     transmit throughput (the PC receives)
//   ICMP    echo        ping
//
// No kernel: the network loop polls the ETH interrupt status and runs the stack on a frame or at
// its next deadline, like a network thread woken by the ETH interrupt (the lwIP image polls the
// RX descriptors and its timeouts; both are timed the same way, net/net_load.hpp). The console prints
// "NET READY" with the address once the link is up.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "board/chip.hpp"
#include "board/fcu.hpp"
#include "net_load.hpp"
#if PERFCMP_PROFILE
#include "sampling_profiler.hpp"
#endif
#include "rtos/net/packet.hpp"
#include "rtos/net/service.hpp"
#include "rtos/net/stack.hpp"
#include "rtos/net/tcp_server.hpp"


namespace {

#ifndef PERFCMP_TCP_SEGMENTS
#define PERFCMP_TCP_SEGMENTS 4  // rto5s' default; lwip_bench/lwipopts.h has the same
#endif

namespace net = rtos::net;
using board::CycleCounter;

struct NetConfig : net::DefaultStackConfig {
    static constexpr std::size_t interfaces = 1;
    static constexpr std::size_t udp_sockets = 2;
    static constexpr std::size_t tcp_connections = 4;
    static constexpr std::size_t tcp_listeners = 2;
    static constexpr std::size_t tcp_tx_segments = PERFCMP_TCP_SEGMENTS;  // window in segments of 1460 B
    static constexpr std::size_t tcp_rx_segments = PERFCMP_TCP_SEGMENTS;
};
using Pool = net::PacketPool<16 + 2 * 2 * PERFCMP_TCP_SEGMENTS>;
using Stack = net::Stack<Pool, NetConfig>;
// TX ring: one descriptor per window segment, so that a full window never meets a full ring
using Ethernet = board::Ethernet<Pool, 8, PERFCMP_TCP_SEGMENTS < 8 ? 8 : PERFCMP_TCP_SEGMENTS>;
static_assert(Pool::capacity() >= 8 + NetConfig::rx_reserve + NetConfig::tcp_connections);

RTOS_DMA_BUFFER Pool pool;
RTOS_DMA_BUFFER Ethernet ethernet{pool, board::mac_address(), board::phy_address};
Stack stack{pool};
net::NetRuntime<Stack> runtime{stack};

constexpr net::Ipv4Config address{.address = net::Ipv4Address::from(192, 168, 250, 2),
                                  .netmask = net::Ipv4Address::from(255, 255, 255, 0),
                                  .gateway = net::Ipv4Address::from(192, 168, 250, 1)};

/// TCP 9: drop what arrives.
struct DiscardSession {
    bool done = false;
    bool open(Stack::TcpConnection&, std::uint32_t) noexcept {
        done = false;
        return true;
    }
    void pump(Stack::TcpConnection& c, std::uint32_t, bool) noexcept {
        c.consume(c.readable());  // zero copy, like lwIP's tcp_recved() + pbuf_free()
    }
    void closed() noexcept { done = true; }
    [[nodiscard]] bool finished() const noexcept { return done; }
    [[nodiscard]] bool evictable() const noexcept { return false; }
    [[nodiscard]] std::uint32_t deadline() const noexcept { return 0; }
};

/// TCP 19: send as fast as the window allows until the peer closes.
std::array<std::byte, 1460> pattern = [] {
    std::array<std::byte, 1460> p{};
    for (std::size_t i = 0; i < p.size(); ++i) {
        p[i] = static_cast<std::byte>(' ' + i % 95);
    }
    return p;
}();
struct ChargenSession {
    bool done = false;
    bool open(Stack::TcpConnection& c, std::uint32_t) noexcept {
        done = false;
        c.set_bulk(true);
        return true;
    }
    void pump(Stack::TcpConnection& c, std::uint32_t, bool) noexcept {
        std::array<std::byte, 64> sink [[indeterminate]];
        while (c.read(sink) != 0) {
        }
        while (c.write(pattern) != 0) {
        }
    }
    void closed() noexcept { done = true; }
    [[nodiscard]] bool finished() const noexcept { return done; }
    [[nodiscard]] bool evictable() const noexcept { return false; }
    [[nodiscard]] std::uint32_t deadline() const noexcept { return 0; }
};

net::TcpServer<Stack, DiscardSession, 2> discard{stack};
net::TcpServer<Stack, ChargenSession, 2> chargen{stack};

/// UDP 7: echo.
void on_echo(void*, const net::UdpDatagram& d) noexcept {
    net::PacketRef reply = stack.allocate();
    if (reply && d.payload.size() <= reply->tailroom()) {
        reply->append(d.payload);
        (void)stack.udp_send(std::move(reply), d.source, d.source_port, 7);
    }
}
const net::UdpHandler echo{nullptr, &on_echo};

std::uint32_t now_ms() noexcept {
    static std::uint64_t cycles = 0;
    static std::uint32_t last = 0;
    const std::uint32_t c = CycleCounter::now();
    cycles += c - last;
    last = c;
    return static_cast<std::uint32_t>(cycles / (board::sysclk_hz / 1000));
}

}  // namespace

int main() {
    board::init();
    CycleCounter::enable();
    board::print("\nrto5s net bench (");
    board::print(board::mcu_name);
    board::print(" / Factory Control Unit)\n");
    board::init_ethernet();
    if (!ethernet.init(board::hclk_hz)) {
        board::print("NET FAIL: ETH DMA reset timed out (no RMII reference clock?)\n");
        for (;;) {
        }
    }
    board::print("net: ETH up, waiting for the link\n");
    (void)stack.attach(ethernet);
    stack.set_config(0, address);
    (void)discard.listen(9);
    (void)chargen.listen(19);
    (void)stack.udp_bind(7, echo);
    runtime.add(discard, "discard");
    runtime.add(chargen, "chargen");
    bool link = false;
    std::uint32_t next_link = 0;
    net_load::Meter load;
    std::uint32_t wake = 0;
    for (;;) {
        const std::uint32_t now = now_ms();
        if (static_cast<std::int32_t>(now - next_link) >= 0) {
            next_link = now + 100;
            if (ethernet.poll_link() != link) {
                link = !link;
                board::print(link ? "NET READY 192.168.250.2 (rto5s)\n" : "net: link down\n");
            }
        }
        // As in a product's network thread (apps/net): run when the Ethernet signals a frame
        // (the ETH interrupt status, polled here instead of waking a thread) or the runtime's
        // next deadline has come, otherwise sleep - here: skip the pass.
        load.pass_begin();
        if (ethernet.irq() || runtime.sleep_ms(wake, now) == 0) {
            wake = runtime.run_once(now);
        }
        load.pass_end();
#if PERFCMP_PROFILE
        static bool started = false;
        if (!started && link && now > 11'000) {  // profile.py's TCP traffic runs by then
            started = true;
            profiler::start();
        }
        (void)profiler::dump_when_full();
#endif
    }
}

// no kernel in this image (at the end: GCC names the static initializer after the first function,
// and tools/check_vectors.py takes a name like _GLOBAL__sub_I_SVC_Handler for a handler)
extern "C" {
void SVC_Handler() noexcept {}
void PendSV_Handler() noexcept {}
#if !PERFCMP_PROFILE
void SysTick_Handler() noexcept {}
#endif
}
#if PERFCMP_PROFILE
PERFCMP_PROFILER_SYSTICK_HANDLER
#endif
