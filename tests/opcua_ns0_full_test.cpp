// SPDX-License-Identifier: MIT
//
// The full namespace 0 in compact tables (ns0_compact.hpp, ns0_full.hpp): an address space of
// the live Server variables (kNs0LiveNodes), the harness' application nodes and the 5477 nodes
// of Opc.Ua.NodeSet2.xml, through the services a client uses on it.
#include "opcua_service_harness.hpp"
#include "rtos/opcua/ns0_full.hpp"

namespace {

using namespace harness;
using A = ua::ns0::AttributeId;

constexpr ua::NodeId ns0(ua::UInt32 id) { return ua::NodeId(0, id); }
ua::UInt32 attr(A a) { return static_cast<ua::UInt32>(a); }

// The harness' application nodes without the namespace-0 references kAppReferences shares with
// the base skeleton (there are none: every one has an ns=1 end).
constexpr auto kFullNodes = ua::JoinNodes(ua::kNs0LiveNodes, kAppNodes);
static_assert(ua::AllReferencesResolve(kFullNodes, kAppReferences, &ua::kNs0Full));
static_assert(ua::AllDataTypesResolve(kFullNodes, &ua::kNs0Full));
static_assert(ua::NodesReplaceNs0Consistently(kFullNodes, &ua::kNs0Full));
static_assert(ua::NoReferenceRepeatsNs0(kAppReferences, &ua::kNs0Full));
constexpr ua::AddressSpace kFullSpace(kFullNodes, kAppReferences, &ua::kNs0Full);

// The hand-written base skeleton (ns0_base.hpp) is the specification's namespace 0: every node
// it has is the node of the same id in the NodeSet (class, BrowseName, DataType).
static_assert(ua::NodesReplaceNs0Consistently(ua::kBaseNodes, &ua::kNs0Full));
// ... and joining its references onto the compact namespace 0 is caught: they are all in there.
static_assert(!ua::NoReferenceRepeatsNs0(ua::kBaseReferences, &ua::kNs0Full));
// A replacement that is not the same node is caught too.
constexpr std::array kWrongReplacement = {
    ua::Node{.nodeId = ns0(ua::ns0::Server), .nodeClass = ua::NodeClass::Object,
             .browseName = ua::QualifiedName(0, "Srever"), .displayName = ua::LocalizedText("", "Srever")}};
static_assert(!ua::NodesReplaceNs0Consistently(kWrongReplacement, &ua::kNs0Full));

static_assert(ua::kNs0Full.nodes.size() == 5477);
static_assert(ua::kNs0Full.references.size() == 13129);

class FullNs0Test : public ServiceTest {
public:
    FullNs0Test() : ServiceTest(kFullSpace) {}
};

bool has_target(const BrowseResult& r, const ua::NodeId& target) {
    for (const Reference& ref : r.references)
        if (ref.target == target) return true;
    return false;
}

TEST_F(FullNs0Test, ReadsTheAttributesOfACompactNode) {
    const DataValue cls = read({.node = ns0(ua::ns0::Server), .attribute = attr(A::NodeClass)});
    ASSERT_EQ(cls.status, ua::StatusCode::Good);
    EXPECT_EQ(*cls.value.GetIf<ua::Int32>(), static_cast<ua::Int32>(ua::NodeClass::Object));
    const DataValue name = read({.node = ns0(ua::ns0::Server), .attribute = attr(A::BrowseName)});
    EXPECT_EQ(*name.value.GetIf<ua::QualifiedName>(), ua::QualifiedName(0, "Server"));
    const DataValue display = read({.node = ns0(ua::ns0::Server), .attribute = attr(A::DisplayName)});
    EXPECT_EQ(display.value.GetIf<ua::LocalizedText>()->text, "Server");
    // a Variable of the tables without a live value: its attributes, Good without a value
    constexpr ua::UInt32 service_level = 2267;
    const DataValue type = read({.node = ns0(service_level), .attribute = attr(A::DataType)});
    EXPECT_EQ(*type.value.GetIf<ua::NodeId>(), ns0(ua::ns0::DataType_Byte));
    const DataValue rank = read({.node = ns0(service_level), .attribute = attr(A::ValueRank)});
    EXPECT_EQ(*rank.value.GetIf<ua::Int32>(), -1);
    const DataValue value = read({.node = ns0(service_level)});
    EXPECT_EQ(value.status, ua::StatusCode::Good);
    EXPECT_FALSE(value.hasValue());
    // the server's own array variables (ValueRank 1 in the NodeSet)
    const DataValue array_rank = read({.node = ns0(ua::ns0::Server_NamespaceArray), .attribute = attr(A::ValueRank)});
    EXPECT_EQ(*array_rank.value.GetIf<ua::Int32>(), 1);
}

TEST_F(FullNs0Test, ReferenceTypesCarryTheirInverseNameAndSymmetry) {
    const DataValue inverse = read({.node = ns0(ua::ns0::HasComponent), .attribute = attr(A::InverseName)});
    EXPECT_EQ(inverse.value.GetIf<ua::LocalizedText>()->text, "ComponentOf");
    const DataValue symmetric = read({.node = ns0(ua::ns0::References), .attribute = attr(A::Symmetric)});
    EXPECT_EQ(*symmetric.value.GetIf<ua::Boolean>(), true);
    const DataValue abstract = read({.node = ns0(ua::ns0::References), .attribute = attr(A::IsAbstract)});
    EXPECT_EQ(*abstract.value.GetIf<ua::Boolean>(), true);
    // the subtype hierarchy comes from the tables
    EXPECT_TRUE(ua::IsReferenceTypeMatch(kFullSpace, ns0(ua::ns0::HasComponent),
                                         ns0(ua::ns0::HierarchicalReferences), true));
    EXPECT_FALSE(ua::IsReferenceTypeMatch(kFullSpace, ns0(ua::ns0::HasTypeDefinition),
                                          ns0(ua::ns0::HierarchicalReferences), true));
}

TEST_F(FullNs0Test, LiveNodesReplaceTheirCompactNodes) {
    // NamespaceArray and CurrentTime have a ReadCallback (kNs0LiveNodes); the tables have none
    const DataValue namespaces = read({.node = ns0(ua::ns0::Server_NamespaceArray)});
    ASSERT_TRUE(namespaces.hasValue());
    EXPECT_TRUE(namespaces.value.IsArray());  // the test decoder keeps type and form of arrays
    EXPECT_EQ(namespaces.value.TypeId(), ua::BuiltinTypeId::String);
    const DataValue now = read({.node = ns0(ua::ns0::Server_ServerStatus_CurrentTime)});
    ASSERT_TRUE(now.hasValue());
    EXPECT_NE(now.value.GetIf<ua::DateTimeValue>(), nullptr);
    const DataValue type = read({.node = ns0(ua::ns0::Server_ServerStatus_CurrentTime), .attribute = attr(A::DataType)});
    EXPECT_EQ(*type.value.GetIf<ua::NodeId>(), ns0(ua::ns0::DataType_UtcTime));
}

TEST_F(FullNs0Test, BrowsesTablesAndApplicationNodesTogether) {
    // Objects: Server from the tables, the application's nodes from its references
    const BrowseResult objects = browse({.node = ns0(ua::ns0::ObjectsFolder),
                                         .referenceType = ns0(ua::ns0::HierarchicalReferences),
                                         .includeSubtypes = true});
    ASSERT_EQ(objects.status, ua::StatusCode::Good);
    EXPECT_TRUE(has_target(objects, ns0(ua::ns0::Server)));
    EXPECT_TRUE(has_target(objects, kDevice));
    EXPECT_TRUE(has_target(objects, kAnswer));
    for (const Reference& ref : objects.references) {
        if (ref.target == ns0(ua::ns0::Server)) {
            EXPECT_EQ(ref.browseName, ua::QualifiedName(0, "Server"));
            EXPECT_EQ(ref.nodeClass, static_cast<ua::Int32>(ua::NodeClass::Object));
            EXPECT_EQ(ref.typeDefinition, ns0(ua::ns0::ServerType));
        }
    }
    // the inverse direction of a reference stored once: Server is organized by Objects
    const BrowseResult up = browse({.node = ns0(ua::ns0::Server), .direction = 1});
    ASSERT_EQ(up.status, ua::StatusCode::Good);
    ASSERT_TRUE(has_target(up, ns0(ua::ns0::ObjectsFolder)));
    for (const Reference& ref : up.references) EXPECT_FALSE(ref.forward);
}

TEST_F(FullNs0Test, ContinuationPointsHoldCompactNodes) {
    // the Server object has more references than fit two at a time
    const BrowseDescription d{.node = ns0(ua::ns0::Server)};
    const BrowseResult all = browse(d);
    ASSERT_GT(all.references.size(), 10u);
    EXPECT_TRUE(all.continuationNull);
    std::size_t total = 0;
    BrowseResult r = browse(d, 2);
    total += r.references.size();
    while (!r.continuationNull) {
        r = browse_next(r.continuation);
        ASSERT_EQ(r.status, ua::StatusCode::Good);
        total += r.references.size();
    }
    EXPECT_EQ(total, all.references.size());
}

TEST_F(FullNs0Test, TranslatesPathsThroughTheTables) {
    const PathResult r = translate(ns0(ua::ns0::RootFolder),
                                   {{.referenceType = ns0(ua::ns0::HierarchicalReferences), .includeSubtypes = true,
                                     .name = ua::QualifiedName(0, "Objects")},
                                    {.referenceType = ns0(ua::ns0::HierarchicalReferences), .includeSubtypes = true,
                                     .name = ua::QualifiedName(0, "Server")},
                                    {.referenceType = ns0(ua::ns0::HierarchicalReferences), .includeSubtypes = true,
                                     .name = ua::QualifiedName(0, "ServerStatus")},
                                    {.referenceType = ns0(ua::ns0::HierarchicalReferences), .includeSubtypes = true,
                                     .name = ua::QualifiedName(0, "CurrentTime")}});
    ASSERT_EQ(r.status, ua::StatusCode::Good);
    ASSERT_EQ(r.targets.size(), 1u);
    EXPECT_EQ(r.targets[0], ns0(ua::ns0::Server_ServerStatus_CurrentTime));
    // into the application's nodes from a namespace-0 start
    const PathResult device = translate(ns0(ua::ns0::ObjectsFolder),
                                        {{.referenceType = ns0(ua::ns0::Organizes), .name = ua::QualifiedName(1, "Device")}});
    ASSERT_EQ(device.status, ua::StatusCode::Good);
    EXPECT_EQ(device.targets.at(0), kDevice);
}

TEST_F(FullNs0Test, CompactNodesAreNotWritableAndUnknownIdsStayUnknown) {
    constexpr ua::UInt32 service_level = 2267;
    EXPECT_EQ(write({.node = ns0(service_level), .value = ua::Variant::Of(ua::Byte{1})}), ua::StatusCode::BadNotWritable);
    EXPECT_EQ(read({.node = ns0(65000)}).status, ua::StatusCode::BadNodeIdUnknown);
    EXPECT_EQ(read({.node = ns0(100000)}).status, ua::StatusCode::BadNodeIdUnknown);
    EXPECT_EQ(browse({.node = ua::NodeId(1, ua::ns0::Server)}).status, ua::StatusCode::BadNodeIdUnknown)
        << "namespace 1 is not looked up in the namespace-0 tables";
}

TEST(FullNs0Tables, EveryNodeIsFoundAndEveryReferenceBrowsesBothWays) {
    for (const ua::CompactNode& n : ua::kNs0Full.nodes) {
        const ua::NodeRef ref = kFullSpace.FindNode(ns0(n.id));
        ASSERT_TRUE(ref) << n.id;
        EXPECT_EQ(ref.nodeId(), ns0(n.id));
    }
    std::size_t forward = 0, inverse = 0;
    for (const ua::CompactNode& n : ua::kNs0Full.nodes) {
        kFullSpace.ForEachReference(ns0(n.id), true, [&](const ua::ReferenceEntry& r) {
            EXPECT_EQ(r.sourceId, ns0(n.id));
            ++forward;
        });
        kFullSpace.ForEachReference(ns0(n.id), false, [&](const ua::ReferenceEntry& r) {
            EXPECT_EQ(r.sourceId, ns0(n.id));
            EXPECT_FALSE(r.isForward);
            ++inverse;
        });
    }
    // the application's references to namespace 0 add to the tables' count (Objects -> its nodes
    // forward, the inverse ones of its nodes are not visited here: their source is in ns=1)
    std::size_t app_ns0_forward = 0;
    for (const ua::ReferenceEntry& r : kAppReferences)
        if (r.sourceId.namespaceIndex == 0 && r.isForward) ++app_ns0_forward;
    EXPECT_EQ(forward, ua::kNs0Full.references.size() + app_ns0_forward);
    EXPECT_EQ(inverse, ua::kNs0Full.references.size());
}

}  // namespace
