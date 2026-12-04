import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from urllib.parse import parse_qs, urlsplit


GENERATOR = Path(__file__).resolve().parents[1] / "generate-vcpkg-sbom.py"
TRIPLET = "x64-linux-release"


class GenerateVcpkgSbomTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.installed = Path(self.temp.name) / "vcpkg_installed"
        (self.installed / "vcpkg").mkdir(parents=True)
        (self.installed / "vcpkg" / "status").write_text(
            "Package: alpha\nVersion: 1.2\nPort-Version: 2\n"
            "Depends: build-tool:x64-linux\nArchitecture: x64-linux-release\n"
            "Abi: alpha-abi\nStatus: install ok installed\n\n"
            "Package: alpha\nFeature: extra\nDepends: beta\nArchitecture: x64-linux-release\n"
            "Status: install ok installed\n\n"
            "Package: beta\nVersion: 3.0\nArchitecture: x64-linux-release\n"
            "Abi: beta-abi\nStatus: install ok installed\n\n"
            "Package: build-tool\nVersion: 1\nArchitecture: x64-linux\n"
            "Abi: tool-abi\nStatus: install ok installed\n",
            encoding="utf-8",
        )
        self.write_port("alpha", "1.2#2", "alpha-abi", "MIT")
        self.write_port("beta", "3.0", "beta-abi", "NOASSERTION")
        self.output = Path(self.temp.name) / "sbom.json"

    def write_port(self, name, version, abi, license_value):
        directory = self.installed / TRIPLET / "share" / name
        directory.mkdir(parents=True, exist_ok=True)
        doc = {
            "documentNamespace": f"https://example.com/{name}",
            "packages": [
                {
                    "SPDXID": "SPDXRef-port",
                    "name": name,
                    "versionInfo": version,
                    "downloadLocation": "git+https://github.com/microsoft/vcpkg@abcdef",
                    "licenseConcluded": license_value,
                },
                {"SPDXID": "SPDXRef-binary", "versionInfo": abi},
            ],
        }
        (directory / "vcpkg.spdx.json").write_text(json.dumps(doc), encoding="utf-8")

    def run_generator(self, triplet=TRIPLET):
        return subprocess.run(
            [sys.executable, str(GENERATOR), str(self.installed), triplet, str(self.output)],
            capture_output=True,
            text=True,
        )

    def test_inventory_features_and_host_dependencies(self):
        result = self.run_generator()
        self.assertEqual(result.returncode, 0, result.stderr)
        bom = json.loads(self.output.read_text(encoding="utf-8"))
        components = {component["name"]: component for component in bom["components"]}
        self.assertEqual(set(components), {"alpha", "beta"})
        alpha, beta = components["alpha"], components["beta"]
        self.assertEqual(alpha["version"], "1.2")
        self.assertEqual(parse_qs(urlsplit(alpha["purl"]).query)["port_version"], ["2"])
        self.assertEqual(alpha["licenses"], [{"expression": "MIT"}])
        self.assertNotIn("licenses", beta)
        self.assertIn({"name": "vcpkg:features", "value": "extra"}, alpha["properties"])
        graph = {entry["ref"]: entry["dependsOn"] for entry in bom["dependencies"]}
        self.assertEqual(graph[alpha["bom-ref"]], [beta["bom-ref"]])
        self.assertIn("build-tool:x64-linux", result.stdout)

    def test_missing_target_and_inconsistent_metadata_fail(self):
        result = self.run_generator("missing-triplet")
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(self.output.exists())
        self.write_port("alpha", "1.2#2", "wrong-abi", "MIT")
        result = self.run_generator()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("ABI does not match", result.stderr)
        self.assertFalse(self.output.exists())

    def test_missing_dependency_fails(self):
        status_path = self.installed / "vcpkg" / "status"
        status = status_path.read_text(encoding="utf-8")
        status_path.write_text(status.replace("Depends: beta\n", "Depends: missing\n"), encoding="utf-8")
        result = self.run_generator()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Missing target dependency alpha -> missing", result.stderr)
        self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main()
