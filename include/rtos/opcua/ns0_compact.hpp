#pragma once
// Namespace 0 in compact constexpr tables: the full namespace of the OPC UA specification
// (Opc.Ua.NodeSet2.xml, 5000+ nodes) in flash, without RAM.
//
// The generic Node (address_space.hpp) holds every attribute any node can have, callbacks and a
// Variant included: 184 bytes on the Cortex-M. For the 5477 nodes and 13129 references of the
// full namespace 0 that would be several megabytes. Namespace 0 needs far less: its NodeIds are
// numeric and below 65536, its names are a few thousand distinct strings, its references are
// stored once (the inverse direction comes from an index), and its values are either constants
// a server may leave out or live values the application supplies anyway. So:
//
//   CompactNode       20 bytes: id, class, flags, access level, value rank, DataType, and
//                     BrowseName / DisplayName / InverseName as (offset, length) into one pool
//   CompactReference   6 bytes: source, reference type, target - sorted by source
//   inverse index      2 bytes per reference: the references sorted by target
//
// tools/gen_ns0_compact.py generates the tables (ns0_full.hpp) from the NodeSet2 file. An
// AddressSpace takes them as its namespace 0 (address_space.hpp); the application's own Node
// entries come first, so a Node with a namespace-0 NodeId replaces the compact one - that is how
// Server variables with live values (ServerStatus/CurrentTime, NamespaceArray, ...) get their
// ReadCallback (ns0_base.hpp: kNs0LiveNodes). Values of the other namespace-0 variables are not
// in the tables: they read as Good without a value.
#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>

#include "rtos/opcua/types.hpp"

namespace rtos::opcua {

/// A string in CompactNs0::strings: 20 bits offset, 12 bits length (empty: none).
struct CompactText {
    std::uint32_t offset : 20;
    std::uint32_t length : 12;
};

struct CompactNode {
    std::uint16_t id;          ///< ns=0;i=id
    std::uint8_t nodeClass;    ///< NodeClass
    std::uint8_t flags;        ///< kAbstract | kSymmetric
    std::uint8_t accessLevel;  ///< Variables: AccessLevel (NodeSet default 1, CurrentRead)
    std::int8_t valueRank;     ///< Variables and VariableTypes (NodeSet default -1, scalar)
    std::uint16_t dataType;    ///< Variables and VariableTypes: ns=0;i=dataType
    CompactText browseName;    ///< namespace 0
    CompactText displayName;   ///< no locale
    CompactText inverseName;   ///< ReferenceTypes that are not symmetric

    static constexpr std::uint8_t kAbstract = 1, kSymmetric = 2;
};
static_assert(sizeof(CompactNode) == 20);

/// One reference, stored once: source --type--> target. Browsing the target in the inverse
/// direction finds it through CompactNs0::inverse.
struct CompactReference {
    std::uint16_t source;
    std::uint16_t type;
    std::uint16_t target;
};
static_assert(sizeof(CompactReference) == 6);

struct CompactNs0 {
    std::span<const CompactNode> nodes;            ///< sorted by id
    std::span<const CompactReference> references;  ///< sorted by source
    std::span<const std::uint16_t> inverse;        ///< indices into references, sorted by target
    const char *strings;

    constexpr std::string_view Text(CompactText t) const { return {strings + t.offset, t.length}; }

    constexpr const CompactNode *Find(const NodeId &id) const {
        if(id.namespaceIndex != 0 || id.type != NodeIdType::Numeric || id.numeric > 0xFFFF) return nullptr;
        const auto it = std::ranges::lower_bound(nodes, id.numeric, {}, &CompactNode::id);
        return it != nodes.end() && it->id == id.numeric ? &*it : nullptr;
    }

    /// fn(source, type, target) for every reference of node `id` in the given direction: forward
    /// ones have `id` as source, inverse ones as target.
    template <class F>
    constexpr void ForEachReference(std::uint16_t id, bool forward, F &&fn) const {
        if(forward) {
            auto it = std::ranges::lower_bound(references, id, {}, &CompactReference::source);
            for(; it != references.end() && it->source == id; ++it) fn(*it);
            return;
        }
        const auto target = [this](std::uint16_t i) { return references[i].target; };
        auto it = std::ranges::lower_bound(inverse, id, {}, target);
        for(; it != inverse.end() && target(*it) == id; ++it) fn(references[*it]);
    }

    /// The ordering the lookups (binary searches) depend on: for a static_assert next to the
    /// generated tables. That every reference ends at a node of the table the generator checks
    /// (as a constant expression it costs more than GCC's default evaluation limit).
    constexpr bool Valid() const {
        if(!std::ranges::is_sorted(nodes, std::ranges::less{}, &CompactNode::id)) return false;
        if(std::ranges::adjacent_find(nodes, {}, &CompactNode::id) != nodes.end()) return false;
        if(!std::ranges::is_sorted(references, std::ranges::less{}, &CompactReference::source)) return false;
        if(inverse.size() != references.size()) return false;
        const auto target = [this](std::uint16_t i) { return references[i].target; };
        return std::ranges::is_sorted(inverse, std::ranges::less{}, target);
    }
};

}  // namespace rtos::opcua
