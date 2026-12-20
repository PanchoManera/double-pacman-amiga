from pathlib import Path
import struct,zipfile,subprocess,sys,hashlib,json
R=Path(__file__).resolve().parents[3]
original=Path(sys.argv[1]);output=Path(sys.argv[2]);output.mkdir(parents=True,exist_ok=True)
b=bytearray(zipfile.ZipFile(original).read('PACMAN.EXE'));assert len(b)==39024
stub=output/'stub.bin';subprocess.run(['nasm','-f','bin',str(Path(__file__).with_name('dos_timing.asm')),'-o',str(stub)],check=True)
s=stub.read_bytes();header=struct.unpack_from('<H',b,8)[0]*16;entry=14711;assert header==1904
count,table=struct.unpack_from('<H',b,6)[0],struct.unpack_from('<H',b,24)[0]
relocs=[struct.unpack_from('<HH',b,table+i*4) for i in range(count)];kept=[(o,g) for o,g in relocs if not entry<=g*16+o<entry+len(s)]
struct.pack_into('<H',b,6,len(kept))
for i,r in enumerate(kept):struct.pack_into('<HH',b,table+i*4,*r)
b[header+entry:header+entry+len(s)]=s
(output/'DPTRACE.EXE').write_bytes(b)
(output/'harness.json').write_text(json.dumps({'original_exe_sha256':hashlib.sha256(zipfile.ZipFile(original).read('PACMAN.EXE')).hexdigest(),'patched_sha256':hashlib.sha256(b).hexdigest(),'patched_entry':entry,'patch_bytes':len(s),'relocations_removed':len(relocs)-len(kept),'scope':'only own cloned executable main replaced; original routines retained'},indent=2))
print('Prepared',output/'DPTRACE.EXE')
