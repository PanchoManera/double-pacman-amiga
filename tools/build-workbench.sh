#!/bin/sh
# Ejecutable para Workbench: DoublePacman + DoublePacman.info en DIR_SALIDA.
#   sh tools/build-workbench.sh DIR_SALIDA
set -eu
out=${1:?output directory}
sh tools/build-amiga.sh "$out" platform/main.c
python3 tools/make_icon.py "$out/DoublePacman.info"
shasum -a 256 "$out/DoublePacman" "$out/DoublePacman.info"
