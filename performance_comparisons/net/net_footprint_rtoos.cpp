// SPDX-License-Identifier: MIT
//
// IP stack footprint, rtoos: the feature set of net_footprint_lwip.c on the same chip and
// compiler. One Ethernet interface (a driver that drops every frame: no MAC driver in either
// image), ARP, IPv4, ICMP echo, UDP, TCP, DHCP client, DNS resolver, mDNS responder, SNTP
// client, a TCP echo server (4 connections) and a UDP port with a receive handler.
// 16 packet buffers of 1536 bytes in both images.
//
// The console ends with "SIZE RESULT: PASS" after a few passes of the network loop.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "board/fcu.hpp"
#include "rtos/net/dhcp.hpp"
#include "rtos/net/dns_resolver.hpp"
#include "rtos/net/mdns.hpp"
#include "rtos/net/packet.hpp"
#include "rtos/net/service.hpp"
#include "rtos/net/sntp.hpp"
#include "rtos/net/stack.hpp"
#include "rtos/net/tcp_server.hpp"
#include "board/chip.hpp"  // RTOS_DMA_BUFFER


namespace {

namespace net = rtos::net;

struct NetConfig : net::DefaultStackConfig {
    static constexpr std::size_t interfaces = 1;
    static constexpr std::size_t udp_sockets = 5;  // DHCP, DNS, mDNS, SNTP, echo
    static constexpr std::size_t tcp_connections = 4;
    static constexpr std::size_t tcp_listeners = 1;
    static constexpr std::size_t rx_reserve = 4;
};
using Pool = net::PacketPool<16>;
using Stack = net::Stack<Pool, NetConfig>;

/// Ethernet without hardware: everything sent is dropped, nothing is received.
struct NullDriver {
    std::uint32_t sent = 0;
    net::MacAddress mac() const noexcept { return net::MacAddress::from(0x02, 0x00, 0x00, 0x00, 0x00, 0x01); }
    bool link_up() const noexcept { return true; }
    bool transmit(net::PacketRef) noexcept {
        ++sent;
        return true;
    }
    net::PacketRef receive() noexcept { return {}; }
};

/// TCP echo (port 7).
struct EchoSession {
    bool done = false;
    bool open(Stack::TcpConnection&, std::uint32_t) noexcept {
        done = false;
        return true;
    }
    void pump(Stack::TcpConnection& c, std::uint32_t, bool) noexcept {
        std::array<std::byte, 256> buf{};
        if (const std::size_t n = c.read(buf); n != 0) {
            (void)c.write({buf.data(), n});
        }
    }
    void closed() noexcept { done = true; }
    [[nodiscard]] bool finished() const noexcept { return done; }
    [[nodiscard]] bool evictable() const noexcept { return false; }
    [[nodiscard]] std::uint32_t deadline() const noexcept { return 0; }
};

RTOS_DMA_BUFFER Pool pool;
NullDriver driver;
Stack stack{pool};
net::NetRuntime<Stack> runtime{stack};
net::DhcpClient<Stack> dhcp{stack, 0, "fcu", {}};
net::DnsResolver<Stack> dns{stack};
net::MdnsResponder<Stack> mdns{stack, "fcu"};
net::SntpClient<Stack> sntp{stack, net::Ipv4Address::any(), 123, 60'000};
net::TcpServer<Stack, EchoSession, 4> echo{stack};

volatile std::uint32_t datagrams = 0;
void on_datagram(void*, const net::UdpDatagram&) noexcept { datagrams = datagrams + 1; }
const net::UdpHandler udp_handler{nullptr, &on_datagram};

void on_resolved(void*, std::string_view, std::optional<net::Ipv4Address>) noexcept {}

}  // namespace

int main() {
    board::init();
    board::print("\nrtoos IP stack footprint (STM32H563 / Factory Control Unit)\n");
    (void)stack.attach(driver);
    (void)dhcp.start();
    (void)mdns.start();
    (void)sntp.start();
    (void)echo.listen(7);
    (void)stack.udp_bind(9, udp_handler);
    (void)dns.resolve("pool.ntp.org", &on_resolved, nullptr);
    runtime.add(dhcp, "dhcp");
    runtime.add(dns, "dns");
    runtime.add(mdns, "mdns");
    runtime.add(sntp, "sntp");
    runtime.add(echo, "echo");
    for (std::uint32_t now = 0; now < 5000; now += 10) {
        (void)runtime.run_once(now);
    }
    board::print(driver.sent != 0 ? "SIZE RESULT: PASS\n" : "SIZE RESULT: FAIL (nothing sent)\n");
    board::flush();
    for (;;) {
    }
}

// no kernel in this image (the lwIP one runs NO_SYS too); at the end: GCC names the static
// initializer after the first function, and tools/check_vectors.py would take it for a handler
extern "C" {
// no kernel in this image (the lwIP one runs NO_SYS too)
void SVC_Handler() noexcept {}
void PendSV_Handler() noexcept {}
void SysTick_Handler() noexcept {}
}
