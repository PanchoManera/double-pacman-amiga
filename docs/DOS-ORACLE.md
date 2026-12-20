# Executed DOS timing and font oracle

`DOS-TIMING-RNG.json` contains nine executions of the original executable's calibration, wait and Random routines. `tests/fixtures/engine-oracle/make_dos_timing.py` replaces only main in an own cloned executable and retains those original procedures. DOSBox 0.74-3-3, normal core, fixed 3,000/10,000/30,000 cycles, three runs each. It does not modify the released ZIP or run the user's DOS machine.

Across batches of 100 calls, configured 10 ms waits averaged 8.8–9.4 ms, 20 ms waits 18.6–18.7 ms, and 1 ms waits 0.5–1.1 ms. DOS AH=2Ch provides centisecond timestamps; batch averaging improves resolution but does not measure full game rendering or sound-loop overhead. The source uses a calibrated busy loop, not a VGA vertical-retrace wait. Consequently neither 50 nor 70 complete game iterations per second is established by the original. A nominal 10 ms logical interval is consistent with its supplied INI, with the measured limitations above.

All 90 direct original Random calls, including the resulting 32-bit seed after each call, match the port's Borland LCG and multiply-high range selection. This confirms that primitive, not the complete call order of a live match or its startup seed.

`tests/fixtures/engine-oracle/dos_font.asm` is a reproducible INT 10h AX=1130h BH=3/BH=4 dump of DOSBox's built-in VGA BIOS 8×8 glyph table, first and second 128-character halves. `dosbox-font8.bin` is 2,048 bytes, SHA-256 `75c79a7e7fa423dda67ec6d6d76cec86b63f85677726368750c75b0920ddf319`. Provenance is DOSBox 0.74-3-3's public emulated BIOS, not a user ROM. The platform agent can use it as the HUD visual oracle; retain the upstream DOSBox provenance/license when distributing derived font assets. This table alone does not prove the original Pascal CRT's handling of control characters or codepage.

The small fixture and reports remain in Git; actual emulator bank and traces live outside the repository, in an emulator bank (`dos-oracle`/`dos-font` subdirectories).

## Original complete speaker routines

`DOS-SOUND-TIMING.json` additionally times direct calls to original ghost routine `CS:030Ah` and death routine `CS:03DFh` after original calibration, with `ms_beep=1`, keeping their original CRT Sound/NoSound calls. Across nine runs, ghost blocking measured 430–490 ms and death blocking 490–550 ms. Clock resolution is 10 ms; each call includes 505/502 original frequency updates respectively. Speaker-call and loop overhead are included. The original busy-loop calibration does not produce an invariant one real millisecond per update. The current port preserves 505/502 updates with nominal millisecond timing, which is a portable time base rather than demonstrated exact DOS wall-clock parity.

## HUD TextAttr result

The original CRT non-DirectVideo path at original module offset `6C42h` passes AH=09h, BL=TextAttr, BH=0 and CX=1 to the BIOS. A real mode13 BIOS call with BL=79 and AL='A' yielded only palette indices 0 and 79 in the 320×8 VRAM dump; no text-mode red background. `dos_hud.asm` reproduces this and `dosbox-hud-A.bin` retains the pixels. Foreground uses full index79, background0. Palette RGB still depends on the game's loaded DAC; this test establishes indices and glyph bits only.
