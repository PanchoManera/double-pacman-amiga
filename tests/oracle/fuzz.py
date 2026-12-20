#!/usr/bin/env python3
"""Fuzz de paridad: oráculo Pascal (código TP7 original) contra motor C (src/orig).

Genera escenarios aleatorios reproducibles (TRACE-SPEC.md), los corre en los
dos lados y compara las trazas byte a byte. Ante una diferencia informa la
primera línea distinta y guarda el escenario para reproducirlo.

    tests/oracle/fuzz.py [--seed S] [--count N] [--start I] [--jobs J]
                         [--keep-failures DIR] [--stop] [--quiet]

Cada caso i se deriva sólo de (S, i), así que `--start I --count 1` repite
exactamente el caso I. Con --keep-failures, el nombre del .scn guardado
lleva cs_hi y seg_sprite para reproducirlo a mano.

Los casos van en bloques de 400 (TRACE-SPEC v2):
- i mod 400 < 300: escenario clásico (players2 solo) para la combinación
  nivel x modo número i mod 400, de modo que cada bloque cubre los 100
  niveles en los 3 modos. Se eligen al azar: iteraciones (3000..12000),
  semillas de Randomize, cs_hi (byte residual de `direccion`, P8),
  seg_sprite, Esc, probabilidad de sacrificio con '1'/'2', 'param cheat'
  (10 %) y la mezcla de fases de teclas del generador
  (tests/oracle/c/fuzz_bot.c: bot BFS, caos con diagonales, quieto).
- i mod 400 >= 300: escenario 'menu 1', el programa completo: presentación,
  menú, 1..4 partidas encadenadas con el estado heredado (F1/F2/F3, a veces
  dos F o F+Esc), cada una terminada por game over (sacrificios) o Esc, con
  su epílogo completo; teclas en el epílogo ('epikeys'), salida con Esc;
  'param cheat' o 'param test' con nivini (incluye 0 y 101..255, que
  terminan en Runtime error 200/100); a veces corte por 'iterations'.

Las semillas tienen la forma de Randomize de DOS: CX:DX de GetTime
(hora:min:seg:centésimas), crecientes como el reloj.

Requiere los binarios de tests/oracle/build_oracle.sh y
tests/oracle/build_c.sh (trace_c y fuzz_bot en $OUT). Las trazas no se
escriben a disco: se comparan en memoria.
"""
import argparse
import multiprocessing as mp
import os
import random
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
DATA = REPO / "reference/original/src"
MODES = ("single", "cooperative", "competitive")
CS_RARE = (0, 1, 2, 3, 4, 5, 16, 255)
# segmento del primer bloque de ReadSprites (fila 21 de pantalla^); el byte
# bajo 20h/2Ch/2Eh/6Eh hace transitable la celda (21,8)
SEG_RARE = (0x4920, 0x492C, 0x492E, 0x496E, 0x2E2E, 0x6E20, 0x0000, 0xFFFF, 0x4A00)

RE_I = re.compile(
    rb"^I (\d+) nivel=(\d+) .*? vidas=(\d+) vidas2=(\d+) .*?"
    rb" p1\.px=(\d+) p1\.py=(\d+) .*? p2\.px=(\d+) p2\.py=(\d+) .*?"
    rb" st=(\d+) st2=(\d+) st3=(\d+) st4=(\d+) .*? fruta_on=(\d)",
    re.M)


def default_out():
    return Path(os.environ.get("OUT") or
                os.path.join(os.environ.get("TMPDIR", "/tmp"), "double-pacman-oracle"))


DAY = 24 * 360000      # centésimas por día


def gettime_seeds(r, n):
    """RandSeed de Randomize en DOS: CX:DX de INT 21h/2Ch = hora, minutos :
    segundos, centésimas (0..0x173B3B63). Cada llamada es más tarde que la
    anterior (inicio de nivel, fruta comida)."""
    t = r.randrange(DAY)
    out = []
    for _ in range(n):
        h, m, s_, c = t // 360000, (t // 6000) % 60, (t // 100) % 60, t % 100
        out.append((h << 24) | (m << 16) | (s_ << 8) | c)
        t = (t + r.choice((r.randint(1, 100), r.randint(100, 3000),
                           r.randint(3000, 60000)))) % DAY
    return out


def make_case(seed, i, min_iter, max_iter):
    r = random.Random(f"dpacman-fuzz:{seed}:{i}")
    j = i % 400
    seeds = gettime_seeds(r, r.choice((1, 2, 3, 5, 8, 20, 40)))
    if r.random() < 0.03:
        seeds = []                         # sin línea seeds: RandSeed 0
    if j >= 300:
        return make_menu_case(r, i, seeds)
    combo = j
    level = combo % 100 + 1
    mode = MODES[combo // 100]
    iters = r.randint(min_iter, max_iter)
    cs_hi = 17 if r.random() < 0.8 else r.choice(CS_RARE)
    seg = 0x4989 if r.random() < 0.85 else r.choice(SEG_RARE)
    esc_at = r.randint(200, iters) if r.random() < 0.08 else 0
    sacr = r.choice((0.0, 0.0002, 0.0005, 0.001, 0.003))
    caos = r.choice((0.05, 0.2, 0.35, 0.6, 0.9))
    if r.random() < 0.15:
        # partida "limpia": sólo bot, sin sacrificios, larga; llega a pasar
        # varios niveles (y a terminar el 100 -> muestra_final).
        caos, sacr, esc_at = 0.0, 0.0, 0
        iters = r.randint(max(min_iter, 8000), max(max_iter, 20000))
    bot_seed = r.randint(1, 2**31 - 1)
    param = "cheat" if r.random() < 0.10 else "none"
    return dict(i=i, menu=False, level=level, mode=mode, iterations=iters, seeds=seeds,
                cs_hi=cs_hi, seg=seg, esc_at=esc_at, sacr=sacr, caos=caos, bot_seed=bot_seed,
                param=param)


def make_menu_case(r, i, seeds):
    k = r.random()
    param = "none" if k < 0.55 else ("cheat" if k < 0.75 else "test")
    nivini = 1
    if param == "test":
        q = r.random()
        if q < 0.05:
            nivini = 0                     # Runtime error 200
        elif q < 0.10:
            nivini = r.randint(101, 255)   # Runtime error 100
        elif q < 0.20:
            nivini = r.choice((99, 100))   # llega a muestra_final
        else:
            nivini = r.randint(1, 100)
    games = r.choice((1, 2, 2, 3, 3, 4))
    game_iters = r.randint(300, 4000)
    corte = 0
    if r.random() < 0.10:
        corte = r.randint(50, games * game_iters)
    return dict(i=i, menu=True, level=nivini, mode="menu", iterations=corte, seeds=seeds,
                cs_hi=17 if r.random() < 0.85 else r.choice(CS_RARE),
                seg=0x4989 if r.random() < 0.9 else r.choice(SEG_RARE),
                esc_at=0, sacr=r.choice((0.0, 0.0005, 0.002)),
                caos=r.choice((0.05, 0.2, 0.35, 0.6)), bot_seed=r.randint(1, 2**31 - 1),
                param=param, nivini=nivini, games=games, game_iters=game_iters, corte=corte)


def first_diff(a, b):
    la, lb = a.split(b"\n"), b.split(b"\n")
    for n, (x, y) in enumerate(zip(la, lb)):
        if x != y:
            return n + 1, x, y, la[max(0, n - 3):n]
    n = min(len(la), len(lb))
    return n + 1, la[n] if n < len(la) else b"<EOF>", lb[n] if n < len(lb) else b"<EOF>", la[max(0, n - 3):n]


def coverage(trace):
    cov = dict(pills=0, ghosts=0, fruits=0, deaths=trace.count(b"E block me_cagastes"),
               fantasma_snd=trace.count(b"E block sonido_fantasma"), levelups=0,
               levels=set(), gameover=0, until=0, iterations=0, final101=0,
               salida=0, runerror=0,
               gameo_screens=trace.count(b"E load_screen GAMEO.VGA"),
               fin_screens=trace.count(b"E load_screen FIN.VGA"),
               menu_iters=trace.count(b"\nN "),
               setcol=trace.count(b"E setcol "))
    prev = None
    last = 0
    for m in RE_I.finditer(trace):
        last = int(m.group(1))
        nivel = int(m.group(2))
        st = tuple(int(m.group(k)) for k in (9, 10, 11, 12))
        fr = int(m.group(13))
        p1 = (int(m.group(5)), int(m.group(6)))
        p2 = (int(m.group(7)), int(m.group(8)))
        cov["levels"].add(nivel)
        if prev:
            pn, pst, pfr = prev
            if nivel > pn:
                cov["levelups"] += 1
            elif nivel == pn:
                if any(a == 1 and b == 0 for a, b in zip(pst, st)):
                    cov["pills"] += 1
                cov["ghosts"] += sum(1 for a, b in zip(pst, st) if a == 0 and b == 2)
                if pfr == 1 and fr == 0 and ((154, 99) in (p1, p2)):
                    cov["fruits"] += 1
        prev = (nivel, st, fr)
    cov["played"] = last
    tail = trace.rstrip(b"\n").rsplit(b"\n", 1)[-1]
    if tail == b"END gameover":
        cov["gameover"] = 1
    elif tail == b"END until":
        cov["until"] = 1
        lastI = trace[trace.rfind(b"\nI "):]
        if b" nivel=100 " in lastI and b" cantidad=0 " in lastI:
            cov["final101"] = 1
    elif tail == b"END iterations":
        cov["iterations"] = 1
    elif tail == b"END salida":
        cov["salida"] = 1
    elif tail.startswith(b"END runerror"):
        cov["runerror"] = 1
    return cov


def scn_stats(text):
    st = dict(key_changes=0, diagonals=0, sacrifices=0, esc=0, p2_keys=0)
    for ln in text.split(b"\n"):
        if not ln.startswith(b"keys "):
            continue
        codes = set(int(x) for x in ln.split()[2:])
        st["key_changes"] += 1
        if (codes & {72, 80}) and (codes & {75, 77}) or (codes & {17, 31}) and (codes & {30, 32}):
            st["diagonals"] += 1
        if codes & {2, 3}:
            st["sacrifices"] += 1
        if 1 in codes:
            st["esc"] += 1
        if codes & {17, 31, 30, 32}:
            st["p2_keys"] += 1
    return st


def run_case(args):
    case, cfg = args
    with tempfile.TemporaryDirectory(dir=cfg["tmp"]) as td:
        scn = Path(td) / f"case{case['i']}.scn"
        cmd = [cfg["bot"], "--seed", str(case["bot_seed"]),
               "--cs-hi", str(case["cs_hi"]), "--seg-sprite", str(case["seg"]),
               "--sacrificio", str(case["sacr"]), "--caos", str(case["caos"]),
               "--param", case["param"],
               "--lvl", str(DATA / "PACMAN.LVL"), "--col", str(DATA / "PACMAN.COL")]
        if case["menu"]:
            cmd += ["--menu", "--games", str(case["games"]), "--game-iters", str(case["game_iters"]),
                    "--nivini", str(case["nivini"]), "--corte", str(case["corte"])]
        else:
            cmd += ["--level", str(case["level"]), "--mode", case["mode"],
                    "--iterations", str(case["iterations"]), "--esc-at", str(case["esc_at"])]
        if case["seeds"]:
            cmd += ["--seeds"] + [str(s) for s in case["seeds"]]
        text = subprocess.run(cmd, check=True, capture_output=True).stdout
        scn.write_bytes(text)
        po = subprocess.run([cfg["oracle"], str(scn), "--cs-hi", str(case["cs_hi"]),
                             "--seg-sprite", str(case["seg"]),
                             "-d", str(DATA)], capture_output=True)
        pc = subprocess.run([cfg["trace_c"], "--cs-hi", str(case["cs_hi"]),
                             "--seg-sprite", str(case["seg"]),
                             "--lvl", str(DATA / "PACMAN.LVL"), "--col", str(DATA / "PACMAN.COL"),
                             "--fin", str(DATA / "FIN.COL"), "--gameo", str(DATA / "GAMEO.COL"),
                             "--presen", str(DATA / "DPAC2.COL"), str(scn)], capture_output=True)
        res = dict(case=case, ok=False, cov=None, diff=None, scn=text)
        if po.returncode != 0 or pc.returncode != 0:
            res["diff"] = (0, f"oracle rc={po.returncode} {po.stderr[-300:]!r}".encode(),
                           f"trace_c rc={pc.returncode} {pc.stderr[-300:]!r}".encode(), [])
            return res
        res["cov"] = coverage(po.stdout)
        res["cov"].update(scn_stats(text))
        res["cov"]["randomize"] = po.stdout.count(b"E randomize")
        res["cov"]["menu"] = int(case["menu"])
        res["cov"]["cheat"] = int(case["param"] == "cheat")
        res["cov"]["test"] = int(case["param"] == "test")
        res["cov"]["multi"] = int(res["cov"]["gameo_screens"] + res["cov"]["fin_screens"] >= 2)
        res["cov"]["epikeys"] = text.count(b"epikeys ")
        if po.stdout == pc.stdout:
            res["ok"] = True
        else:
            res["diff"] = first_diff(po.stdout, pc.stdout)
        return res


def describe(case):
    if case["menu"]:
        return (f"#{case['i']} menu param={case['param']} nivini={case['nivini']} games={case['games']} "
                f"game_iters={case['game_iters']} corte={case['corte']} cs_hi={case['cs_hi']} "
                f"seg={case['seg']:#06x} seeds={len(case['seeds'])}")
    return (f"#{case['i']} level={case['level']} mode={case['mode']} it={case['iterations']} param={case['param']} "
            f"cs_hi={case['cs_hi']} seg={case['seg']:#06x} esc={case['esc_at']} sacr={case['sacr']} caos={case['caos']} "
            f"seeds={len(case['seeds'])}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--count", type=int, default=2000)
    ap.add_argument("--start", type=int, default=0)
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--min-iter", type=int, default=3000)
    ap.add_argument("--max-iter", type=int, default=12000)
    ap.add_argument("--keep-failures", default="")
    ap.add_argument("--stop", action="store_true", help="parar en la primera diferencia")
    ap.add_argument("--quiet", action="store_true")
    ap.add_argument("--oracle", default="")
    ap.add_argument("--rangecheck", action="store_true",
                    help="usar oracle-rc: el original termina con 'END runerror 201' si lee fuera "
                         "de pantalla^ (filas 0/21); es esperable sólo en el nivel 88 (fila 21 modelada)")
    ap.add_argument("--out", default="", help="carpeta de trace_c y fuzz_bot (build_c.sh $OUT)")
    a = ap.parse_args()

    build = Path(os.environ.get("ORACLE_BUILD_DIR") or HERE / "pascal/build")
    oracle = a.oracle or str(build / ("oracle-rc" if a.rangecheck else "oracle"))
    out = Path(a.out) if a.out else default_out()
    cfg = dict(oracle=oracle, trace_c=str(out / "trace_c"), bot=str(out / "fuzz_bot"),
               tmp=os.environ.get("TMPDIR") or tempfile.gettempdir())
    for k in ("oracle", "trace_c", "bot"):
        if not os.access(cfg[k], os.X_OK):
            sys.exit(f"fuzz: falta {cfg[k]} (correr build_oracle.sh --rangecheck y build_c.sh)")

    cases = [make_case(a.seed, i, a.min_iter, a.max_iter) for i in range(a.start, a.start + a.count)]
    tot = dict(pills=0, ghosts=0, fruits=0, deaths=0, fantasma_snd=0, levelups=0,
               gameover=0, until=0, iterations=0, final101=0, key_changes=0, diagonals=0,
               sacrifices=0, esc=0, p2_keys=0, randomize=0, salida=0, runerror=0,
               gameo_screens=0, fin_screens=0, menu_iters=0, setcol=0, menu=0, cheat=0,
               test=0, multi=0, epikeys=0)
    combos_ok = set()
    levels_seen = set()
    fails = []
    played = []
    t0 = time.time()
    done = 0
    with mp.Pool(a.jobs) as pool:
        for res in pool.imap_unordered(run_case, [(c, cfg) for c in cases]):
            done += 1
            c = res["case"]
            if res["cov"]:
                for k in tot:
                    tot[k] += res["cov"][k]
                levels_seen |= res["cov"]["levels"]
                played.append(res["cov"]["played"])
            if res["ok"]:
                if not c["menu"]:
                    combos_ok.add((c["level"], c["mode"]))
            else:
                fails.append(res)
                line, x, y, ctx = res["diff"]
                print(f"DIFF {describe(c)}\n  primera diferencia en la línea {line}")
                for l in ctx:
                    print(f"    = {l[:200].decode('latin-1')}")
                print(f"    oráculo: {x[:400].decode('latin-1')}\n    motor C: {y[:400].decode('latin-1')}")
                if a.keep_failures:
                    d = Path(a.keep_failures)
                    d.mkdir(parents=True, exist_ok=True)
                    (d / f"fuzz_{a.seed}_{c['i']}_cs{c['cs_hi']}_seg{c['seg']}.scn").write_bytes(res["scn"])
                if a.stop:
                    pool.terminate()
                    break
            if not a.quiet and done % 50 == 0:
                print(f"  {done}/{len(cases)} casos, {len(fails)} con diferencias, "
                      f"{time.time() - t0:.0f}s", flush=True)

    print(f"fuzz: semilla {a.seed}, casos {a.start}..{a.start + a.count - 1}: "
          f"{done - len(fails)} iguales, {len(fails)} distintos, {time.time() - t0:.0f}s")
    print("cobertura (sobre trazas del oráculo):")
    print(f"  pastillas comidas {tot['pills']}, fantasmas comidos {tot['ghosts']} "
          f"(sonido_fantasma {tot['fantasma_snd']}), frutas {tot['fruits']}, muertes {tot['deaths']}, "
          f"niveles subidos {tot['levelups']}")
    if played:
        played.sort()
        print(f"  iteraciones jugadas: total {sum(played)}, mediana {played[len(played) // 2]}, "
              f"max {played[-1]}, partidas >= 3000: {sum(1 for p in played if p >= 3000)}")
    print(f"  final: gameover {tot['gameover']}, until {tot['until']}, iterations {tot['iterations']}, "
          f"nivel 100 superado (muestra_final) {tot['final101']}")
    print(f"  teclas: {tot['key_changes']} cambios, {tot['diagonals']} con diagonal, "
          f"{tot['p2_keys']} con teclas del jugador 2, {tot['sacrifices']} con '1'/'2', "
          f"{tot['esc']} con Esc; Randomize llamado {tot['randomize']} veces")
    print(f"  programa completo ('menu 1'): {tot['menu']} casos, {tot['menu_iters']} iteraciones de menú, "
          f"{tot['multi']} con 2+ partidas encadenadas, {tot['epikeys']} líneas epikeys; "
          f"END salida {tot['salida']}, END runerror {tot['runerror']}")
    print(f"  epílogos: pantalla GAMEO {tot['gameo_screens']}, pantalla FIN {tot['fin_screens']}; "
          f"param cheat {tot['cheat']}, param test {tot['test']}; E setcol {tot['setcol']}")
    print(f"  niveles jugados {len(levels_seen)}/100; combinaciones nivel x modo iguales "
          f"{len(combos_ok)}/300")
    for mode in MODES:
        missing = [lv for lv in range(1, 101) if (lv, mode) not in combos_ok]
        if missing and done >= 300:
            print(f"  {mode}: sin caso igual en niveles {missing[:20]}{'...' if len(missing) > 20 else ''}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
