#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generate the full OPC UA namespace 0 as compact constexpr tables (rtos/opcua/ns0_compact.hpp).

    python tools/gen_ns0_compact.py <Opc.Ua.NodeSet2.xml> include/rtos/opcua/ns0_full.hpp

Input: the namespace-0 NodeSet of the OPC Foundation (github.com/OPCFoundation/UA-Nodeset,
Schema/Opc.Ua.NodeSet2.xml, MIT license; performance_comparisons/fetch_sources.py fetches it at the
commit the committed header was generated from). Output: kNs0Full, a CompactNs0 with

  nodes       sorted by id: class, IsAbstract/Symmetric, AccessLevel, ValueRank, DataType,
              BrowseName, DisplayName, InverseName (offset + length into one string pool)
  references  every reference once, as source --type--> target, sorted by source (a
              reference the NodeSet lists only in the inverse direction is turned around)
  inverse     the reference indices sorted by target (Browse in the inverse direction)

Not taken over: Values (constants a server may leave out; live ones come from the
application's Node entries), Descriptions, ArrayDimensions, RolePermissions, EventNotifier.
"""
import sys
import xml.etree.ElementTree as ET

NS = {"u": "http://opcfoundation.org/UA/2011/03/UANodeSet.xsd"}
CLASS = {"UAObject": 1, "UAVariable": 2, "UAMethod": 4, "UAObjectType": 8, "UAVariableType": 16,
         "UAReferenceType": 32, "UADataType": 64, "UAView": 128}
ABSTRACT, SYMMETRIC = 1, 2


def main() -> int:
    src, out = sys.argv[1], sys.argv[2]
    root = ET.parse(src).getroot()
    model = root.find("u:Models/u:Model", NS)
    aliases = {a.get("Alias"): a.text.strip() for a in root.find("u:Aliases", NS)}

    def node_id(text: str) -> int:
        text = aliases.get(text, text)
        if not text.startswith("i="):
            raise ValueError(f"numeric namespace-0 NodeId expected: {text}")
        value = int(text[2:])
        if value > 0xFFFF:
            raise ValueError(f"NodeId beyond 16 bits (CompactNode::id): {text}")
        return value

    pool: dict[str, int] = {}
    pool_parts: list[bytes] = []
    pool_len = 0

    def text(s: str | None) -> tuple[int, int]:
        nonlocal pool_len
        if not s:
            return 0, 0
        data = s.encode("utf-8")
        if s not in pool:
            pool[s] = pool_len
            pool_parts.append(data)
            pool_len += len(data)
        if pool[s] >= 1 << 20 or len(data) >= 1 << 12:
            raise ValueError(f"string beyond CompactText: {s!r}")
        return pool[s], len(data)

    nodes = []
    refs = set()
    for el in root:
        tag = el.tag.split("}")[1]
        if tag not in CLASS:
            continue
        nid = node_id(el.get("NodeId"))
        browse = el.get("BrowseName", "")
        prefix, sep, rest = browse.partition(":")
        if sep and prefix.isdigit():  # "<ns>:<name>": only namespace 0 here
            if prefix != "0":
                raise ValueError(f"BrowseName outside namespace 0: {browse}")
            browse = rest
        display = el.findtext("u:DisplayName", default=browse, namespaces=NS)
        inverse = el.findtext("u:InverseName", default="", namespaces=NS)
        flags = (ABSTRACT if el.get("IsAbstract") == "true" else 0) | (SYMMETRIC if el.get("Symmetric") == "true" else 0)
        typed = tag in ("UAVariable", "UAVariableType")
        data_type = node_id(el.get("DataType", "i=24")) if typed else 0  # default BaseDataType
        value_rank = int(el.get("ValueRank", "-1")) if typed else -1
        access = int(el.get("AccessLevel", "1")) if tag == "UAVariable" else 0
        nodes.append((nid, CLASS[tag], flags, access, value_rank, data_type, text(browse), text(display),
                      text(inverse if tag == "UAReferenceType" else "")))
        r = el.find("u:References", NS)
        for ref in (r if r is not None else []):
            target = node_id(ref.text.strip())
            rtype = node_id(ref.get("ReferenceType"))
            forward = ref.get("IsForward", "true") != "false"
            refs.add((nid, rtype, target) if forward else (target, rtype, nid))
    nodes.sort()
    known = {n[0] for n in nodes}
    dangling = [r for r in refs if not {r[0], r[1], r[2]} <= known]
    if dangling:
        raise ValueError(f"references to nodes outside the NodeSet: {dangling[:5]}")
    for n in nodes:
        if n[1] in (CLASS["UAVariable"], CLASS["UAVariableType"]) and n[5] not in known:
            raise ValueError(f"DataType i={n[5]} of i={n[0]} is not in the NodeSet")
    refs = sorted(refs)
    if len(refs) > 0xFFFF:
        raise ValueError("more references than the 16-bit inverse index holds")
    inverse = sorted(range(len(refs)), key=lambda i: (refs[i][2], i))

    def c_string(data: bytes) -> str:
        return "".join(chr(b) if 32 <= b < 127 and chr(b) not in '"\\?' else f"\\{b:03o}" for b in data)

    def t(x: tuple[int, int]) -> str:
        return f"{{{x[0]}, {x[1]}}}"

    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("// GENERATED by tools/gen_ns0_compact.py - do not edit.\n")
        f.write(f"// Source: Opc.Ua.NodeSet2.xml, {model.get('ModelUri')} version {model.get('Version')} "
                f"({model.get('PublicationDate')}), OPC Foundation UA-Nodeset (MIT license).\n")
        f.write(f"// {len(nodes)} nodes, {len(refs)} references, {pool_len} bytes of names.\n")
        f.write("// The full namespace 0 for an AddressSpace (address_space.hpp, ns0_compact.hpp). Include it in\n"
                "// one translation unit: the tables are about 260 KB of flash.\n")
        f.write("#pragma once\n#include <array>\n#include <cstdint>\n\n#include \"rtos/opcua/ns0_compact.hpp\"\n\n")
        f.write("namespace rtos::opcua {\nnamespace ns0_full_detail {\n\n")
        f.write("inline constexpr char kStrings[] =\n")
        line = ""
        for part in pool_parts:
            piece = c_string(part)
            if len(line) + len(piece) > 96:
                f.write(f'    "{line}"\n')
                line = ""
            line += piece
        f.write(f'    "{line}";\n\n')
        f.write(f"inline constexpr std::array<CompactNode, {len(nodes)}> kNodes{{{{\n")
        for n in nodes:
            f.write(f"    {{{n[0]}, {n[1]}, {n[2]}, {n[3]}, {n[4]}, {n[5]}, {t(n[6])}, {t(n[7])}, {t(n[8])}}},\n")
        f.write("}};\n\n")
        f.write(f"inline constexpr std::array<CompactReference, {len(refs)}> kReferences{{{{\n")
        for i in range(0, len(refs), 6):
            f.write("    " + " ".join(f"{{{a}, {b}, {c}}}," for a, b, c in refs[i:i + 6]) + "\n")
        f.write("}};\n\n")
        f.write(f"inline constexpr std::array<std::uint16_t, {len(refs)}> kInverse{{{{\n")
        for i in range(0, len(inverse), 16):
            f.write("    " + ", ".join(str(x) for x in inverse[i:i + 16]) + ",\n")
        f.write("}};\n\n}  // namespace ns0_full_detail\n\n")
        f.write("/// The full namespace 0 (Opc.Ua.NodeSet2.xml) for AddressSpace(nodes, references, &kNs0Full).\n")
        f.write("inline constexpr CompactNs0 kNs0Full{ns0_full_detail::kNodes, ns0_full_detail::kReferences,\n"
                "                                    ns0_full_detail::kInverse, ns0_full_detail::kStrings};\n")
        f.write("static_assert(kNs0Full.Valid(), \"tables not as tools/gen_ns0_compact.py writes them\");\n\n")
        f.write("}  // namespace rtos::opcua\n")
    print(f"{len(nodes)} nodes, {len(refs)} references, {pool_len} string bytes ({len(pool_parts)} distinct)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
