#!/usr/bin/env python3
"""ELF32/m68k enlazado en 0 con --emit-relocs -> ejecutable AmigaDOS.

Hunks (los que existan, en este orden):
  CODE      .text/.rodata/.data            cualquier memoria
  DATA      .chipdata (DP_CHIP)            MEMF_CHIP
  BSS       .chipbss  (DP_CHIP_BSS)        MEMF_CHIP
  BSS       .bss                           cualquier memoria
Solo lo que leen el blitter, el copper o Paula pide CHIP (platform/chipmem.h):
el codigo y los datos del CPU pueden ir a la memoria de expansion, y el juego
entra desde Workbench en maquinas con 512 KB de CHIP y algo de ampliacion.

Un programa sin secciones CHIP (el lanzador Execute) sale como antes: un
HUNK_CODE en CHIP, con un BSS chico (<= SMALL_BSS) relleno con ceros, o
HUNK_CODE + HUNK_BSS, ambos en CHIP.
LoadSeg deja los BSS en cero.
"""
import argparse
import struct
from pathlib import Path

U = lambda n: struct.pack('>I', n)
CHIP = 0x40000000
SMALL_BSS = 256
GROUPS = {'.text': 'code', '.rodata': 'code', '.data': 'code',
          '.chipdata': 'chipdata', '.chipbss': 'chipbss', '.bss': 'bss'}
ORDER = ('code', 'chipdata', 'chipbss', 'bss')
KIND = {'code': 1001, 'chipdata': 1002, 'chipbss': 1003, 'bss': 1003}


def convert(d, report=None):
    if d[:6] != b'\x7fELF\x01\x02':
        raise ValueError('Expected BE ELF32')
    h = struct.unpack_from('>HHIIIIIHHHHHH', d, 16)
    if h[1] != 4:
        raise ValueError('Expected m68k')
    ss = [struct.unpack_from('>IIIIIIIIII', d, h[5] + i * h[10]) for i in range(h[11])]
    shstr = ss[h[12]]

    def name(s):
        o = shstr[4] + s[0]
        return d[o:d.index(b'\0', o)].decode()

    group = {}
    for i, s in enumerate(ss):
        if s[2] & 2 and s[5]:
            g = GROUPS.get(name(s))
            if g is None:
                raise ValueError('Seccion inesperada ' + name(s))
            group[i] = g
    if min(ss[i][3] for i in group) != 0:
        raise ValueError('Link at zero')
    chip = any(g.startswith('chip') for g in group.values())

    # Imagen plana de todo lo que tiene contenido (CODE y DATA CHIP)
    prog = [i for i in group if ss[i][1] != 8]
    flat = bytearray(max(ss[i][3] + ss[i][5] for i in prog))
    for i in prog:
        s = ss[i]
        flat[s[3]:s[3] + s[5]] = d[s[4]:s[4] + s[5]]

    span = {}
    for i, g in group.items():
        a, b = ss[i][3], ss[i][3] + ss[i][5]
        lo, hi = span.get(g, (a, b))
        span[g] = (min(lo, a), max(hi, b))
    if span['code'][0] != 0:
        raise ValueError('CODE must start at 0')
    if any(ss[i][1] == 8 for i, g in group.items() if g in ('code', 'chipdata')) or \
       any(ss[i][1] != 8 for i, g in group.items() if g in ('chipbss', 'bss')):
        raise ValueError('Tipo de seccion inesperado')

    fold = not chip and 'bss' in span and span['bss'][1] - span['bss'][0] <= SMALL_BSS
    if fold:                                  # el lanzador: un solo hunk
        span['code'] = (0, span['bss'][1])
        flat += bytes(max(0, span['bss'][1] - len(flat)))
        del span['bss']
        for i in list(group):
            if group[i] == 'bss':
                group[i] = 'code'
    hunks = [g for g in ORDER if g in span]
    base = {g: span[g][0] for g in hunks}
    size = {g: (span[g][1] - span[g][0] + 3) & ~3 for g in hunks}
    for a, b in zip(hunks, hunks[1:]):
        if span[a][1] > span[b][0]:
            raise ValueError('Hunks solapados %s/%s' % (a, b))

    def hunk_at(addr):
        for g in hunks:
            if base[g] <= addr < base[g] + size[g]:
                return g
        raise ValueError('Direccion fuera de los hunks %#x' % addr)

    data = {g: bytearray(flat[base[g]:base[g] + size[g]].ljust(size[g], b'\0'))
            for g in hunks if g in ('code', 'chipdata')}
    rr = {g: {t: [] for t in hunks} for g in hunks}
    for s in ss:
        if s[1] not in (4, 9) or not ss[s[7]][2] & 2:
            continue
        sym = ss[s[6]]
        for pos in range(s[4], s[4] + s[5], s[9]):
            off, info = struct.unpack_from('>II', d, pos)
            kind = info & 255
            ndx = struct.unpack_from('>H', d, sym[4] + (info >> 8) * sym[9] + 14)[0]
            if kind == 1:
                if ndx == 0xfff1:
                    continue
                if ndx not in group:
                    raise ValueError('Relocacion a seccion %d desconocida' % ndx)
                g, t = hunk_at(off), group[ndx]
                if g not in data or off + 4 > base[g] + size[g]:
                    raise ValueError('Relocacion fuera de datos en %#x' % off)
                val = struct.unpack_from('>I', flat, off)[0]
                if not base[t] <= val <= base[t] + size[t]:
                    raise ValueError('Relocacion %#x -> %#x fuera de %s' % (off, val, t))
                struct.pack_into('>I', data[g], off - base[g], val - base[t])
                rr[g][t].append(off - base[g])
            elif kind not in (0, 4, 5, 6):
                raise ValueError('Unsupported relocation ' + str(kind))

    mem = {g: CHIP if (not chip or g.startswith('chip')) else 0 for g in hunks}
    n = len(hunks)
    out = U(1011) + U(0) + U(n) + U(0) + U(n - 1) + b''.join(U(size[g] // 4 | mem[g]) for g in hunks)
    for g in hunks:
        out += U(KIND[g]) + U(size[g] // 4)
        if g in data:
            out += bytes(data[g])
            if any(rr[g].values()):
                out += U(1004)
                for t in hunks:
                    if rr[g][t]:
                        out += U(len(rr[g][t])) + U(hunks.index(t)) + b''.join(U(v) for v in sorted(rr[g][t]))
                out += U(0)
        out += U(1010)
    if report is not None:
        report.update(hunks=' + '.join('%s %d%s' % (g, size[g], ' CHIP' if mem[g] else '') for g in hunks),
                      chip_bytes=sum(size[g] for g in hunks if mem[g]),
                      total_bytes=sum(size.values()),
                      relocs=sum(len(v) for r in rr.values() for v in r.values()),
                      file_bytes=len(out))
    return out


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('source', type=Path)
    p.add_argument('output', type=Path)
    a = p.parse_args()
    info = {}
    a.output.write_bytes(convert(a.source.read_bytes(), info))
    print('%(hunks)s; CHIP %(chip_bytes)d de %(total_bytes)d bytes, '
          '%(relocs)d relocs, file %(file_bytes)d bytes' % info)
