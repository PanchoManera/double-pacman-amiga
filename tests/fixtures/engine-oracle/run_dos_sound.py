"""Measure the original ghost and death sound routines under DOSBox.

    python3 run_dos_sound.py WORK_DIR double-pacman-original.zip

WORK_DIR receives the patched DPTRACE.EXE, the DOSBox configuration and
DOS-SOUND-TIMING.json. The ZIP is Mauro Cifuentes' official DOS release
(https://breadbingames.itch.io/double-pacman). DOSBox 0.74 is taken from
$DOSBOX, or from /Applications/dosbox.app on macOS.
"""
from pathlib import Path
import json, os, struct, subprocess, sys, zipfile

if len(sys.argv) != 3:
    raise SystemExit(__doc__)
p = Path(sys.argv[1]); p.mkdir(parents=True, exist_ok=True)
dosbox = os.environ.get('DOSBOX', '/Applications/dosbox.app/Contents/MacOS/DOSBox')
subprocess.run(['nasm', '-f', 'bin', str(Path(__file__).with_name('dos_sound.asm')), '-o', str(p / 'stub.bin')], check=True)

# Patch the trace stub into PACMAN.EXE and drop the relocations it covers.
b = bytearray(zipfile.ZipFile(sys.argv[2]).read('PACMAN.EXE'))
s = (p / 'stub.bin').read_bytes()
entry = 14711
table = struct.unpack_from('<H', b, 24)[0]
count = struct.unpack_from('<H', b, 6)[0]
rs = [struct.unpack_from('<HH', b, table + i * 4) for i in range(count)]
rs = [(o, g) for o, g in rs if not entry <= g * 16 + o < entry + len(s)]
struct.pack_into('<H', b, 6, len(rs))
for i, r in enumerate(rs):
    struct.pack_into('<HH', b, table + 4 * i, *r)
b[1904 + entry:1904 + entry + len(s)] = s
(p / 'DPTRACE.EXE').write_bytes(b)

env = os.environ.copy(); env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
runs = []
for cycles in (3000, 10000, 30000):
    for iteration in range(3):
        conf = p / 'dosbox.conf'
        conf.write_text(f'[sdl]\noutput=surface\n[dosbox]\nmachine=vgaonly\nmemsize=4\n[cpu]\ncore=normal\n'
                        f'cycles=fixed {cycles}\n[mixer]\nnosound=true\n[autoexec]\nmount c {p}\nc:\nDPTRACE.EXE\nexit\n')
        (p / 'TRACE.BIN').unlink(missing_ok=True)
        subprocess.run([dosbox, '-conf', str(conf), '-noconsole'], env=env, capture_output=True, timeout=30, check=True)
        v = struct.unpack('<6H', (p / 'TRACE.BIN').read_bytes())
        runs.append(dict(cycles=cycles, iteration=iteration, ticks1ms=v[1],
                         ghost_ms=((v[4] - v[3]) % 6000) * 10, death_ms=((v[5] - v[4]) % 6000) * 10))
        print(runs[-1], flush=True)
(p / 'DOS-SOUND-TIMING.json').write_text(json.dumps({
    'scope': 'Original ghost routine 030a and death 03df, calibrated wait_ms with ms_beep1; DOSBox 0.74-3-3; DOS centisecond clock',
    'runs': runs}, indent=2))
