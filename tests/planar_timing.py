"""Read and verify an OCS/ECS FS-UAE diagnostic run, never certify game FPS."""
import argparse
import hashlib
import json
import statistics
import struct
from pathlib import Path

SCENES = ("rects", "mixed", "edge")
N = 128
FIELD = 312
PHASE = 250


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def analyze(raw):
    require(len(raw) == 8 + len(SCENES)*N*8, "incomplete or surplus samples")
    require(struct.unpack_from(">4H", raw) == (0x424e, 1, 3, N), "unknown header")
    rows = list(struct.iter_unpack(">4H", raw[8:]))
    result = {}
    for index, name in enumerate(SCENES):
        group = rows[index*N:(index+1)*N]
        elapsed = []
        for start, stop, ticks, errors in group:
            require(start in (250, 251, 252), "incorrect initial beam phase")
            require(stop < FIELD and ticks < 4, "invalid PAL time")
            # The diagnostic samples TOD and VPOS successively, not atomically.
            # Do not assign a rollover to either field if the beam is near zero.
            require(4 <= stop < FIELD-4, "ambiguous finish near vertical sync")
            require(errors == 0, "pixel mismatch")
            lines = ticks*FIELD + stop - start
            require(lines > 0, "nonpositive duration")
            elapsed.append(lines)
        mean = statistics.mean(elapsed)
        result[name] = {
            "n": N, "mean_lines": round(mean, 3), "mean_ms": round(mean*20/FIELD, 4),
            "p95_lines": sorted(elapsed)[(95*N+99)//100-1],
            "max_lines": max(elapsed), "errors": 0,
            "missed": sum(t*FIELD+y >= FIELD+PHASE for _, y, t, _ in group),
        }
    return result


def verify(folder, chipset):
    base = folder / chipset
    meta = json.loads((base / "summary.json").read_text())
    require(meta["chipset"] == chipset and meta["exit"] == 0, "wrong chipset/exit")
    for key, path in (("diagnostic", folder/"BlitBench"), ("adf", folder/"BlitBench.adf"),
                      ("config", base/"test.fs-uae"), ("raw", base/"qa/TIMES.BIN")):
        require(digest(path) == meta[key + "_sha256"], "digest mismatch " + key)
    logs = base / "fsuae/Cache/Logs"
    cfg = dict(line.split("=", 1) for line in (logs/"debug.uae").read_text().splitlines()
               if "=" in line)
    expected = dict(chipset=chipset.lower(), cpu_model="68000", cpu_speed="real",
                    cpu_cycle_exact="true", cpu_memory_cycle_exact="true",
                    blitter_cycle_exact="true", fastmem_size="0", bogomem_size="0",
                    chipmem_size="1", ntsc="false", cachesize="0")
    for key, value in expected.items():
        require(cfg.get(key) == value, "profile mismatch " + key)
    log = (logs/"fs-uae.log.txt").read_text(errors="replace")
    for match in ("512K Chip memory", "PAL mode V=50.0000Hz", "BlitBench.adf write protected 1",
                  "CPU=68000, FPU=0, MMU=0, JIT=0", "end of main function"):
        require(match in log, "missing log detail " + match)
    meta["timings"] = analyze((base/"qa/TIMES.BIN").read_bytes())
    for name in SCENES:
        for k in ("mean", "p95", "max"):
            require(meta["lines"][name][k] == meta["timings"][name][k+"_lines"],
                    "independent timing mismatch")
    del meta["lines"]
    return meta


def compare(folder, variant):
    result = {"scope": "FS-UAE graphics-only diagnostic, unrelated to gameplay FPS."}
    for chip in ("OCS", "ECS"):
        left, right = [verify(folder/v, chip) for v in ("before", variant)]
        require(left["diagnostic_sha256"] != right["diagnostic_sha256"], "same binary")
        result[chip] = {"baseline": left, "candidate": right, "saved": {}}
        for name in SCENES:
            a, b = [r["timings"][name] for r in (left, right)]
            result[chip]["saved"][name] = {
                "percent": round(100*(1-b["mean_lines"]/a["mean_lines"]), 2),
                "ms": round(a["mean_ms"] - b["mean_ms"], 3),
            }
    for build in ("baseline", "candidate"):
        for key in ("adf_sha256", "diagnostic_sha256"):
            require(result["OCS"][build][key] == result["ECS"][build][key], "changed builds")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bank", type=Path)
    parser.add_argument("variant")
    args = parser.parse_args()
    print(json.dumps(compare(args.bank, args.variant), indent=2))
