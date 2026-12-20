#!/usr/bin/env python3
# GPL-2.0-or-later.  Arma DoublePacman.info (icono de herramienta de Workbench)
# a partir del icono original del juego, reference/dpacman/dpacman.ico
# (48x48, 16 colores, Windows).
#
#   python3 tools/make_icon.py SALIDA.info [--preview DIR]
#
# El .info lleva dos imagenes:
#  - Clasica de 2 planos (4 colores de Workbench), que leen todas las
#    versiones (1.3 en adelante).  Ancho al doble: los pixeles del Workbench
#    PAL de 640x256 son el doble de altos que de anchos.  Colores pensados
#    para la paleta de 2.x/3.x (gris, negro, blanco, azul).
#  - GlowIcon (FORM ICON, OS 3.5 en adelante, 3.2, AROS, MorphOS, OS4) con
#    los colores y pixeles exactos del original, sin marco agregado.
import argparse
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ICO = ROOT / 'reference' / 'dpacman' / 'dpacman.ico'

TRANSP = 13          # indice libre de la paleta original (duplicado de negro)
NCOLORS = 14         # 0..12 del original + transparente
STACK = 8192


def read_ico(path):
    d = path.read_bytes()
    _, typ, n = struct.unpack('<HHH', d[:6])
    w, h, _, _, _, bpp, size, off = struct.unpack('<BBBBHHII', d[6:22])
    if typ != 1 or n != 1 or bpp != 4:
        raise SystemExit('icono inesperado')
    b = d[off:off + size]
    hs = struct.unpack('<I', b[:4])[0]
    pal = [tuple(b[hs + i * 4:hs + i * 4 + 3][::-1]) for i in range(16)]
    px = b[hs + 64:]
    stride = ((w * 4 + 31) // 32) * 4
    mstride = ((w + 31) // 32) * 4
    xor, andm = px[:stride * h], px[stride * h:stride * h + mstride * h]
    img = []
    for y in range(h):
        ry = h - 1 - y                        # BMP: de abajo hacia arriba
        row = xor[ry * stride:(ry + 1) * stride]
        mr = andm[ry * mstride:(ry + 1) * mstride]
        line = []
        for x in range(w):
            if (mr[x // 8] >> (7 - x % 8)) & 1:
                line.append(TRANSP)
            else:
                line.append((row[x // 2] >> (4 if x % 2 == 0 else 0)) & 15)
        img.append(line)
    if any(v >= NCOLORS and v != TRANSP for line in img for v in line):
        raise SystemExit('el icono usa colores fuera de 0..12')
    return w, h, pal, img


# Pluma clasica por color original (paleta 2.x/3.x: 0 gris, 1 negro,
# 2 blanco, 3 azul).  Fondo negro y marco azul; fantasma rojo y pacman
# amarillo en blanco, pacman y fantasma azules en azul; bordes oscuros en
# gris; ojos y boca contrastados con el cuerpo.
CLASSIC = {
    TRANSP: 0,
    0: 1,    # fondo / pupilas
    5: 3,    # marco rojo
    7: 2,    # fantasma rojo
    4: 0,    # borde del fantasma rojo
    9: 3,    # pacman azul
    6: 0,    # borde del pacman azul
    2: 3,    # fantasma azul
    1: 0,    # borde del fantasma azul
    3: 1,    # boca del fantasma azul
    10: 2,   # ojo del fantasma azul
    11: 2,   # pacman amarillo
    8: 0,    # borde del pacman amarillo
}


def classic_pixels(img):
    """Mapa a 4 plumas y ancho doble.  El blanco de los ojos (12) depende
    del cuerpo que lo rodea."""
    h, w = len(img), len(img[0])
    out = []
    for y in range(h):
        line = []
        for x in range(w):
            v = img[y][x]
            if v == 12:
                body = next((img[y][x + d] for d in (1, -1, 2, -2, 3, -3)
                             if 0 <= x + d < w and img[y][x + d] not in (0, 12)), 7)
                p = {7: 3, 9: 2, 2: 2, 11: 1}.get(body, 2)
            else:
                p = CLASSIC[v]
            line += [p, p]
        out.append(line)
    return out


def planes(pix, depth):
    h, w = len(pix), len(pix[0])
    words = (w + 15) // 16
    data = bytearray()
    for pl in range(depth):
        for y in range(h):
            row = bytearray(words * 2)
            for x in range(w):
                if (pix[y][x] >> pl) & 1:
                    row[x // 8] |= 0x80 >> (x % 8)
            data += row
    return bytes(data)


def rle_encode(values, depth):
    """RLE de bits de los GlowIcons: control de 8 bits; 0..127 copia n+1
    valores, 129..255 repite el siguiente 257-n veces."""
    bits = []

    def put(v, n):
        for i in range(n - 1, -1, -1):
            bits.append((v >> i) & 1)

    i, n = 0, len(values)
    while i < n:
        run = 1
        while i + run < n and run < 128 and values[i + run] == values[i]:
            run += 1
        if run >= 2:
            put(257 - run, 8)
            put(values[i], depth)
            i += run
            continue
        j = i
        while j < n and j - i < 128:
            if j + 1 < n and values[j + 1] == values[j]:
                break
            j += 1
        if j == i:
            j = i + 1
        put(j - i - 1, 8)
        for v in values[i:j]:
            put(v, depth)
        i = j
    while len(bits) % 8:
        bits.append(0)
    return bytes(int(''.join(map(str, bits[k:k + 8])), 2) for k in range(0, len(bits), 8))


def rle_decode(data, depth, count):
    bits = ''.join(f'{b:08b}' for b in data)
    pos, out = 0, []

    def get(n):
        nonlocal pos
        v = int(bits[pos:pos + n], 2)
        pos += n
        return v

    while len(out) < count:
        c = get(8)
        if c < 128:
            out += [get(depth) for _ in range(c + 1)]
        elif c > 128:
            v = get(depth)
            out += [v] * (257 - c)
    return out[:count]


def chunk(cid, data):
    c = cid + struct.pack('>I', len(data)) + data
    return c + (b'\0' if len(data) & 1 else b'')


def imag(pixels, palette, depth):
    flat = [v for line in pixels for v in line]
    img = rle_encode(flat, depth)
    assert rle_decode(img, depth, len(flat)) == flat
    pal = b''.join(bytes(c) for c in palette)
    hdr = struct.pack('>BBBBBBHH', TRANSP, len(palette) - 1, 0x03, 1, 0, depth,
                      len(img) - 1, len(pal) - 1)
    return chunk(b'IMAG', hdr + img + pal)


def glowicon(img, pal):
    w, h = len(img[0]), len(img)
    palette = [pal[i] for i in range(NCOLORS)]
    # Seleccionado: el mismo dibujo, 35 % mas claro (como el realce de 3.5).
    sel = [tuple(min(255, c + (255 - c) * 35 // 100) for c in rgb) for rgb in palette]
    face = chunk(b'FACE', struct.pack('>BBBBH', w - 1, h - 1, 1, 0x11, NCOLORS * 3 - 1))
    body = b'ICON' + face + imag(img, palette, 4) + imag(img, sel, 4)
    return b'FORM' + struct.pack('>I', len(body)) + body


def diskobject(pix):
    h, w = len(pix), len(pix[0])
    gadget = struct.pack('>IhhhhHHHIIIiIHI',
                         0, 0, 0, w, h,
                         0x0004,          # GADGIMAGE, realce por complemento
                         0x0003,          # RELVERIFY | GADGIMMEDIATE
                         0x0001,          # BOOLGADGET
                         1, 0, 0, 0, 0, 0,
                         1)               # UserData: revision de WB 2.0
    do = struct.pack('>HH', 0xE310, 1) + gadget + struct.pack(
        '>BBIIiiIII', 3, 0, 0, 0,       # WBTOOL, sin DefaultTool ni ToolTypes
        -0x80000000, -0x80000000,       # NO_ICON_POSITION
        0, 0, STACK)
    assert len(do) == 78
    image = struct.pack('>hhhhhIBBI', 0, 0, w, h, 2, 1, 3, 0, 0)
    return do + image + planes(pix, 2)


def png(path, rows, scale=(4, 4)):
    sx, sy = scale
    raw = b''
    for row in rows:
        line = b''.join(bytes(c) * sx for c in row)
        raw += (b'\0' + line) * sy
    w, h = len(rows[0]) * sx, len(rows) * sy

    def ch(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                     + ch(b'IDAT', zlib.compress(raw)) + ch(b'IEND', b''))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('output', type=Path)
    ap.add_argument('--preview', type=Path)
    a = ap.parse_args()
    w, h, pal, img = read_ico(ICO)
    pix = classic_pixels(img)
    a.output.write_bytes(diskobject(pix) + glowicon(img, pal))
    print(f'{a.output}: {a.output.stat().st_size} bytes, clasico {len(pix[0])}x{len(pix)}x2, '
          f'GlowIcon {w}x{h} {NCOLORS} colores')
    if a.preview:
        a.preview.mkdir(parents=True, exist_ok=True)
        wb3 = [(0xaa, 0xaa, 0xaa), (0, 0, 0), (0xff, 0xff, 0xff), (0x66, 0x88, 0xbb)]
        wb13 = [(0x00, 0x55, 0xaa), (0xff, 0xff, 0xff), (0, 0, 0), (0xff, 0x88, 0x00)]
        png(a.preview / 'clasico-wb3.png', [[wb3[p] for p in r] for r in pix], (2, 4))
        png(a.preview / 'clasico-wb13.png', [[wb13[p] for p in r] for r in pix], (2, 4))
        bg = (0x95, 0x95, 0x95)
        png(a.preview / 'glowicon.png', [[bg if v == TRANSP else pal[v] for v in r] for r in img])


if __name__ == '__main__':
    main()
