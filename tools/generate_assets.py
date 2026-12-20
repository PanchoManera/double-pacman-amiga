#!/usr/bin/env python3
"""Genera assets/dpac_assets.h a partir de los archivos ORIGINALES
(reference/original/src): PACMAN.LVL, *.COL, PACMAN.DAT + *.SPF, *.VGA y la
fuente BIOS 8x8.  GPL-2.0, derivado de Double Pacman de Mauro Cifuentes (1994).

Formato de pantalla del Amiga: 5 planos intercalados, 320x200, 200 bytes por
fila (plano p de la fila y en y*200 + p*40).  Cada pixel guarda un "slot"
(registro de color 0..31); el copper carga en cada slot el color del DAC VGA de
un indice representante.  Indices con el mismo triple de 6 bits en la paleta
que los carga comparten slot (siempre tienen el mismo color: los fundidos son
uniformes).  Los unicos setcol sueltos del juego (146, 158, 248) tienen slot
propio.

Modo juego: 29 slots base (todo sprite salvo las frutas, mas el color 79 del
texto).  Las frutas (94..98) solo se dibujan en (154,99): sus colores que no
estan en la base usan, en las lineas 99..111, slots que en esa franja no usa
nadie (se calcula en tiempo de ejecucion leyendo BACK; aca se verifica que
alcanza en los 100 niveles).

SALIDA y GAMEO: 5 y 2 indices.  FIN (239 colores de 12 bits, hasta 73 por
linea): el copper cambia registros a mitad de linea.  Desde WAIT(DP_FIN_WAIT,0)
corre un flujo continuo de MOVE (los que no cambian un color son MOVE
BPLCON1,0), asi cada MOVE escribe en un ciclo conocido (ver fin_grid).  Los
cambios se asignan como Belady: el registro cuyo color se vuelve a usar mas
tarde, en el ultimo MOVE libre entre el ultimo uso del color viejo y el primero
del nuevo.  Los pixeles sin registro toman el color mas cercano presente.
"""
from pathlib import Path
import json
import sys

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / 'reference/original/src'
OUT = ROOT / 'assets/dpac_assets.h'
REPORT = ROOT / 'assets/dpac_assets-report.json'
FONT = ROOT / 'tests/fixtures/engine-oracle/dosbox-font8.bin'
FIN_WAIT = 70                       # linea del WAIT antes del flujo de FIN
FIN_M = 2                           # margen (pixeles) a cada lado del cambio
EXE = ROOT / 'reference/dpacman/PACMAN.EXE'
EGG_DS = 0x810                      # DS de PACMAN.EXE (segmento de carga)
SPECIAL = (146, 158, 248)
FRUITS = range(94, 99)
BAND_Y0, BAND_Y1 = 99, 111          # filas de la fruta (154,99) de 15x13


def rd(name):
    p = SRC / name
    if not p.is_file():
        p = next(q for q in SRC.iterdir() if q.name.upper() == name.upper())
    return p.read_bytes()


def load_sprites():
    files = {p.name.upper(): p for p in SRC.iterdir() if p.suffix.upper() == '.SPF'}
    names = [n.strip() for n in rd('PACMAN.DAT').decode('latin1').splitlines() if n.strip()]
    assert len(names) == 108, len(names)
    out = []
    for n in names:
        d = files[n.upper()].read_bytes()
        w, h = d[0], d[1]
        assert len(d) == 2 + w * h and 1 <= w <= 16, n
        out.append((w, h, d[2:]))
    return names, out


def canon_map(col, special=()):
    """indice -> representante (menor indice con el mismo triple)."""
    first = {}
    rep = [0] * 256
    for i in range(256):
        if i in special:
            rep[i] = i
            continue
        t = tuple(col[3 * i:3 * i + 3])
        first.setdefault(t, i)
        rep[i] = first[t]
    return rep


def interleave(slots_of_pixel):
    """lista de 64000 slots -> 40000 bytes intercalados."""
    out = bytearray(40000)
    for y in range(200):
        row = slots_of_pixel[y * 320:(y + 1) * 320]
        for p in range(5):
            base = y * 200 + p * 40
            for xb in range(40):
                v = 0
                for b in range(8):
                    if row[xb * 8 + b] >> p & 1:
                        v |= 128 >> b
                out[base + xb] = v
    return bytes(out)


def packbits(data):
    out = bytearray()
    i, n = 0, len(data)
    while i < n:
        j = i
        while j + 1 < n and data[j + 1] == data[i] and j - i < 127:
            j += 1
        if j > i:
            out += bytes([(257 - (j - i + 1)) & 255, data[i]])
            i = j + 1
            continue
        j = i
        while j < n and j - i < 128 and not (j + 2 < n and data[j] == data[j + 1] == data[j + 2]):
            j += 1
        out.append(j - i - 1)
        out += data[i:j]
        i = j
    return bytes(out)


def unpackbits(data, size):
    out = bytearray()
    i = 0
    while len(out) < size:
        c = data[i]; i += 1
        if c < 128:
            out += data[i:i + c + 1]; i += c + 1
        elif c > 128:
            out += bytes([data[i]]) * (257 - c); i += 1
    return bytes(out)


def carr(ctype, name, vals, per=24, attr=''):
    vals = list(vals)
    lines = []
    for k in range(0, len(vals), per):
        lines.append(','.join(str(v) for v in vals[k:k + per]))
    return 'static const %s %s[%d]%s = {\n%s};\n' % (ctype, name, len(vals), attr, ',\n'.join(lines))


# ---------------- FIN: copper a mitad de linea ----------------
# Modelo calibrado en WinUAE (A500 PAL, 5 planos lowres, DDF 0x38..0xD0, DIW
# 0x4881..0x10C1): 227 ciclos de color (cc) por linea; el copper lee en ciclos
# pares; en las lineas 72..271 el plano 5 ocupa el par G+6 de cada grupo
# G = 0x38 + 8n.  Un MOVE lee en dos pares libres y escribe en el segundo (w);
# el color nuevo se ve desde el pixel x = 2w - 129 de esa linea.  Tras un WAIT
# (v, h) el copper despierta en el primer par libre >= h - 2 y lee en el
# siguiente (fin_wake).  El ciclo 0xE2 nunca es del copper.
FIN_LINE = 227
FIN_V0 = 72
FIN_WM = 4          # WAIT: ciclos minimos entre su lectura y el objetivo


def fin_free(a):
    while True:
        v, cc = divmod(a, FIN_LINE)
        # cc 0xE2 is never granted to the copper (measured in WinUAE: a MOVE
        # stream shifts 2 cc on every other line without it).
        if cc % 2 == 0 and cc != 0xE2 and not (FIN_V0 <= v < FIN_V0 + 200 and 0x3E <= cc <= 0xD6 and (cc - 0x38) % 8 == 6):
            return a
        a += 1


def fin_wake(a):
    """Primera lectura tras WAIT con objetivo a (absoluto): la comparacion se
    cumple en a - 2, el copper gasta un par libre en despertar y lee en el
    siguiente (medido en WinUAE para h = 0x00..0xE0, con las 4 fases de la
    grilla de 8 ciclos dentro de la ventana de lectura)."""
    return fin_free(fin_free(a - 2) + 1)


def fin_grid(last_h):
    """Medios ciclos (H = 2a) en que escribe cada MOVE del flujo."""
    cp = FIN_WAIT * FIN_LINE + 2
    out = []
    while True:
        f2 = fin_free(fin_free(cp) + 1)
        if 2 * f2 > last_h:
            return out
        out.append(2 * f2)
        cp = f2 + 1


assert fin_wake(FIN_WAIT * FIN_LINE) == FIN_WAIT * FIN_LINE + 2


def fin_stream(fchg):
    """Instrucciones del flujo: los huecos de 2+ MOVE de relleno entre dos
    cambios se reemplazan por un WAIT que despierta al copper justo antes del
    par del cambio (fin_wake), asi el
    copper no ocupa el bus (el 68000 corre en CHIP) y el MOVE sigue en la
    misma grilla.  Solo WAIT con h <= 0xE0 (calibrado en WinUAE) y sin
    cruzar la linea 256 (el WAIT compara 8 bits de VP).  Devuelve, por cambio
    en orden, el prefijo (palabra WAIT impar o 2 * MOVE de relleno), el
    desplazamiento en bytes de su palabra de valor y el total de
    instrucciones."""
    pairs = []
    cp = FIN_WAIT * FIN_LINE + 2
    for _ in range(fchg[-1][0] + 1):
        f1 = fin_free(cp)
        f2 = fin_free(f1 + 1)
        pairs.append((f1, f2))
        cp = f2 + 1
    pre, off = [], []
    n, last = 0, -1
    for k, _, _ in fchg:
        gap = k - last - 1
        g2 = pairs[last + 1][1]
        a = None
        for t in (pairs[k][0], pairs[k][0] - 2, pairs[k][0] - 4, pairs[k][0] - 6):
            if (t % FIN_LINE) % 2 == 0 and fin_wake(t) == pairs[k][0]:
                a = t
                break
        if a is not None:
            v, h = divmod(a, FIN_LINE)
        if (a is not None and gap >= 2 and h <= 0xE0 and h % 2 == 0 and a - 2 >= g2 + FIN_WM
                and not (pairs[last + 1][0] // FIN_LINE < 256 <= v)):
            pre.append(((v & 255) << 8) | h | 1)
            n += 1
        else:
            pre.append(2 * gap)
            n += gap
        off.append(4 * (52 + n) + 2)
        n += 1
        last = k
    # comprobacion con el modelo: cada MOVE escribe en su par de la grilla
    cp = FIN_WAIT * FIN_LINE + 2
    for (k, _, _), w in zip(fchg, pre):
        if w & 1:
            v, h = w >> 8, w & 0xFE
            g1 = fin_free(cp)
            g2 = fin_free(g1 + 1)
            if g1 // FIN_LINE >= 256:
                v += 256
            a = v * FIN_LINE + h
            assert a - 2 >= g2 + FIN_WM
            cp = fin_free(a - 2) + 1
        else:
            for _ in range(w // 2):
                cp = fin_free(fin_free(cp) + 1) + 1
        f1 = fin_free(cp)
        f2 = fin_free(f1 + 1)
        assert (f1, f2) == pairs[k], (k, f1, f2, pairs[k])
        cp = f2 + 1
    return pre, off, n


def fin_patch_code(groups, offs, pal):
    """Codigo 68000 que, en un fundido de FIN.COL, calcula el valor de 12 bits
    de cada grupo con las tablas del paso (a3 = R << 8, a4 = G << 4, a5 = B,
    64 palabras cada una) y lo escribe en sus MOVE si cambio:
         move.w 2r(a3),d0 / or.w 2g(a4),d0 / or.w 2b(a5),d0
         cmp.w (a2)+,d0 / beq.w sig / move.w d0,-2(a2)
         move.w d0,off(a0) (uno por MOVE del grupo) ... sig: ... rts
    a0 = lista, a2 = ultimos valores escritos en esa lista."""
    code = []
    i = 0
    for c, n in groups:
        r, g, b = pal[3 * c:3 * c + 3]
        code += [0x302B, 2 * r, 0x806C, 2 * g, 0x806D, 2 * b, 0xB05A, 0x6700, 0]
        at = len(code) - 1                      # palabra de desplazamiento
        code += [0x3540, 0xFFFE]
        for o in offs[i:i + n]:
            assert 0 <= o <= 32767
            code += [0x3140, o]
        i += n
        code[at] = (2 * (len(code) - at)) & 0xFFFF   # destino - (beq + 2)
    assert i == len(offs)
    code.append(0x4E75)
    # comprobacion: interpretar el codigo con un paso de fundido cualquiera y
    # ultimos valores que coinciden en grupos alternos
    f = [(s * 15 + 31) // 63 for s in range(64)][::-1]
    tr, tg, tb = [v << 8 for v in f], [v << 4 for v in f], f
    vals = [tr[pal[3 * c]] | tg[pal[3 * c + 1]] | tb[pal[3 * c + 2]] for c, _ in groups]
    last = [v if j % 2 else 0xFFFF for j, v in enumerate(vals)]
    want, k = {}, 0
    for j, (_, n) in enumerate(groups):
        if vals[j] != last[j]:
            for o in offs[k:k + n]:
                want[o] = vals[j]
        k += n
    got, pc, a2, d0, z = {}, 0, 0, 0, False
    while code[pc] != 0x4E75:
        op = code[pc]
        if op == 0x302B:
            d0, pc = tr[code[pc + 1] // 2], pc + 2
        elif op == 0x806C:
            d0, pc = d0 | tg[code[pc + 1] // 2], pc + 2
        elif op == 0x806D:
            d0, pc = d0 | tb[code[pc + 1] // 2], pc + 2
        elif op == 0xB05A:
            z, a2, pc = d0 == last[a2], a2 + 1, pc + 1
        elif op == 0x6700:
            pc = pc + 1 + code[pc + 1] // 2 if z else pc + 2
        elif op == 0x3540:
            last[a2 - 1], pc = d0, pc + 2
        else:
            assert op == 0x3140
            got[code[pc + 1]], pc = d0, pc + 2
    assert got == want and a2 == len(groups) and last == vals
    return code


def fin_schedule(rows, dist):
    """rows: 200 filas de colores canonicos (0 = negro, en COLOR00)."""
    import bisect
    uses = {}
    for y in range(200):
        base = 454 * (FIN_V0 + y) + 129          # pixel (v, x): H = 454v + x + 129
        for x, c in enumerate(rows[y]):
            if c:
                uses.setdefault(c, []).append(base + x)
    grid = fin_grid(454 * (FIN_V0 + 199) + 129 + 319)
    used = [False] * len(grid)

    def nextuse(c, h):
        u = uses[c]
        i = bisect.bisect_right(u, h)
        return u[i] if i < len(u) else 1 << 40

    def lastuse(c, h):
        u = uses[c]
        i = bisect.bisect_left(u, h) - 1
        return u[i] if i >= 0 else -(1 << 40)

    def take(lo, hi):
        i = bisect.bisect_right(grid, hi) - 1
        while i >= 0 and grid[i] > lo:
            if not used[i]:
                used[i] = True
                return i
            i -= 1
        return None
    events = sorted((h, c) for c, us in uses.items() for h in us)
    regs = [None] * 32
    order = []
    for h, c in events:
        if c not in order:
            order.append(c)
        if len(order) == 31:
            break
    for i, c in enumerate(order):
        regs[i + 1] = c
    init = [0] + [c if c is not None else 0 for c in regs[1:]]
    where = {c: i for i, c in enumerate(regs) if c is not None and i}
    changes = []
    for h, c in events:
        if c in where:
            continue
        cands = sorted((-(nextuse(regs[s], h) if regs[s] is not None else 1 << 41), s,
                        (lastuse(regs[s], h) if regs[s] is not None else -(1 << 40)) + FIN_M)
                       for s in range(1, 32))
        for _, s, lo in cands:
            k = take(lo, h - FIN_M)
            if k is not None:
                if regs[s] is not None:
                    del where[regs[s]]
                regs[s] = c
                where[c] = s
                changes.append((k, s, c))
                break
    changes.sort()
    regs = list(init)
    wi = 0
    px = []
    exact = 0
    for y in range(200):
        base = 454 * (FIN_V0 + y) + 129
        for x, c in enumerate(rows[y]):
            h = base + x
            while wi < len(changes) and grid[changes[wi][0]] <= h:
                regs[changes[wi][1]] = changes[wi][2]
                wi += 1
            if c == 0:
                px.append(0)
                exact += 1
            elif c in regs[1:]:
                px.append(regs.index(c, 1))
                exact += 1
            else:
                px.append(min(range(32), key=lambda k: (dist(regs[k] if k else 0, c), k)))
    return init, changes, px, exact


def main():
    names, spr = load_sprites()
    lvl = rd('PACMAN.LVL')
    assert len(lvl) == 63327
    pac = rd('PACMAN.COL'); presen = rd('DPAC2.COL'); gameo = rd('GAMEO.COL'); fin = rd('FIN.COL')
    font = FONT.read_bytes()
    assert len(font) == 2048
    report = {}

    # ---------------- modo juego ----------------
    canon = canon_map(pac, SPECIAL)
    base = set()
    for k, (w, h, d) in enumerate(spr):
        if k in FRUITS:
            continue
        base |= {canon[i] for i in d if i}
    base.add(canon[79])
    base.discard(0)
    slots = [0] + sorted(base)                 # slot 0 = indice 0 (negro, transparente)
    assert len(slots) <= 32, len(slots)
    slot_of = [255] * 256
    for i in range(256):
        if canon[i] in slots:
            slot_of[i] = slots.index(canon[i])
    slot_of[0] = 0
    rep = slots + [0] * (32 - len(slots))
    report['game_base_slots'] = len(slots)

    def spr_slots(k):
        return {slot_of[i] for i in spr[k][2] if i}

    actor = set()
    p2 = set()
    for k in list(range(0, 16)) + list(range(25, 57)) + list(range(66, 76)) + [92, 103] + list(range(99, 103)):
        actor |= spr_slots(k)
    for k in range(76, 92):
        p2 |= spr_slots(k)
    p2 -= actor
    actor.add(0)
    mask = lambda s: sum(1 << v for v in s)

    # sprites: bloque A (mascara repetida por plano) y B (datos), h*5+1 palabras
    words = []
    table = []
    cache = {}
    for k, (w, h, d) in enumerate(spr):
        if k in FRUITS:
            table.append((w, h, 0xFFFF))
            continue
        a, b = [], []
        for y in range(h):
            m = 0
            pl = [0] * 5
            for x in range(w):
                i = d[y * w + x]
                if i:
                    m |= 0x8000 >> x
                    s = slot_of[i]
                    assert s != 255, (k, i)
                    for p in range(5):
                        if s >> p & 1:
                            pl[p] |= 0x8000 >> x
            a += [m] * 5
            b += pl
        a.append(0); b.append(0)
        sig = tuple(a + b)
        if sig not in cache:
            cache[sig] = len(words)
            words += a + b
        table.append((w, h, cache[sig]))
    assert len(words) < 0xFFFF

    # frutas: pixel = indice canonico (0 transparente)
    fruit = []
    for k in FRUITS:
        w, h, d = spr[k]
        assert (w, h) == (15, 13)
        fruit += [canon[i] if i else 0 for i in d]

    # verificacion de la franja de la fruta en los 100 niveles
    switch = {200: 18, 201: 20, 187: 19, 188: 17, 205: 16, 186: 21, 32: 22, 46: 23, 44: 24,
              181: 64, 198: 63, 202: 58, 203: 57, 204: 59, 208: 62, 210: 61, 185: 60, 206: 104,
              61: 65, 60: 106, 62: 107, 109: 105, 110: 93}
    worst = 0
    posicion = 12
    for nivel in range(1, 101):
        p = lvl[627 * nivel:627 * nivel + 627]
        used = set()
        for X in range(1, 29):
            for Y in range(1, 21):
                ch = p[4 + (Y - 1) * 29 + X]
                posicion = switch.get(ch, posicion)
                w, h, d = spr[posicion]
                for yy in range(h):
                    py = Y * 9 + yy
                    if BAND_Y0 <= py <= BAND_Y1:
                        used |= {slot_of[i] for i in d[yy * w:(yy + 1) * w] if i}
        for two in (0, 1):
            busy = used | actor | (p2 if two else set())
            for f in FRUITS:
                need = {canon[i] for i in spr[f][2] if i and slot_of[i] == 255}
                own = {slot_of[i] for i in spr[f][2] if i and slot_of[i] != 255}
                free_f = 32 - len(busy | own)
                worst = max(worst, len(need) + len(busy | own))
                assert len(need) <= free_f, (nivel, two, f, len(need), free_f)
    report['band_worst_slots'] = worst

    # ---------------- pantallas ----------------
    def screen(name, col):
        pix = rd(name)
        cn = canon_map(col)
        used = sorted({cn[i] for i in pix} - {0})
        sl = [0] + used
        assert len(sl) <= 32
        so = {v: n for n, v in enumerate(sl)}
        data = interleave([so[cn[i]] for i in pix])
        return packbits(data), sl + [0] * (32 - len(sl)), data

    sal_pk, sal_rep, sal_raw = screen('SALIDA.VGA', presen)
    gam_pk, gam_rep, gam_raw = screen('GAMEO.VGA', gameo)
    assert unpackbits(sal_pk, 40000) == sal_raw and unpackbits(gam_pk, 40000) == gam_raw

    # FIN: copper a mitad de linea (fin_schedule); colores canonicos por
    # triple de 12 bits (lo que muestra el Amiga), 0 = negro en COLOR00.
    pix = rd('FIN.VGA')

    def q4(i):
        return tuple((fin[3 * i + k] * 15 + 31) // 63 for k in range(3))
    # Representante de cada triple: el indice con mas pixeles (en los
    # fundidos el grupo toma su trayectoria de 6 bits).
    freq = [0] * 256
    for i in pix[:64000]:
        freq[i] += 1
    best = {}
    for i in range(256):
        if q4(i) not in best or freq[i] > freq[best[q4(i)]]:
            best[q4(i)] = i
    fcn = [best[q4(i)] for i in range(256)]
    fcn = [0 if q4(c) == (0, 0, 0) else c for c in fcn]
    rows = [[fcn[i] for i in pix[y * 320:(y + 1) * 320]] for y in range(200)]

    def dist(a, b):
        return sum((fin[3 * a + i] - fin[3 * b + i]) ** 2 for i in range(3))
    init, fchg, slots_px, exact = fin_schedule(rows, dist)
    fin_raw = interleave(slots_px)
    fin_pk = packbits(fin_raw)
    assert unpackbits(fin_pk, 40000) == fin_raw
    fin_pre, fin_soff, fin_nops = fin_stream(fchg)
    assert 4 * (fin_nops + 54) <= 40000, fin_nops      # cabe en MID / BACK
    assert all(fchg[k][0] < fchg[k + 1][0] for k in range(len(fchg) - 1))
    report['fin_exact_pixels'] = exact
    report['fin_changes'] = len(fchg)
    report['fin_waits'] = sum(w & 1 for w in fin_pre)
    fin_size = 4 * (54 + fin_nops)
    assert fin_size <= 32767                            # d16(a0) del parche
    fin_grp = sorted(((c, k, o) for (k, _, c), o in zip(fchg, fin_soff)))
    fin_runs = []
    for c, _, _ in fin_grp:
        if fin_runs and fin_runs[-1][0] == c and fin_runs[-1][1] < 255:
            fin_runs[-1][1] += 1
        else:
            fin_runs.append([c, 1])
    fin_groups = [[init[p], 1] for p in range(32)] + fin_runs
    fin_goff = [4 * (19 + p) + 2 for p in range(32)] + [o_ for _, _, o_ in fin_grp]
    fin_code = fin_patch_code(fin_groups, fin_goff, fin)
    report['fin_code_bytes'] = 2 * len(fin_code)
    assert 4 * (54 + fin_nops) < 65536
    report['fin_ops'] = fin_nops

    # ---------------- cartel de FSPRITE3 sin registrar ----------------
    # Show (0501:1106) llama al final a 0501:0000 con 0x7F (byte 0040:0017);
    # si estan todos, 0501:03ED: TextMode(3), XOR 0xFF de DS:0006..0FA5,
    # Move a B800:0000 (4000 bytes), GotoXY(1,24) y Halt(1).
    exe = EXE.read_bytes()
    base = int.from_bytes(exe[8:10], 'little') * 16 + EGG_DS * 16 + 6
    egg = bytes(b ^ 0xFF for b in exe[base:base + 4000])
    assert b'UNREGISTERED!' in egg[0::2]
    ega = [(0, 0, 0), (0, 0, 42), (0, 42, 0), (0, 42, 42), (42, 0, 0), (42, 0, 42), (42, 21, 0),
           (42, 42, 42), (21, 21, 21), (21, 21, 63), (21, 63, 21), (21, 63, 63), (63, 21, 21),
           (63, 21, 63), (63, 63, 21), (63, 63, 63)]

    def q12(c):
        return sum(((v * 15 + 31) // 63) << (8 - 4 * i) for i, v in enumerate(c))
    chars, attrs = egg[0::2], egg[1::2]
    glyphs = sorted(set(chars))
    gidx = {c: n for n, c in enumerate(glyphs)}
    # slots: un registro por color normal y uno por cada par (fg,bg) que
    # parpadea con fg != bg (bit 7: el fg se ve como el bg la mitad del tiempo)
    keys = sorted({('n', a & 15) for a in attrs} | {('n', (a >> 4) & 7) for a in attrs} |
                  {('b', a & 15, (a >> 4) & 7) for a in attrs if a & 0x80 and (a & 15) != (a >> 4) & 7})
    keys.sort(key=lambda k: (k[0] != 'n', k[1:]))
    eslot = {k: n for n, k in enumerate(keys)}
    assert len(eslot) <= 16, len(eslot)
    pal_on = [0] * 16
    pal_off = [0] * 16
    for k, n in eslot.items():
        pal_on[n] = q12(ega[k[1]])
        pal_off[n] = q12(ega[k[2]]) if k[0] == 'b' else pal_on[n]
    ecell = []
    for c, a in zip(chars, attrs):
        fg, bg = a & 15, (a >> 4) & 7
        f = eslot[('b', fg, bg)] if (a & 0x80 and fg != bg) else eslot[('n', fg)]
        ecell.append(f << 4 | eslot[('n', bg)])
    cur = 23 * 80                     # GotoXY(1,24)
    egg_font = [b for c in glyphs for b in font[c * 8:c * 8 + 8]]
    report['egg_glyphs'] = len(glyphs)
    report['egg_slots'] = len(eslot)

    # ---------------- salida ----------------
    o = []
    o.append('/* GENERADO por tools/generate_assets.py desde reference/original/src.\n'
             ' * No editar.  Double Pacman (c) 1994 Mauro Cifuentes, GPL-2.0. */\n')
    o.append('#ifndef DPAC_ASSETS_H\n#define DPAC_ASSETS_H\n#include <stdint.h>\n#include "chipmem.h"\n')
    o.append('#define DP_GAME_SLOTS %d\n#define DP_TEXT_SLOT %d\n'
             '#define DP_FIN_WAIT %d\n#define DP_FIN_OPS %d\n#define DP_FIN_NCHG %d\n#define DP_FIN_NG %d\n'
             % (len(slots), slot_of[79], FIN_WAIT, fin_nops, len(fchg), len(fin_groups)))
    o.append('#define DP_ACTOR_MASK 0x%08XUL\n#define DP_P2_MASK 0x%08XUL\n' % (mask(actor), mask(p2)))
    o.append('#define DP_SPR_BLIT 0x0000\n#define DP_SPR_FRUIT 0xFFFF\n')
    o.append('typedef struct { uint8_t w, h; uint16_t off; } dp_spr_t;\n')
    o.append(carr('uint8_t', 'dp_lvl', lvl, 40))
    for nm, c in (('dp_col_pacman', pac), ('dp_col_presen', presen), ('dp_col_gameo', gameo), ('dp_col_fin', fin)):
        o.append(carr('uint8_t', nm, c, 48))
    o.append(carr('uint8_t', 'dp_game_rep', rep))
    o.append(carr('uint8_t', 'dp_game_slot_of', slot_of, 32))
    o.append('static const dp_spr_t dp_spr[108] = {\n%s};\n' % ',\n'.join('{%d,%d,%d}' % t for t in table))
    o.append(carr('uint16_t', 'dp_spr_words', words, 16, ' DP_CHIP'))   # fuente del blitter
    o.append(carr('uint8_t', 'dp_fruit_pix', fruit, 15))
    o.append(carr('uint8_t', 'dp_salida_rep', sal_rep))
    o.append(carr('uint8_t', 'dp_gameo_rep', gam_rep))
    # Grupos de MOVE de color que llevan el mismo valor: los 32 colores de la
    # cabecera (MOVE 19..50) y los cambios agrupados por indice.  dp_fin_off:
    # desplazamiento en bytes de la palabra de valor de cada MOVE en la lista.
    o.append(carr('uint16_t', 'dp_fin_pre', fin_pre, 20))
    o.append(carr('uint8_t', 'dp_fin_reg', [r for _, r, _ in fchg], 40))
    o.append(carr('uint16_t', 'dp_fin_off', fin_goff, 20))
    o.append(carr('uint8_t', 'dp_fin_cidx', [c for c, _ in fin_groups], 40))
    o.append(carr('uint8_t', 'dp_fin_crun', [n for _, n in fin_groups], 40))
    o.append('/* Parche de valores de FIN en 68000 (fundido de FIN.COL): a0 = lista,\n'
             ' * a2 = ultimos valores, a3/a4/a5 = tablas R<<8, G<<4, B del paso. */\n')
    o.append(carr('uint16_t', 'dp_fin_code', fin_code, 16))
    o.append(carr('uint8_t', 'dp_pk_salida', sal_pk, 32))
    o.append(carr('uint8_t', 'dp_pk_gameo', gam_pk, 32))
    o.append(carr('uint8_t', 'dp_pk_fin', fin_pk, 32))
    o.append(carr('uint8_t', 'dp_font8', font[:1024], 32))
    o.append('#define DP_EGG_CURSOR %d\n' % cur)
    o.append(carr('uint8_t', 'dp_egg_font', egg_font, 32))
    o.append(carr('uint8_t', 'dp_egg_glyph', [gidx[c] for c in chars], 40))
    o.append(carr('uint8_t', 'dp_egg_attr', ecell, 40))
    o.append(carr('uint16_t', 'dp_egg_pal_on', pal_on, 16))
    o.append(carr('uint16_t', 'dp_egg_pal_off', pal_off, 16))
    o.append('#endif\n')
    OUT.write_text(''.join(o))
    sizes = dict(lvl=len(lvl), sprite_words_bytes=2 * len(words), fruit=len(fruit),
                 salida=len(sal_pk), gameo=len(gam_pk), fin=len(fin_pk), fin_changes=5 * len(fchg) + 2 * len(fin_groups) + 64 + 2 * len(fin_code),
                 font=1024, palettes=4 * 768, egg=len(egg_font) + 4000 + 64)
    report['bytes'] = sizes
    report['bytes_total'] = sum(sizes.values())
    report['fin_exact_percent'] = round(100.0 * exact / 64000, 2)
    report['sprites_unique'] = len(cache)
    REPORT.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    sys.exit(main())
