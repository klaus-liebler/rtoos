#pragma once
// The namespace 0 skeleton every address space of this server starts with (Root, Objects,
// Server/ServerStatus, the reference, object, variable and data types its nodes use) -- the
// fixed part of the FCU's generated address space (GeneratedOpcUa, UniversalRegisterAccess).
// An application joins its own nodes and references onto it at compile time:
//
//   constexpr auto kNodes = opcua::JoinNodes(opcua::kBaseNodes, myNodes);
//   constexpr auto kReferences = opcua::JoinReferences(opcua::kBaseReferences, myReferences);
//   static_assert(opcua::AllReferencesResolve(kNodes, kReferences));
//   constexpr opcua::AddressSpace space(kNodes, kReferences);
//
// Application objects are organized under Objects (ns0::ObjectsFolder).
//
// The full namespace 0 of the specification (5477 nodes, ns0_full.hpp) instead, as compact tables
// in flash: the live Server variables first, then the application's nodes; the references
// between namespace-0 nodes come from the tables (both directions), so kBaseReferences stays out:
//
//   constexpr auto kNodes = opcua::JoinNodes(opcua::kNs0LiveNodes, myNodes);
//   static_assert(opcua::AllReferencesResolve(kNodes, myReferences, &opcua::kNs0Full));
//   static_assert(opcua::NodesReplaceNs0Consistently(kNodes, &opcua::kNs0Full));
//   static_assert(opcua::NoReferenceRepeatsNs0(myReferences, &opcua::kNs0Full));
//   constexpr opcua::AddressSpace space(kNodes, myReferences, &opcua::kNs0Full);
#include <algorithm>
#include <array>
#include <cstddef>

#include "rtos/opcua/address_space.hpp"
#include "rtos/opcua/application.hpp"
#include "rtos/opcua/clock.hpp"

namespace rtos::opcua {

namespace detail {
template <class T, std::size_t A, std::size_t B>
constexpr std::array<T, A + B> Join(const std::array<T, A> &a, const std::array<T, B> &b) {
    std::array<T, A + B> out{};
    std::copy(a.begin(), a.end(), out.begin());
    std::copy(b.begin(), b.end(), out.begin() + A);
    return out;
}
} // namespace detail

template <std::size_t A, std::size_t B>
constexpr std::array<Node, A + B> JoinNodes(const std::array<Node, A> &a, const std::array<Node, B> &b) {
    return detail::Join(a, b);
}
template <std::size_t A, std::size_t B>
constexpr std::array<ReferenceEntry, A + B> JoinReferences(const std::array<ReferenceEntry, A> &a,
                                                           const std::array<ReferenceEntry, B> &b) {
    return detail::Join(a, b);
}

namespace detail {
inline Variant ReadCurrentTime(void *) { return Variant::Of(DateTimeValue{Now()}); }
} // namespace detail

// The namespace-0 variables whose values the server supplies (Server object). Also the Node
// entries an address space with the compact namespace 0 (ns0_full.hpp) puts first: they replace
// the compact nodes of these ids, which carry no values.
inline constexpr std::array kNs0LiveNodes = {
    Node{.nodeId = NodeId(0, ns0::Server_ServerStatus), .nodeClass = NodeClass::Variable,
         .browseName = QualifiedName(0, "ServerStatus"), .displayName = LocalizedText("en-US", "ServerStatus"),
         .dataType = NodeId(0, ns0::ServerStatusDataType), .accessLevel = ns0::ACCESS_LEVEL_CURRENT_READ},
    Node{.nodeId = NodeId(0, ns0::Server_ServerStatus_State), .nodeClass = NodeClass::Variable,
         .browseName = QualifiedName(0, "State"), .displayName = LocalizedText("en-US", "State"),
         .dataType = NodeId(0, ns0::DataType_ServerState), .accessLevel = ns0::ACCESS_LEVEL_CURRENT_READ,
         .staticValue = Variant::Of(static_cast<Int32>(ns0::ServerState_Running))},
    Node{.nodeId = NodeId(0, ns0::Server_ServerStatus_SecondsTillShutdown), .nodeClass = NodeClass::Variable,
         .browseName = QualifiedName(0, "SecondsTillShutdown"), .displayName = LocalizedText("en-US", "SecondsTillShutdown"),
         .dataType = NodeId(0, ns0::DataType_UInt32), .accessLevel = ns0::ACCESS_LEVEL_CURRENT_READ,
         .staticValue = Variant::Of(static_cast<UInt32>(0))},
    Node{.nodeId = NodeId(0, ns0::Server_ServerStatus_ShutdownReason), .nodeClass = NodeClass::Variable,
         .browseName = QualifiedName(0, "ShutdownReason"), .displayName = LocalizedText("en-US", "ShutdownReason"),
         .dataType = NodeId(0, ns0::DataType_LocalizedText), .accessLevel = ns0::ACCESS_LEVEL_CURRENT_READ,
         .staticValue = Variant::Of(LocalizedText("en-US", ""))},
    Node{.nodeId = NodeId(0, ns0::Server_NamespaceArray), .nodeClass = NodeClass::Variable,
         .browseName = QualifiedName(0, "NamespaceArray"), .displayName = LocalizedText("en-US", "NamespaceArray"),
         .dataType = NodeId(0, ns0::DataType_String), .accessLevel = ns0::ACCESS_LEVEL_CURRENT_READ,
         .readCallback = &ReadNamespaceArray, .valueRank = 1},
    Node{.nodeId = NodeId(0, ns0::Server_ServerArray), .nodeClass = NodeClass::Variable,
         .browseName = QualifiedName(0, "ServerArray"), .displayName = LocalizedText("en-US", "ServerArray"),
         .dataType = NodeId(0, ns0::DataType_String), .accessLevel = ns0::ACCESS_LEVEL_CURRENT_READ,
         .readCallback = &ReadServerArray, .valueRank = 1},
    Node{.nodeId = NodeId(0, ns0::Server_ServerStatus_CurrentTime), .nodeClass = NodeClass::Variable,
         .browseName = QualifiedName(0, "CurrentTime"), .displayName = LocalizedText("en-US", "CurrentTime"),
         .dataType = NodeId(0, ns0::DataType_UtcTime), .accessLevel = ns0::ACCESS_LEVEL_CURRENT_READ,
         .readCallback = &detail::ReadCurrentTime},
};

// The rest of the namespace-0 skeleton (structure and types).
inline constexpr std::array kBaseStructureNodes = {
    Node{.nodeId = NodeId(0, ns0::RootFolder), .nodeClass = NodeClass::Object,
         .browseName = QualifiedName(0, "Root"), .displayName = LocalizedText("en-US", "Root")},
    Node{.nodeId = NodeId(0, ns0::ObjectsFolder), .nodeClass = NodeClass::Object,
         .browseName = QualifiedName(0, "Objects"), .displayName = LocalizedText("en-US", "Objects")},
    Node{.nodeId = NodeId(0, ns0::Organizes), .nodeClass = NodeClass::ReferenceType,
         .browseName = QualifiedName(0, "Organizes"), .displayName = LocalizedText("en-US", "Organizes"),
         .inverseName = LocalizedText("en-US", "OrganizedBy")},
    Node{.nodeId = NodeId(0, ns0::HasComponent), .nodeClass = NodeClass::ReferenceType,
         .browseName = QualifiedName(0, "HasComponent"), .displayName = LocalizedText("en-US", "HasComponent"),
         .inverseName = LocalizedText("en-US", "ComponentOf")},
    Node{.nodeId = NodeId(0, ns0::HasTypeDefinition), .nodeClass = NodeClass::ReferenceType,
         .browseName = QualifiedName(0, "HasTypeDefinition"), .displayName = LocalizedText("en-US", "HasTypeDefinition"),
         .inverseName = LocalizedText("en-US", "TypeDefinitionOf")},
    Node{.nodeId = NodeId(0, ns0::FolderType), .nodeClass = NodeClass::ObjectType,
         .browseName = QualifiedName(0, "FolderType"), .displayName = LocalizedText("en-US", "FolderType")},
    Node{.nodeId = NodeId(0, ns0::BaseDataVariableType), .nodeClass = NodeClass::VariableType,
         .browseName = QualifiedName(0, "BaseDataVariableType"), .displayName = LocalizedText("en-US", "BaseDataVariableType"),
         .dataType = NodeId(0, ns0::DataType_BaseDataType)},
    Node{.nodeId = NodeId(0, ns0::ServerType), .nodeClass = NodeClass::ObjectType,
         .browseName = QualifiedName(0, "ServerType"), .displayName = LocalizedText("en-US", "ServerType")},
    Node{.nodeId = NodeId(0, ns0::ServerStatusType), .nodeClass = NodeClass::VariableType,
         .browseName = QualifiedName(0, "ServerStatusType"), .displayName = LocalizedText("en-US", "ServerStatusType"),
         .dataType = NodeId(0, ns0::ServerStatusDataType)},
    Node{.nodeId = NodeId(0, ns0::ServerStatusDataType), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "ServerStatusDataType"), .displayName = LocalizedText("en-US", "ServerStatusDataType")},
    Node{.nodeId = NodeId(0, ns0::DataType_Boolean), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "Boolean"), .displayName = LocalizedText("en-US", "Boolean")},
    Node{.nodeId = NodeId(0, ns0::DataType_Int16), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "Int16"), .displayName = LocalizedText("en-US", "Int16")},
    Node{.nodeId = NodeId(0, ns0::DataType_UInt16), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "UInt16"), .displayName = LocalizedText("en-US", "UInt16")},
    Node{.nodeId = NodeId(0, ns0::DataType_Int32), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "Int32"), .displayName = LocalizedText("en-US", "Int32")},
    Node{.nodeId = NodeId(0, ns0::DataType_UInt32), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "UInt32"), .displayName = LocalizedText("en-US", "UInt32")},
    Node{.nodeId = NodeId(0, ns0::DataType_String), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "String"), .displayName = LocalizedText("en-US", "String")},
    Node{.nodeId = NodeId(0, ns0::DataType_LocalizedText), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "LocalizedText"), .displayName = LocalizedText("en-US", "LocalizedText")},
    // the DataTypes of ServerStatus.CurrentTime and .State in the specification (ns0_full.hpp)
    Node{.nodeId = NodeId(0, ns0::DataType_UtcTime), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "UtcTime"), .displayName = LocalizedText("en-US", "UtcTime")},
    Node{.nodeId = NodeId(0, ns0::DataType_Enumeration), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "Enumeration"), .displayName = LocalizedText("en-US", "Enumeration"),
         .isAbstract = true},
    Node{.nodeId = NodeId(0, ns0::DataType_ServerState), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "ServerState"), .displayName = LocalizedText("en-US", "ServerState")},
    Node{.nodeId = NodeId(0, ns0::DataType_BaseDataType), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "BaseDataType"), .displayName = LocalizedText("en-US", "BaseDataType"),
         .isAbstract = true},
    Node{.nodeId = NodeId(0, ns0::Server), .nodeClass = NodeClass::Object,
         .browseName = QualifiedName(0, "Server"), .displayName = LocalizedText("en-US", "Server")},
    Node{.nodeId = NodeId(0, ns0::References), .nodeClass = NodeClass::ReferenceType,
         .browseName = QualifiedName(0, "References"), .displayName = LocalizedText("en-US", "References"), .isAbstract = true, .symmetric = true},
    Node{.nodeId = NodeId(0, ns0::HierarchicalReferences), .nodeClass = NodeClass::ReferenceType,
         .browseName = QualifiedName(0, "HierarchicalReferences"), .displayName = LocalizedText("en-US", "HierarchicalReferences"), .isAbstract = true,
         .inverseName = LocalizedText("en-US", "InverseHierarchicalReferences")},
    Node{.nodeId = NodeId(0, ns0::NonHierarchicalReferences), .nodeClass = NodeClass::ReferenceType,
         .browseName = QualifiedName(0, "NonHierarchicalReferences"), .displayName = LocalizedText("en-US", "NonHierarchicalReferences"), .isAbstract = true, .symmetric = true},
    Node{.nodeId = NodeId(0, ns0::HasChild), .nodeClass = NodeClass::ReferenceType,
         .browseName = QualifiedName(0, "HasChild"), .displayName = LocalizedText("en-US", "HasChild"), .isAbstract = true,
         .inverseName = LocalizedText("en-US", "ChildOf")},
    Node{.nodeId = NodeId(0, ns0::Aggregates), .nodeClass = NodeClass::ReferenceType,
         .browseName = QualifiedName(0, "Aggregates"), .displayName = LocalizedText("en-US", "Aggregates"), .isAbstract = true,
         .inverseName = LocalizedText("en-US", "AggregatedBy")},
    Node{.nodeId = NodeId(0, ns0::HasSubtype), .nodeClass = NodeClass::ReferenceType,
         .browseName = QualifiedName(0, "HasSubtype"), .displayName = LocalizedText("en-US", "HasSubtype"),
         .inverseName = LocalizedText("en-US", "SubtypeOf")},
    Node{.nodeId = NodeId(0, ns0::HasProperty), .nodeClass = NodeClass::ReferenceType,
         .browseName = QualifiedName(0, "HasProperty"), .displayName = LocalizedText("en-US", "HasProperty"),
         .inverseName = LocalizedText("en-US", "PropertyOf")},
    Node{.nodeId = NodeId(0, ns0::TypesFolder), .nodeClass = NodeClass::Object,
         .browseName = QualifiedName(0, "Types"), .displayName = LocalizedText("en-US", "Types")},
    Node{.nodeId = NodeId(0, ns0::ViewsFolder), .nodeClass = NodeClass::Object,
         .browseName = QualifiedName(0, "Views"), .displayName = LocalizedText("en-US", "Views")},
    Node{.nodeId = NodeId(0, ns0::ReferenceTypesFolder), .nodeClass = NodeClass::Object,
         .browseName = QualifiedName(0, "ReferenceTypes"), .displayName = LocalizedText("en-US", "ReferenceTypes")},
    Node{.nodeId = NodeId(0, ns0::BaseObjectType), .nodeClass = NodeClass::ObjectType,
         .browseName = QualifiedName(0, "BaseObjectType"), .displayName = LocalizedText("en-US", "BaseObjectType")},
    Node{.nodeId = NodeId(0, ns0::BaseVariableType), .nodeClass = NodeClass::VariableType,
         .browseName = QualifiedName(0, "BaseVariableType"), .displayName = LocalizedText("en-US", "BaseVariableType"),
         .dataType = NodeId(0, ns0::DataType_BaseDataType), .isAbstract = true},
    Node{.nodeId = NodeId(0, ns0::PropertyType), .nodeClass = NodeClass::VariableType,
         .browseName = QualifiedName(0, "PropertyType"), .displayName = LocalizedText("en-US", "PropertyType"),
         .dataType = NodeId(0, ns0::DataType_BaseDataType)},
    Node{.nodeId = NodeId(0, ns0::DataType_Number), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "Number"), .displayName = LocalizedText("en-US", "Number"), .isAbstract = true},
    Node{.nodeId = NodeId(0, ns0::DataType_Integer), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "Integer"), .displayName = LocalizedText("en-US", "Integer"), .isAbstract = true},
    Node{.nodeId = NodeId(0, ns0::DataType_UInteger), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "UInteger"), .displayName = LocalizedText("en-US", "UInteger"), .isAbstract = true},
    Node{.nodeId = NodeId(0, ns0::DataType_Structure), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "Structure"), .displayName = LocalizedText("en-US", "Structure"), .isAbstract = true},
    Node{.nodeId = NodeId(0, ns0::DataType_SByte), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "SByte"), .displayName = LocalizedText("en-US", "SByte")},
    Node{.nodeId = NodeId(0, ns0::DataType_Byte), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "Byte"), .displayName = LocalizedText("en-US", "Byte")},
    Node{.nodeId = NodeId(0, ns0::DataType_Int64), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "Int64"), .displayName = LocalizedText("en-US", "Int64")},
    Node{.nodeId = NodeId(0, ns0::DataType_UInt64), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "UInt64"), .displayName = LocalizedText("en-US", "UInt64")},
    Node{.nodeId = NodeId(0, ns0::DataType_Float), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "Float"), .displayName = LocalizedText("en-US", "Float")},
    Node{.nodeId = NodeId(0, ns0::DataType_Double), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "Double"), .displayName = LocalizedText("en-US", "Double")},
    Node{.nodeId = NodeId(0, ns0::DataType_DateTime), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "DateTime"), .displayName = LocalizedText("en-US", "DateTime")},
    Node{.nodeId = NodeId(0, ns0::DataType_ByteString), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "ByteString"), .displayName = LocalizedText("en-US", "ByteString")},
    Node{.nodeId = NodeId(0, ns0::DataType_Guid), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "Guid"), .displayName = LocalizedText("en-US", "Guid")},
    Node{.nodeId = NodeId(0, ns0::DataType_NodeId), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "NodeId"), .displayName = LocalizedText("en-US", "NodeId")},
    Node{.nodeId = NodeId(0, ns0::DataType_StatusCode), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "StatusCode"), .displayName = LocalizedText("en-US", "StatusCode")},
    Node{.nodeId = NodeId(0, ns0::DataType_QualifiedName), .nodeClass = NodeClass::DataType,
         .browseName = QualifiedName(0, "QualifiedName"), .displayName = LocalizedText("en-US", "QualifiedName")},
};

inline constexpr auto kBaseNodes = JoinNodes(kBaseStructureNodes, kNs0LiveNodes);

inline constexpr std::array kBaseReferences = {
    ReferenceEntry{NodeId(0, ns0::RootFolder), NodeId(0, ns0::Organizes), true, NodeId(0, ns0::ObjectsFolder)},
    ReferenceEntry{NodeId(0, ns0::ObjectsFolder), NodeId(0, ns0::Organizes), false, NodeId(0, ns0::RootFolder)},
    ReferenceEntry{NodeId(0, ns0::RootFolder), NodeId(0, ns0::HasTypeDefinition), true, NodeId(0, ns0::FolderType)},
    ReferenceEntry{NodeId(0, ns0::ObjectsFolder), NodeId(0, ns0::HasTypeDefinition), true, NodeId(0, ns0::FolderType)},
    ReferenceEntry{NodeId(0, ns0::ObjectsFolder), NodeId(0, ns0::Organizes), true, NodeId(0, ns0::Server)},
    ReferenceEntry{NodeId(0, ns0::Server), NodeId(0, ns0::Organizes), false, NodeId(0, ns0::ObjectsFolder)},
    ReferenceEntry{NodeId(0, ns0::Server), NodeId(0, ns0::HasComponent), true, NodeId(0, ns0::Server_ServerStatus)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus), NodeId(0, ns0::HasComponent), false, NodeId(0, ns0::Server)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus), NodeId(0, ns0::HasTypeDefinition), true,
                   NodeId(0, ns0::ServerStatusType)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus), NodeId(0, ns0::HasComponent), true,
                   NodeId(0, ns0::Server_ServerStatus_State)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus_State), NodeId(0, ns0::HasComponent), false,
                   NodeId(0, ns0::Server_ServerStatus)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus_State), NodeId(0, ns0::HasTypeDefinition), true,
                   NodeId(0, ns0::BaseDataVariableType)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus), NodeId(0, ns0::HasComponent), true,
                   NodeId(0, ns0::Server_ServerStatus_SecondsTillShutdown)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus_SecondsTillShutdown), NodeId(0, ns0::HasComponent), false,
                   NodeId(0, ns0::Server_ServerStatus)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus_SecondsTillShutdown), NodeId(0, ns0::HasTypeDefinition), true,
                   NodeId(0, ns0::BaseDataVariableType)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus), NodeId(0, ns0::HasComponent), true,
                   NodeId(0, ns0::Server_ServerStatus_ShutdownReason)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus_ShutdownReason), NodeId(0, ns0::HasComponent), false,
                   NodeId(0, ns0::Server_ServerStatus)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus_ShutdownReason), NodeId(0, ns0::HasTypeDefinition), true,
                   NodeId(0, ns0::BaseDataVariableType)},

    ReferenceEntry{NodeId(0, ns0::References), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::HierarchicalReferences)},
    ReferenceEntry{NodeId(0, ns0::HierarchicalReferences), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::References)},
    ReferenceEntry{NodeId(0, ns0::References), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::NonHierarchicalReferences)},
    ReferenceEntry{NodeId(0, ns0::NonHierarchicalReferences), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::References)},
    ReferenceEntry{NodeId(0, ns0::HierarchicalReferences), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::HasChild)},
    ReferenceEntry{NodeId(0, ns0::HasChild), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::HierarchicalReferences)},
    ReferenceEntry{NodeId(0, ns0::HasChild), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::Aggregates)},
    ReferenceEntry{NodeId(0, ns0::Aggregates), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::HasChild)},
    ReferenceEntry{NodeId(0, ns0::HasChild), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::HasSubtype)},
    ReferenceEntry{NodeId(0, ns0::HasSubtype), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::HasChild)},
    ReferenceEntry{NodeId(0, ns0::Aggregates), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::HasProperty)},
    ReferenceEntry{NodeId(0, ns0::HasProperty), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::Aggregates)},
    ReferenceEntry{NodeId(0, ns0::HierarchicalReferences), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::Organizes)},
    ReferenceEntry{NodeId(0, ns0::Organizes), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::HierarchicalReferences)},
    ReferenceEntry{NodeId(0, ns0::Aggregates), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::HasComponent)},
    ReferenceEntry{NodeId(0, ns0::HasComponent), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::Aggregates)},
    ReferenceEntry{NodeId(0, ns0::NonHierarchicalReferences), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::HasTypeDefinition)},
    ReferenceEntry{NodeId(0, ns0::HasTypeDefinition), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::NonHierarchicalReferences)},
    ReferenceEntry{NodeId(0, ns0::RootFolder), NodeId(0, ns0::Organizes), true, NodeId(0, ns0::TypesFolder)},
    ReferenceEntry{NodeId(0, ns0::TypesFolder), NodeId(0, ns0::Organizes), false, NodeId(0, ns0::RootFolder)},
    ReferenceEntry{NodeId(0, ns0::TypesFolder), NodeId(0, ns0::HasTypeDefinition), true, NodeId(0, ns0::FolderType)},
    ReferenceEntry{NodeId(0, ns0::RootFolder), NodeId(0, ns0::Organizes), true, NodeId(0, ns0::ViewsFolder)},
    ReferenceEntry{NodeId(0, ns0::ViewsFolder), NodeId(0, ns0::Organizes), false, NodeId(0, ns0::RootFolder)},
    ReferenceEntry{NodeId(0, ns0::ViewsFolder), NodeId(0, ns0::HasTypeDefinition), true, NodeId(0, ns0::FolderType)},
    ReferenceEntry{NodeId(0, ns0::TypesFolder), NodeId(0, ns0::Organizes), true, NodeId(0, ns0::ReferenceTypesFolder)},
    ReferenceEntry{NodeId(0, ns0::ReferenceTypesFolder), NodeId(0, ns0::Organizes), false, NodeId(0, ns0::TypesFolder)},
    ReferenceEntry{NodeId(0, ns0::ReferenceTypesFolder), NodeId(0, ns0::HasTypeDefinition), true, NodeId(0, ns0::FolderType)},
    ReferenceEntry{NodeId(0, ns0::ReferenceTypesFolder), NodeId(0, ns0::Organizes), true, NodeId(0, ns0::References)},
    ReferenceEntry{NodeId(0, ns0::References), NodeId(0, ns0::Organizes), false, NodeId(0, ns0::ReferenceTypesFolder)},
    ReferenceEntry{NodeId(0, ns0::BaseObjectType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::FolderType)},
    ReferenceEntry{NodeId(0, ns0::FolderType), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::BaseObjectType)},
    ReferenceEntry{NodeId(0, ns0::BaseObjectType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::ServerType)},
    ReferenceEntry{NodeId(0, ns0::ServerType), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::BaseObjectType)},
    ReferenceEntry{NodeId(0, ns0::BaseVariableType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::BaseDataVariableType)},
    ReferenceEntry{NodeId(0, ns0::BaseDataVariableType), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::BaseVariableType)},
    ReferenceEntry{NodeId(0, ns0::BaseVariableType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::PropertyType)},
    ReferenceEntry{NodeId(0, ns0::PropertyType), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::BaseVariableType)},
    ReferenceEntry{NodeId(0, ns0::BaseDataVariableType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::ServerStatusType)},
    ReferenceEntry{NodeId(0, ns0::ServerStatusType), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::BaseDataVariableType)},
    ReferenceEntry{NodeId(0, ns0::Server), NodeId(0, ns0::HasTypeDefinition), true, NodeId(0, ns0::ServerType)},
    ReferenceEntry{NodeId(0, ns0::DataType_BaseDataType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_Number)},
    ReferenceEntry{NodeId(0, ns0::DataType_Number), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_BaseDataType)},
    ReferenceEntry{NodeId(0, ns0::DataType_Number), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_Integer)},
    ReferenceEntry{NodeId(0, ns0::DataType_Integer), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_Number)},
    ReferenceEntry{NodeId(0, ns0::DataType_Number), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_UInteger)},
    ReferenceEntry{NodeId(0, ns0::DataType_UInteger), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_Number)},
    ReferenceEntry{NodeId(0, ns0::DataType_BaseDataType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_Structure)},
    ReferenceEntry{NodeId(0, ns0::DataType_Structure), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_BaseDataType)},
    ReferenceEntry{NodeId(0, ns0::DataType_Integer), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_SByte)},
    ReferenceEntry{NodeId(0, ns0::DataType_SByte), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_Integer)},
    ReferenceEntry{NodeId(0, ns0::DataType_UInteger), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_Byte)},
    ReferenceEntry{NodeId(0, ns0::DataType_Byte), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_UInteger)},
    ReferenceEntry{NodeId(0, ns0::DataType_Integer), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_Int64)},
    ReferenceEntry{NodeId(0, ns0::DataType_Int64), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_Integer)},
    ReferenceEntry{NodeId(0, ns0::DataType_UInteger), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_UInt64)},
    ReferenceEntry{NodeId(0, ns0::DataType_UInt64), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_UInteger)},
    ReferenceEntry{NodeId(0, ns0::DataType_Number), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_Float)},
    ReferenceEntry{NodeId(0, ns0::DataType_Float), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_Number)},
    ReferenceEntry{NodeId(0, ns0::DataType_Number), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_Double)},
    ReferenceEntry{NodeId(0, ns0::DataType_Double), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_Number)},
    ReferenceEntry{NodeId(0, ns0::DataType_BaseDataType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_DateTime)},
    ReferenceEntry{NodeId(0, ns0::DataType_DateTime), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_BaseDataType)},
    ReferenceEntry{NodeId(0, ns0::DataType_BaseDataType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_ByteString)},
    ReferenceEntry{NodeId(0, ns0::DataType_ByteString), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_BaseDataType)},
    ReferenceEntry{NodeId(0, ns0::DataType_BaseDataType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_Guid)},
    ReferenceEntry{NodeId(0, ns0::DataType_Guid), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_BaseDataType)},
    ReferenceEntry{NodeId(0, ns0::DataType_BaseDataType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_NodeId)},
    ReferenceEntry{NodeId(0, ns0::DataType_NodeId), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_BaseDataType)},
    ReferenceEntry{NodeId(0, ns0::DataType_BaseDataType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_StatusCode)},
    ReferenceEntry{NodeId(0, ns0::DataType_StatusCode), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_BaseDataType)},
    ReferenceEntry{NodeId(0, ns0::DataType_BaseDataType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_QualifiedName)},
    ReferenceEntry{NodeId(0, ns0::DataType_QualifiedName), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_BaseDataType)},
    ReferenceEntry{NodeId(0, ns0::DataType_BaseDataType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_Boolean)},
    ReferenceEntry{NodeId(0, ns0::DataType_Boolean), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_BaseDataType)},
    ReferenceEntry{NodeId(0, ns0::DataType_Integer), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_Int16)},
    ReferenceEntry{NodeId(0, ns0::DataType_Int16), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_Integer)},
    ReferenceEntry{NodeId(0, ns0::DataType_UInteger), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_UInt16)},
    ReferenceEntry{NodeId(0, ns0::DataType_UInt16), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_UInteger)},
    ReferenceEntry{NodeId(0, ns0::DataType_Integer), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_Int32)},
    ReferenceEntry{NodeId(0, ns0::DataType_Int32), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_Integer)},
    ReferenceEntry{NodeId(0, ns0::DataType_UInteger), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_UInt32)},
    ReferenceEntry{NodeId(0, ns0::DataType_UInt32), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_UInteger)},
    ReferenceEntry{NodeId(0, ns0::DataType_BaseDataType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_String)},
    ReferenceEntry{NodeId(0, ns0::DataType_String), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_BaseDataType)},
    ReferenceEntry{NodeId(0, ns0::DataType_BaseDataType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_LocalizedText)},
    ReferenceEntry{NodeId(0, ns0::DataType_LocalizedText), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_BaseDataType)},
    ReferenceEntry{NodeId(0, ns0::DataType_DateTime), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_UtcTime)},
    ReferenceEntry{NodeId(0, ns0::DataType_UtcTime), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_DateTime)},
    ReferenceEntry{NodeId(0, ns0::DataType_BaseDataType), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_Enumeration)},
    ReferenceEntry{NodeId(0, ns0::DataType_Enumeration), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_BaseDataType)},
    ReferenceEntry{NodeId(0, ns0::DataType_Enumeration), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::DataType_ServerState)},
    ReferenceEntry{NodeId(0, ns0::DataType_ServerState), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_Enumeration)},
    ReferenceEntry{NodeId(0, ns0::DataType_Structure), NodeId(0, ns0::HasSubtype), true, NodeId(0, ns0::ServerStatusDataType)},
    ReferenceEntry{NodeId(0, ns0::ServerStatusDataType), NodeId(0, ns0::HasSubtype), false, NodeId(0, ns0::DataType_Structure)},
    ReferenceEntry{NodeId(0, ns0::Server), NodeId(0, ns0::HasProperty), true, NodeId(0, ns0::Server_NamespaceArray)},
    ReferenceEntry{NodeId(0, ns0::Server_NamespaceArray), NodeId(0, ns0::HasProperty), false, NodeId(0, ns0::Server)},
    ReferenceEntry{NodeId(0, ns0::Server_NamespaceArray), NodeId(0, ns0::HasTypeDefinition), true, NodeId(0, ns0::PropertyType)},
    ReferenceEntry{NodeId(0, ns0::Server), NodeId(0, ns0::HasProperty), true, NodeId(0, ns0::Server_ServerArray)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerArray), NodeId(0, ns0::HasProperty), false, NodeId(0, ns0::Server)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerArray), NodeId(0, ns0::HasTypeDefinition), true, NodeId(0, ns0::PropertyType)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus), NodeId(0, ns0::HasComponent), true, NodeId(0, ns0::Server_ServerStatus_CurrentTime)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus_CurrentTime), NodeId(0, ns0::HasComponent), false, NodeId(0, ns0::Server_ServerStatus)},
    ReferenceEntry{NodeId(0, ns0::Server_ServerStatus_CurrentTime), NodeId(0, ns0::HasTypeDefinition), true, NodeId(0, ns0::BaseDataVariableType)},
};

} // namespace rtos::opcua
