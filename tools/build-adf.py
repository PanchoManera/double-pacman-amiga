#!/usr/bin/env python3
"""Build a DOS0 bootable candidate using only this project's GPL programs.
The output path must not exist; the tool never overwrites a disk image.
No Workbench Execute/Avail or ROM is distributed.
"""
import argparse,subprocess,sys,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('output',type=Path);p.add_argument('--game',required=True,type=Path);p.add_argument('--launcher',required=True,type=Path);a=p.parse_args()
if a.output.exists():raise SystemExit('Refusing to overwrite an existing disk image')
def cmd(*args):subprocess.run([sys.executable,'-m','amitools.tools.xdftool',str(a.output),*map(str,args)],check=True)
cmd('create','size=880Ki','+','format','DoublePacman','DOS0','+','boot','install','boot1x','+','makedir','c','+','makedir','s')
cmd('write',a.game,'DoublePacman');cmd('write',a.launcher,'c/Execute')
with tempfile.TemporaryDirectory(prefix='dpac-adf-')as temp:
 startup=Path(temp)/'startup-sequence';startup.write_text('DoublePacman\n');cmd('write',startup,'s/startup-sequence')
cmd('list');cmd('info')
