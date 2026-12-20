#!/usr/bin/env python3
"""Generate the minimally patched copies of the original Turbo Pascal sources
used by the oracle (tests/oracle/pascal/oracle.pas).

Usage: gen_patched.py <original_src_dir> <build_dir>

Every patch is an exact byte-anchored replacement that must match exactly
once; otherwise the script aborts. Original bytes (CP437) are preserved: the
files are handled as bytes, never re-encoded. A manifest with the SHA-256 of
every original and generated file is written to <build_dir>/patches.json.
See tests/oracle/pascal/README.md for the justification of each patch.
"""
import hashlib
import json
import sys
from pathlib import Path

# SHA-256 of the originals this patch set was written against.
EXPECTED = {
    "PACMAN.PAS": "b930c5b1d74c7a9509966a07ce702618b49938a79a372de646ce66fe399577d4",
    "CICLO1.INC": "c98c7a5e4f4c9d199219c33bd15be9bca9976937cb4c9c277781121c7a584686",
    "MONSTER1.INC": "69efcf51b68f01dd5beb387f966e3102314dbe73d8b4f93e7e236a8f8a4159a4",
    "PAC2.PAS": "916bb66c3d138948f6188c5bb075e8ca3846f5223d9112020c13a1cdbe2f9f0a",
}

# (id, file, old, new). New text never adds or removes a line break, so the
# line numbers of the generated copies equal the originals'.
PATCHES = [
    ("P1", "PACMAN.PAS",
     b"USES multitec,pac2,CRT,FSPRITE3,dos;",
     b"USES multitec,pac2,CRT,FSPRITE3,dos,otrace; {ORACLE P1}"),
    ("P2", "PACMAN.PAS",
     b"begin\n    dummy := 0;\n",
     b"begin otr_wait(ms); exit; {ORACLE P2}\n    dummy := 0;\n"),
    ("P3a", "PACMAN.PAS",
     b"begin;\nfor t := 3 to 7 do\n",
     b"begin; otr_block_begin('sonido_fantasma'); {ORACLE P3}\nfor t := 3 to 7 do\n"),
    ("P3b", "PACMAN.PAS",
     b"until f > (t + 3) * 100;\nend;\n\nnosound;\nend;\n",
     b"until f > (t + 3) * 100;\nend;\n\nnosound;\notr_block_end; end; {ORACLE P3}\n"),
    ("P4a", "PACMAN.PAS",
     b"procedure me_cagastes;\nvar\n   f : word;\nbegin;\n",
     b"procedure me_cagastes;\nvar\n   f : word;\nbegin; otr_block_begin('me_cagastes'); {ORACLE P4}\n"),
    ("P4b", "PACMAN.PAS",
     b"          sound (f * 3);\n\t  wait_a_little_bit;\n      end;\nnosound;\nend;\n",
     b"          sound (f * 3);\n\t  wait_a_little_bit;\n      end;\nnosound;\notr_block_end; end; {ORACLE P4}\n"),
    ("P5", "PACMAN.PAS",
     b"procedure muestra_vidas;\nbegin;\n",
     b"procedure muestra_vidas;\nbegin; otr_muestra_vidas; {ORACLE P5}\n"),
    ("P7a", "CICLO1.INC",
     b"repeat\nWaitRetrace;\ninc (c_principal);\n",
     b"repeat\notr_iter_begin; WaitRetrace; {ORACLE P7}\ninc (c_principal);\n"),
    ("P7b", "CICLO1.INC",
     b"until (presionada[1] or ((vidas = 0) and (vidas2 = 0)) or (cantidad = 0));\n",
     b"otr_iter_end; {ORACLE P7} until (presionada[1] or ((vidas = 0) and (vidas2 = 0)) or (cantidad = 0));\n"),
    ("P8", "MONSTER1.INC",
     b"   x,y : byte;\n\nbegin;\nposXY (m,x,y);\n",
     b"   x,y : byte;\n\nbegin; direccion := otr_tp_stack_byte; {ORACLE P8}\nposXY (m,x,y);\n"),
    # P10: load_screen emite 'E load_screen <nombre>' (solo traza).
    ("P10", "PACMAN.PAS",
     b"begin;\nassign (ffile,nombre);\n",
     b"begin; otr_event('load_screen ' + nombre); {ORACLE P10}\nassign (ffile,nombre);\n"),
    # P13: punto del epilogo de players2 (despues del until externo, donde
    # presionada[] ya no se lee): el driver aplica 'epikeys'.
    ("P13", "PACMAN.PAS",
     b"until (((vidas = 0) and (vidas2 = 0)) or salida or (nivel = 101));\n",
     b"until (((vidas = 0) and (vidas2 = 0)) or salida or (nivel = 101)); otr_epilogo; {ORACLE P13}\n"),
    # ---- P6: el bloque principal pasa a ser 'procedure otr_programa' ----
    ("P6a", "PACMAN.PAS",
     b"\nbegin;\n\tticks := getAverageTicks(5);\n",
     b"\nprocedure otr_programa; begin; {ORACLE P6}\n\tticks := getAverageTicks(5);\n"),
    ("P6b", "PACMAN.PAS",
     b"\twriteln ('Ahhh!!! DOS Again!...');\n\nend.\n",
     b"\twriteln ('Ahhh!!! DOS Again!...');\n\nend; {ORACLE P6}\n"),
    ("P6c", "PACMAN.PAS",
     b"\tgetmem(Pantalla,sizeof(panta));\n",
     b"\totr_pantalla_hook_call; {ORACLE P6: getmem -> arena de oracle.pas}\n"),
    ("P6d", "PACMAN.PAS",
     b"\tif paramstr(1) = 'cheat' then cheat_mode := true;\n",
     b"\tif otr_param1 = 'cheat' then cheat_mode := true; {ORACLE P6}\n"),
    ("P6e", "PACMAN.PAS",
     b"\tif paramstr(1) = 'test' then\n",
     b"\tif otr_param1 = 'test' then {ORACLE P6}\n"),
    ("P6f", "PACMAN.PAS",
     b"\t  readln (nivini);\n",
     b"\t  nivini := otr_nivini; {ORACLE P6: readln}\n"),
    ("P6g", "PACMAN.PAS",
     b"\tfreemem(Pantalla,sizeof(panta));\n",
     b"\t{ORACLE P6: freemem omitido, Pantalla apunta al arena}\n"),
    # P11/P12: iteracion del menu (igual que P7 para main_loop2).
    ("P11", "PACMAN.PAS",
     b"\tWaitRetrace;\n\tinc (conta_intercambio);\n",
     b"\totr_menu_begin; WaitRetrace; {ORACLE P11}\n\tinc (conta_intercambio);\n"),
    ("P12", "PACMAN.PAS",
     b"\tuntil presionada[1];\n\tFade_to_black (presen_col);\n",
     b"\totr_menu_end; until presionada[1]; {ORACLE P12}\n\tFade_to_black (presen_col);\n"),
]

# P9: nombres de archivo en minusculas -> nombre real del disco (DOS no
# distingue mayusculas; un volumen que si las distingue daria error de E/S).
# (literal, reemplazo, cantidad exacta de apariciones)
P9 = [
    (b"'pacman.ini'", b"'PACMAN.INI'", 1),
    (b"(records,'pacman.rec')", b"(records,'PACMAN.REC')", 1),
    (b"'fin.col'", b"'FIN.COL'", 1),
    (b"'fin.vga'", b"'FIN.VGA'", 1),
    (b"'gameo.col'", b"'GAMEO.COL'", 1),
    (b"'gameo.vga'", b"'GAMEO.VGA'", 1),
    (b"'dpac2.col'", b"'DPAC2.COL'", 2),
    (b"'salida.vga'", b"'SALIDA.VGA'", 2),
]

# P6 (a-g): the program's main block becomes 'procedure otr_programa' so that
# oracle.pas can run either players2 alone (classic scenarios) or the whole
# program with its menu ('menu 1' scenarios).

OUT_NAMES = {
    "PACMAN.PAS": "pacman_decls.inc",
    "CICLO1.INC": "CICLO1.INC",
    "MONSTER1.INC": "monster1.inc",
    "PAC2.PAS": "pac2.pas",
}


def sha(b):
    return hashlib.sha256(b).hexdigest()


def main():
    src = Path(sys.argv[1])
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    data = {}
    manifest = {"originals": {}, "generated": {}, "patches": []}
    for name, digest in EXPECTED.items():
        b = (src / name).read_bytes()
        if sha(b) != digest:
            sys.exit(f"gen_patched: {name} sha256 {sha(b)} != expected {digest}")
        data[name] = b
        manifest["originals"][name] = digest
    for pid, name, old, new in PATCHES:
        n = data[name].count(old)
        if n != 1:
            sys.exit(f"gen_patched: patch {pid} anchor found {n} times in {name}")
        if old.count(b"\n") != new.count(b"\n"):
            sys.exit(f"gen_patched: patch {pid} changes line count")
        data[name] = data[name].replace(old, new)
        manifest["patches"].append({"id": pid, "file": name,
                                    "old": old.decode("latin-1"),
                                    "new": new.decode("latin-1")})
    for old, new, cnt in P9:
        n = data["PACMAN.PAS"].count(old)
        if n != cnt:
            sys.exit(f"gen_patched: patch P9 {old!r} found {n} times, expected {cnt}")
        data["PACMAN.PAS"] = data["PACMAN.PAS"].replace(old, new)
        manifest["patches"].append({"id": "P9", "file": "PACMAN.PAS",
                                    "old": old.decode("latin-1"),
                                    "new": new.decode("latin-1"), "count": cnt})
    for name, outname in OUT_NAMES.items():
        (out / outname).write_bytes(data[name])
        manifest["generated"][outname] = sha(data[name])
    (out / "patches.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n")
    print(f"gen_patched: {len(PATCHES) + len(P9)} patches applied into {out}")


if __name__ == "__main__":
    main()
