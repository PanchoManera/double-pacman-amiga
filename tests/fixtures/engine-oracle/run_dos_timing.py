from pathlib import Path
import subprocess,struct,json,time,os,sys,hashlib
bank=Path(sys.argv[1]);exe='/Applications/dosbox.app/Contents/MacOS/DOSBox';results=[]
for cycles in (3000,10000,30000):
 for iteration in range(3):
  conf=bank/'dosbox.conf';conf.write_text('[sdl]\nfullscreen=false\noutput=surface\n[dosbox]\nmachine=vgaonly\nmemsize=4\n[cpu]\ncore=normal\ncycles=fixed '+str(cycles)+'\n[mixer]\nnosound=true\n[autoexec]\nmount c '+str(bank)+'\nc:\nDPTRACE.EXE\nexit\n')
  trace=bank/'TRACE.BIN';trace.unlink(missing_ok=True)
  env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy');start=time.monotonic()
  p=subprocess.run([exe,'-conf',str(conf),'-noconsole'],env=env,capture_output=True,text=True,timeout=60)
  if p.returncode or not trace.exists():raise RuntimeError('No fresh trace: '+p.stdout+p.stderr)
  data=trace.read_bytes();words=struct.unpack('<41H',data);assert words[0]==0xbeef
  waits=[]
  for i,delay in enumerate((0,1,10,20)):
   begin,end=words[3+i*2:5+i*2];waits.append({'configured_ms':delay,'calls':100,'elapsed_dos_centiseconds':(end-begin)%6000,'mean_ms_per_call':((end-begin)%6000)/10})
  seed=1;rng=[]
  for i,bound in enumerate((900,5,2,2,2,900,5,2,900,5)):
   result,lo,hi=words[11+i*3:14+i*3];seed=(seed*134775813+1)&0xffffffff;assert seed==(hi<<16|lo);assert result==(seed*bound)>>32;rng.append({'range':bound,'result':result,'seed':seed})
  (bank/f'trace-{cycles}-{iteration}.bin').write_bytes(data)
  results.append({'cycles':cycles,'iteration':iteration,'calibrated_ticks_per_ms':words[1]|words[2]<<16,'waits':waits,'rng_direct_original_exe_matches':True,'process_wall_seconds':time.monotonic()-start,'trace_sha256':hashlib.sha256(data).hexdigest()})
report={'scope':'Original PACMAN.EXE routines executed under DOSBox0.74-3-3 via cloned main-replacement harness; game rendering/audio cost not measured','harness':json.loads((bank/'harness.json').read_text()),'runs':results,'rng_cases_per_run':10,'all_rng_direct_original_exe_match':True}
(bank/'DOS-TIMING-RNG.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
