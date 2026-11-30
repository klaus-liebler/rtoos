// SPDX-License-Identifier: MIT
//
// The full OPC UA namespace 0 (Opc.Ua.NodeSet2.xml: 5477 nodes) in the rto5s address space, as
// the server uses it: compact constexpr tables in flash (rtos/opcua/ns0_full.hpp), the live
// Server variables as Node entries in front. open62541 builds the same namespace in its heap at
// start-up (UA_NAMESPACE_ZERO=FULL, perfcmp_open62541_FULL).
//
// Measured with DWT_CYCCNT on the board (real cycles on the NUCLEO-H743ZI):
//   FindNode  for every node id of namespace 0 in turn (average, worst): the Node entries
//             (linear) and then the tables (binary search)
//   read      the Read service's attribute path (ReadAttribute, BrowseName) of the same nodes
//   browse    every reference of a node in both directions (ForEachReference): forward from the
//             table sorted by source, inverse through the index sorted by target
// The console ends with "NS0 RESULT: PASS".
#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "board/fcu.hpp"
#include "rtos/opcua/ns0_base.hpp"
#include "rtos/opcua/ns0_full.hpp"
#include "rtos/opcua/services.hpp"
#include "rtos/port/cortex_m/cycle_counter.hpp"

using rtos::port::cortex_m::CycleCounter;
namespace ua = rtos::opcua;

namespace {

static_assert(ua::NodesReplaceNs0Consistently(ua::kNs0LiveNodes, &ua::kNs0Full));
constexpr ua::AddressSpace space(ua::kNs0LiveNodes, {}, &ua::kNs0Full);

struct Stats {
    std::uint64_t total = 0;
    std::uint32_t worst = 0;
    void add(std::uint32_t dt) {
        total += dt;
        worst = std::max(worst, dt);
    }
};

void print_line(const char* what, std::uint32_t value, const char* unit) {
    board::print("NS0 ");
    board::print(what);
    board::print(": ");
    board::print_dec(value);
    board::print(unit);
    board::print("\n");
}

void print_stats(const char* what, const Stats& s, std::size_t n) {
    board::print("NS0 ");
    board::print(what);
    board::print(": average ");
    board::print_dec(static_cast<std::uint32_t>(s.total / n));
    board::print(", worst ");
    board::print_dec(s.worst);
    board::print(" cycles\n");
}

}  // namespace

int main() {
    board::init();
    CycleCounter::enable();
    board::print("\nrto5s full namespace 0\n");
    const ua::CompactNs0& t = ua::kNs0Full;
    print_line("nodes", t.nodes.size(), "");
    print_line("references", t.references.size(), "");
    print_line("node table", t.nodes.size_bytes(), " B flash");
    print_line("reference table", t.references.size_bytes(), " B flash");
    print_line("inverse index", t.inverse.size_bytes(), " B flash");
    print_line("string pool", sizeof ua::ns0_full_detail::kStrings, " B flash");
    print_line("RAM for the address space", 0, " B");

    bool ok = true;
    Stats lookup, read;
    const ua::ServiceContext ctx{space, true};
    for (const ua::CompactNode& n : t.nodes) {
        ua::NodeId id(0, n.id);
        std::uint32_t t0 = CycleCounter::now();
        // keep the work between the two reads of the counter
        asm volatile("" : : "r"(&id) : "memory");
        const ua::NodeRef found = space.FindNode(id);
        asm volatile("" : : "r"(&found) : "memory");
        lookup.add(CycleCounter::now() - t0);
        ok = ok && found && found.nodeId() == id;

        t0 = CycleCounter::now();
        asm volatile("" : : "r"(&id) : "memory");
        const ua::AttributeValue v = ua::ReadAttribute(ctx, id, static_cast<ua::UInt32>(ua::ns0::AttributeId::BrowseName));
        asm volatile("" : : "r"(&v) : "memory");
        read.add(CycleCounter::now() - t0);
        ok = ok && ua::IsGood(v.status);
    }
    print_stats("FindNode", lookup, t.nodes.size());
    print_stats("ReadAttribute BrowseName", read, t.nodes.size());
    ok = ok && !space.FindNode(ua::NodeId(0, 0xFFF0));

    struct Case {
        const char* name;
        std::uint32_t id;
    };
    for (const Case c : {Case{"Objects (i=85)", ua::ns0::ObjectsFolder}, Case{"Server (i=2253)", ua::ns0::Server},
                         Case{"BaseDataType (i=24)", ua::ns0::DataType_BaseDataType}}) {
        ua::NodeId id(0, c.id);
        std::uint32_t count[2] = {0, 0};
        std::uint32_t cycles[2] = {0, 0};
        for (int forward = 1; forward >= 0; --forward) {
            std::uint32_t sum = 0;
            const std::uint32_t t0 = CycleCounter::now();
            asm volatile("" : : "r"(&id) : "memory");
            space.ForEachReference(id, forward != 0, [&](const ua::ReferenceEntry& r) {
                sum += r.targetId.numeric ^ r.referenceTypeId.numeric;  // what Browse encodes
                ++count[forward];
            });
            asm volatile("" : : "r"(sum) : "memory");
            cycles[forward] = CycleCounter::now() - t0;
        }
        board::print("NS0 browse ");
        board::print(c.name);
        board::print(": ");
        board::print_dec(count[1]);
        board::print(" forward in ");
        board::print_dec(cycles[1]);
        board::print(" cycles, ");
        board::print_dec(count[0]);
        board::print(" inverse in ");
        board::print_dec(cycles[0]);
        board::print(" cycles\n");
        ok = ok && count[0] + count[1] > 0;
    }
    board::print(ok ? "NS0 RESULT: PASS\n" : "NS0 RESULT: FAIL\n");
    board::flush();
    for (;;) {
    }
}

// no kernel in this image
extern "C" {
void SVC_Handler() {}
void PendSV_Handler() {}
void SysTick_Handler() {}
}
