#!/usr/bin/env python3
"""Build a scenario whose player-1 keys follow a greedy route to the nearest
dot, by driving the oracle in closed loop (the oracle is deterministic, so the
whole game is re-simulated for every decision). Used only to produce test
scenarios that reach dot eating, power pellets, ghost eating, deaths and
level changes; the route quality does not matter for the oracle.

Usage: make_route_scenario.py <oracle> <scenario_out> --level N --mode M
         --iterations N --seeds S... [--player2-idle] [--esc-at N]
"""
import argparse
import subprocess
import sys
import tempfile
from collections import deque
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
LVL = REPO / "reference/original/src/PACMAN.LVL"
UP, DOWN, LEFT, RIGHT = 72, 80, 75, 77
WALK = set(b" .,n")


def load_level(n):
    b = LVL.read_bytes()[n * 627:(n + 1) * 627]
    rows = []
    for i in range(20):
        o = 4 + i * 29
        rows.append(bytearray(b[o + 1:o + 29].ljust(28, b" ")))
    return rows


def write_scn(path, a, keys):
    with open(path, "w") as f:
        f.write(f"level {a.level}\nmode {a.mode}\niterations {a.iterations}\n")
        f.write("seeds " + " ".join(str(s) for s in a.seeds) + "\n")
        for it, codes in keys:
            f.write(f"keys {it}" + "".join(f" {c}" for c in codes) + "\n")


def run(a, keys, iters, tmp):
    scn = Path(tmp) / "s.scn"
    out = Path(tmp) / "t.trace"
    saved = a.iterations
    a.iterations = iters
    write_scn(scn, a, keys)
    a.iterations = saved
    subprocess.run([a.oracle, str(scn), "-o", str(out)], check=False)
    return out.read_bytes().split(b"\n")


def parse(lines):
    """Return list of (iter, fields, maze) per I line, and END reason."""
    maze = None
    level = None
    res = []
    end = None
    cur = None
    for ln in lines:
        if ln.startswith(b"I "):
            parts = ln.decode().split()
            f = {k: int(v) for k, v in (p.split("=") for p in parts[2:])}
            if f["nivel"] != level:
                level = f["nivel"]
                maze = load_level(level)
            cur = (int(parts[1]), f)
            res.append((cur[0], f, maze))
        elif ln.startswith(b"M ") and maze is not None:
            r = int(ln[2:ln.index(b" ", 2)])
            maze[r - 1] = bytearray(ln[ln.index(b" ", 2) + 1:][:28])
            res[-1] = (res[-1][0], res[-1][1], [bytearray(x) for x in maze])
        elif ln.startswith(b"END"):
            end = ln.decode()
    return res, end


def bfs(maze, start, ghosts, prey=()):
    sx, sy = start
    danger = set()
    for gx, gy in ghosts:
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                danger.add((gx + dx, gy + dy))
    for avoid in (True, False):
        q = deque([(sx, sy, None)])
        seen = {(sx, sy)}
        while q:
            x, y, first = q.popleft()
            if first is not None and (maze[y - 1][x - 1] in b".,n" or (x, y) in prey):
                return first
            for code, dx, dy in ((UP, 0, -1), (DOWN, 0, 1), (LEFT, -1, 0), (RIGHT, 1, 0)):
                nx, ny = x + dx, y + dy
                if not (1 <= nx <= 28 and 1 <= ny <= 20) or (nx, ny) in seen:
                    continue
                if maze[ny - 1][nx - 1] not in WALK:
                    continue
                if avoid and (nx, ny) in danger:
                    continue
                seen.add((nx, ny))
                q.append((nx, ny, first if first is not None else code))
    return None


def main():
    p = argparse.ArgumentParser()
    p.add_argument("oracle")
    p.add_argument("out")
    p.add_argument("--level", type=int, default=1)
    p.add_argument("--mode", default="single")
    p.add_argument("--iterations", type=int, default=6000)
    p.add_argument("--seeds", type=int, nargs="+", default=[1994])
    p.add_argument("--esc-at", type=int, default=0)
    a = p.parse_args()
    keys = []          # (iteration, [codes])
    t = 0              # keys are decided for iterations > t
    step = 60
    with tempfile.TemporaryDirectory() as tmp:
        while t < a.iterations:
            lines = run(a, keys, min(a.iterations, t + step), tmp)
            res, end = parse(lines)
            decided = False
            for it, f, maze in res:
                if it < t:
                    continue
                px, py = f["p1.px"], f["p1.py"]
                if f["vidas"] == 0 or f["perdi_vida"]:
                    continue
                if px % 11 or py % 9:
                    continue
                ghosts = [(f[g + ".px"] // 11, f[g + ".py"] // 9)
                          for g, s in (("m", "st"), ("m2", "st2"), ("m3", "st3"), ("m4", "st4"))
                          if f[s] == 1]
                prey = {(f[g + ".px"] // 11, f[g + ".py"] // 9)
                        for g, s in (("m", "st"), ("m2", "st2"), ("m3", "st3"), ("m4", "st4"))
                        if f[s] == 0}
                code = None
                if prey:   # chase frightened ghosts first, ignoring dots
                    code = bfs([bytearray(r.replace(b".", b" ").replace(b",", b" ").replace(b"n", b" ")) for r in maze],
                               (px // 11, py // 9), ghosts, prey)
                if code is None:
                    code = bfs(maze, (px // 11, py // 9), ghosts)
                want = [code] if code else []
                if not keys or keys[-1][1] != want:
                    keys.append((it + 1, want))
                    t = it + 1
                    decided = True
                    break
            if decided:
                continue
            if end and not end.endswith("iterations"):
                break
            if not res or res[-1][0] <= t:
                break
            t = res[-1][0]
        if a.esc_at:
            keys = [k for k in keys if k[0] < a.esc_at] + [(a.esc_at, [1])]
    write_scn(a.out, a, keys)
    print(f"make_route_scenario: {len(keys)} key changes -> {a.out}")


if __name__ == "__main__":
    sys.exit(main())
