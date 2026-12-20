# Double Pacman for Amiga

![Double Pacman running on an Amiga, level 1](docs/images/amiga-level-1.png)

**Double Pacman** is a two-player Pac-Man written by **Mauro Cifuentes** in 1994,
in Turbo Pascal 5 on a 286 PC. Two players share the maze at the same time,
across 100 levels, either cooperating or competing.
This repository is its **Amiga conversion**, made in 2026 by **Pancho Manera**
for [PAL-N Studios](https://palnstudios.com/double-pacman).

- Original game: <https://breadbingames.itch.io/double-pacman> (Breadbin Games)
- Original source code: <https://github.com/moonorongo/doublePalman>
- Amiga downloads (ADF and Workbench LHA): <https://palnstudios.com/double-pacman>

## Faithful to the original

The game engine in `src/orig/` is a literal C translation of `PACMAN.PAS`. A
Pascal oracle built from Mauro's own code with Free Pascal runs the same
scenarios, and the two traces must match exactly: levels, ghosts, score,
random numbers, palette changes and every screen of the program. The Amiga
layer in `platform/` replays the original DOS timeline, so speed, fades and
the PC speaker sounds (played through Paula) follow the original.

## Running it

- **Bootable disk** (`DoublePacman.adf`): Amiga 500 with 512 KB, Kickstart 1.3 or newer.
- **Workbench** (`DoublePacman` + `DoublePacman.info`): double-click the icon,
  or run `DoublePacman` from the Shell. About 180 KB of Chip RAM and 380 KB
  of total free memory.

68000 or better, OCS/ECS/AGA, PAL 50 Hz.

| Key | Action |
|---|---|
| F1 / F2 / F3 | One player / two players cooperative / two players competitive |
| Cursor keys | Yellow player |
| W A S D | Blue player |
| F5 (title screen) | Keyboard, keyboard + joystick, or two joysticks |
| Esc | In a game, back to the title screen; on the title screen, quit |

`DoublePacman cheat` and `DoublePacman test` (choose the starting level) work
as in the original.

## Building

Requirements: `m68k-elf-gcc` (tested with GCC 16.2), Python 3, and
[amitools](https://github.com/cnvogelg/amitools) for disk images.
Clone with the original sources:

```sh
git clone --recurse-submodules https://github.com/PanchoManera/double-pacman-amiga.git
```

```sh
python3 tools/generate_assets.py            # assets/dpac_assets.h from the original data
sh tools/build-workbench.sh out             # out/DoublePacman and out/DoublePacman.info
sh tools/build-boot.sh out                  # out/Execute, the disk launcher
python3 tools/build-adf.py out/DoublePacman.adf --game out/DoublePacman --launcher out/Execute
```

## Testing

```sh
sh tests/host/run.sh                        # the Amiga layer on the host, against an emulated chipset
python3 -m unittest discover -s tests -p 'test_*.py'
sh tests/oracle/run_diff.sh                 # Pascal oracle vs C engine (needs Free Pascal 3.2)
```

`tests/boot_launcher_test.py` needs [machine68k](https://pypi.org/project/machine68k/)
and `tests/check_boot_adf.py` needs amitools.

## Layout

| Path | Contents |
|---|---|
| `src/orig/` | The engine: literal translation of `PACMAN.PAS` |
| `platform/` | Amiga layer: startup, OCS video, Paula sound, keyboard and joysticks |
| `tools/` | Asset generator, ELF to Amiga hunk converter, icon, disk builder |
| `assets/` | Generated graphics, levels and palettes (`tools/generate_assets.py`) |
| `tests/` | Host bench, Pascal oracle, scenarios and timing checks |
| `reference/dpacman/` | Mauro's official DOS release, the input of the asset generator |
| `reference/original/` | Mauro's original source code (git submodule) |
| `docs/` | Development notes, see [docs/README.md](docs/README.md) |

## License

GNU General Public License, version 2 — see [LICENSE](LICENSE).
Double Pacman © 1994 Mauro Cifuentes. Amiga conversion © 2026 Pancho Manera.
