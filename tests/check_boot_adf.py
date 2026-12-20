#!/usr/bin/env python3
"""Read-only identity and startup checks for the three-file native QA disks.

Requires amitools 0.10.2. Supply expected SHA-256 values from the test build,
not from the disk being inspected. A structural pass does not establish playability.
"""
import argparse
import hashlib
import json
from pathlib import Path
from struct import unpack
from amitools.fs.ADFSVolume import ADFSVolume
from amitools.fs.blkdev.BlkDevFactory import BlkDevFactory


def sha(data):
    return hashlib.sha256(data).hexdigest()


def audit(path, launcher_sha256, program_sha256):
    if path.stat().st_size != 880 * 1024:
        raise ValueError("expected an 880 KiB DD disk")
    disk = path.read_bytes()
    receipt = {"disk": path.name, "adf_sha256": sha(disk), "files": {}, "issues": []}
    issues = receipt["issues"]
    boot = disk[:1024]
    check = sum(unpack(">256I", boot))
    while check >> 32:
        check = (check & 0xffffffff) + (check >> 32)
    if check != 0xffffffff or boot[:4] != b"DOS\x00":
        issues.append("bad DOS0 signature or boot checksum")
    if int.from_bytes(boot[8:12], "big") != 880:
        issues.append("wrong root block")
    # boot1x supplied by amitools 0.10.2
    if sha(boot) != "c55fbf89ec2cfe6da9b3d431a8cb6fffc088d8e77403a3b0d80d4afb41fcf50d":
        issues.append("unexpected boot block")
    expected = {"c/execute": launcher_sha256.lower(), "doublepacman": program_sha256.lower(),
                "s/startup-sequence": sha(b"DoublePacman\n")}
    dev = BlkDevFactory().open(str(path), read_only=True)
    try:
        volume = ADFSVolume(dev)
        volume.open()
        entries = [(n, "") for n in volume.get_root_dir().get_entries()]
        seen = set()
        while entries:
            node, prefix = entries.pop()
            name = prefix + str(node.name.get_name()).lower()
            if name in seen:
                issues.append("duplicate entry " + name)
                continue
            seen.add(name)
            if node.is_dir() and name in ("c", "s"):
                entries.extend((child, name + "/") for child in node.get_entries())
            elif node.is_file() and name in expected:
                data = bytes(node.get_file_data())
                receipt["files"][name] = {"bytes": len(data), "sha256": sha(data)}
                if sha(data) != expected[name]:
                    issues.append("unexpected contents of " + name)
            else:
                issues.append("unexpected entry " + name)
        for missing in sorted(expected.keys() - receipt["files"].keys()):
            issues.append("missing file " + missing)
    finally:
        dev.close()
    if sha(path.read_bytes()) != receipt["adf_sha256"]:
        issues.append("disk changed during audit")
    receipt["identity_match"] = not issues
    return receipt


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disk", type=Path)
    parser.add_argument("--launcher-sha256", required=True)
    parser.add_argument("--program-sha256", required=True)
    args = parser.parse_args()
    result = audit(args.disk, args.launcher_sha256, args.program_sha256)
    print(json.dumps(result, indent=2, sort_keys=True))
    raise SystemExit(int(not result["identity_match"]))
