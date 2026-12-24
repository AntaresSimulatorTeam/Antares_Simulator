#!/usr/bin/env python3
"""Generate a CycloneDX inventory of installed vcpkg target-triplet ports.

This describes the installed ports, including build/test dependencies. It does
not determine which libraries are shipped in an Antares package.
"""

import argparse
import json
import uuid
from datetime import datetime, timezone
from pathlib import Path
from urllib.parse import quote, urlencode


def read_records(installed, triplet):
    records = []
    status = (installed / "vcpkg" / "status").read_text(encoding="utf-8")
    for paragraph in status.strip().split("\n\n"):
        record = {}
        for line in paragraph.splitlines():
            if line.startswith(" "):
                continue
            key, value = line.split(": ", 1)
            record[key] = value
        if record.get("Status") == "install ok installed" and record.get("Architecture") == triplet:
            records.append(record)
    return records


def generate(installed, triplet, output):
    records = read_records(installed, triplet)
    core = {r["Package"]: r for r in records if "Feature" not in r}
    if not core:
        raise ValueError(f"No installed ports for target triplet {triplet}")
    if len(core) != sum("Feature" not in r for r in records):
        raise ValueError(f"Duplicate installed ports for target triplet {triplet}")

    components, refs = [], {}
    for name, record in sorted(core.items()):
        path = installed / triplet / "share" / name / "vcpkg.spdx.json"
        doc = json.loads(path.read_text(encoding="utf-8"))
        port = next(p for p in doc["packages"] if p["SPDXID"] == "SPDXRef-port")
        binary = next(p for p in doc["packages"] if p["SPDXID"] == "SPDXRef-binary")
        version = record["Version"]
        port_version = record.get("Port-Version", "0")
        expected_version = version + ("#" + port_version if port_version != "0" else "")
        if port["name"] != name or port["versionInfo"] != expected_version:
            raise ValueError(f"Port metadata does not match installed status for {name}")
        if binary["versionInfo"] != record["Abi"]:
            raise ValueError(f"Binary ABI does not match installed status for {name}")

        qualifiers = {"triplet": triplet}
        if port_version != "0":
            qualifiers["port_version"] = port_version
        vcs = port.get("downloadLocation", "")
        if vcs.startswith("git+") and "@" in vcs:
            repository = vcs[4:].rsplit("@", 1)[0].removesuffix("/")
            if repository != "https://github.com/microsoft/vcpkg":
                qualifiers["repository_url"] = repository
            qualifiers["vcs_url"] = vcs
        query = urlencode(sorted(qualifiers.items()), quote_via=quote)
        purl = f"pkg:vcpkg/{quote(name, safe='')}@{quote(version, safe='')}?{query}"
        refs[name] = purl
        component = {
            "type": "library",
            "bom-ref": purl,
            "name": name,
            "version": version,
            "purl": purl,
            "properties": [
                {"name": "vcpkg:triplet", "value": triplet},
                {"name": "vcpkg:port-version", "value": port_version},
                {"name": "vcpkg:abi", "value": record["Abi"]},
                {"name": "vcpkg:spdx-document-namespace", "value": doc["documentNamespace"]},
            ],
        }
        if port.get("description"):
            component["description"] = port["description"]
        license_value = port.get("licenseConcluded")
        if license_value and license_value not in ("NOASSERTION", "NONE"):
            component["licenses"] = [{"expression": license_value}]
        if port.get("homepage"):
            component["externalReferences"] = [{"type": "website", "url": port["homepage"]}]
        features = sorted(r["Feature"] for r in records if r["Package"] == name and "Feature" in r)
        if features:
            component["properties"].append({"name": "vcpkg:features", "value": ",".join(features)})
        components.append(component)

    deps = {name: set() for name in core}
    excluded = set()
    for record in records:
        name = record["Package"]
        if name not in core:
            raise ValueError(f"Feature record has no installed port: {name}")
        for dep in record.get("Depends", "").split(", "):
            if not dep:
                continue
            depname, _, deptriplet = dep.partition(":")
            if deptriplet and deptriplet != triplet:
                excluded.add((depname, deptriplet))
            elif depname not in core:
                raise ValueError(f"Missing target dependency {name} -> {dep}")
            elif depname != name:
                deps[name].add(refs[depname])

    root = "urn:antares:vcpkg-inventory:" + triplet
    bom = {
        "bomFormat": "CycloneDX",
        "specVersion": "1.4",
        "serialNumber": f"urn:uuid:{uuid.uuid4()}",
        "version": 1,
        "metadata": {
            "timestamp": datetime.now(timezone.utc).isoformat(timespec="seconds").replace("+00:00", "Z"),
            "tools": [{"name": "Antares vcpkg inventory generator", "version": "1"}],
            "component": {
                "type": "application",
                "bom-ref": root,
                "name": "vcpkg-installed-inventory-" + triplet,
                "description": "Installed target-triplet vcpkg ports, not a shipped product dependency graph.",
            },
        },
        "components": components,
        "dependencies": [{"ref": root, "dependsOn": sorted(refs.values())}]
        + [{"ref": refs[name], "dependsOn": sorted(deps[name])} for name in sorted(core)],
    }
    output.write_text(json.dumps(bom, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"Wrote {len(components)} target ports and {sum(map(len, deps.values()))} dependency edges to {output}")
    print("Excluded host-triplet dependencies: " + ", ".join(f"{n}:{t}" for n, t in sorted(excluded)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installed", type=Path, help="vcpkg_installed directory")
    parser.add_argument("triplet", help="target triplet")
    parser.add_argument("output", type=Path, help="output CycloneDX JSON file")
    args = parser.parse_args()
    generate(args.installed, args.triplet, args.output)
