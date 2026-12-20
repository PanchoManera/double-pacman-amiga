# Original PC speaker sound and timing contracts

> Nota (integración del motor literal): este documento describe el motor viejo (`src/game.c`), que fue retirado. Los comandos y resultados de abajo son históricos y no valen para el binario actual. Ver `docs/PLATFORM.md` y `tests/host/run.sh`.


Source PACMAN.PAS357..420. Original sound is PC speaker square wave, not sampled music. `PACMAN.INI` first line ms_beep=1. `sonido_fantasma`: outert3..7, eachstarts f=t*100 andincrementsby3 untilf>(t+3)*100, sound(f),wait_ms(1) eachstep. Thus101frequencyupdates perouteriteration,505msnominaltotal, thenoff. It blocks simulation while the score popup is displayed. `me_cagastes`: frequencies600..300inclusive, then300..900step3inclusive, eachwait_ms(1):502msnominal, thenoff, also blocking at collision beforedeathanimation.

`bip` perlogiciteration: whilepellet soundactive starts500Hz eachcall; counters2,4,6,8,10override600,700,800,900,1000;counter12stop. Sequence500,500,600,500,700,500,800,500,900,500,1000,500,off. Newdot/power/fruit restarts itscounter.

Engineevents tell platformstartdot/power/fruit,ghost/death. An arbitrary fixedtoneper event is not originalaudio. Visual/mainloophitstop must be coordinated with sound. Exact wavefrequency/timing comparison againstDOS remainspending; this document is sourceinspection, not listeningevidence.

## Implemented nonblocking engine contract

`dp_game_advance_ms(game, delta_ms)` advances only the sound/hitstop wall clock; it never advances simulation. `dp_game_sound_hz(game)` returns the square-wave frequency required now (0 means silence). `dp_game_frame` freezes while `sound_duration_ms != 0` and resumes the interrupted logical iteration using `frame_stage/contact_next`, without moving either player twice or scoring a ghost twice. No sleep/busywait, allocation or host APIs occur in the engine.

Sound kind2ghost has505ms exact sequence; kind3death502ms. During ghost hitstop `popup_ghost`, `popup_sprite` and `popup_player` identify the ghost score sprite and temporarily hidden player.255meansinactive. Backend should render that sprite at the ghost position and hide only the indicated player. Original extra-life special uses103. On completion these fields clear, ghost eyes remain as simulation state.

The platform accepted this API. It must call advance_ms with measured elapsed time every frame/timer, even while simulation is frozen; otherwise the hitstop intentionally cannot finish. Paula frequency may be sampled each VBlank, but that does not reproduce every1ms frequency update: a1mstimer or equivalent audio sequence renderer is required for that claim. Backend timing/listening evidence is still pending.

`tests/game_sound_test.c` checks every one of505ghost and502death frequency samples against the Pascal loops, no movement/timer progression during freeze, exact completion, overshoot handling, two ghosts queued within one interrupted logical step, and all13pellet beep steps. It passes withASan/UBSan via `python3 tests/run_engine_tests.py`. Other logical tests drain sound deliberately between selected logical steps and are not wallclock tests.

## PIT phase and offline PCM recipe

Original executable module offsets `6A74h..6A9Eh` implement CRT Sound. It divides integer 1,193,181 by requested Hz; reads port61h; only if neither bit0 nor bit1 is set does it enable `port61|3` and write B6h (channel2, low/high divisor, mode3 square wave) to control port43h. Every call then writes divisor low and high bytes to42h. NoSound at6AA1h clears the two port61h bits.

Therefore a continuous ghost/death sweep does not reissue the mode command each millisecond. An offline renderer should preserve the active PIT cycle when a new frequency is requested and apply the pending reload at the mode3 reload boundary; resetting phase at every millisecond would introduce a behavior absent from this code. Starting after NoSound is a fresh enable/control sequence. For an approximate fixed-rate signed8-bit Paula buffer, advance a rational PIT counter at1,193,181Hz per output sample, apply each scheduled frequency request using integer divisor floor(1193181/requestHz), emulate mode3 odd/even high/low halves, retain phase and pending divisor, and quantize to two amplitudes. Keep the 505/502 request sequence from AUDIO-ORACLE. A simple continuous-phase oscillator is an approximation to reload timing, not a cycle-exact PIT implementation.

The source calibration gives variable wall-clock durations (see DOS-SOUND-TIMING.json); the current portable nominal schedule intentionally requests at1ms intervals. Sampling at22kHz, Paula's period rounding, analog filtering and DAC precision preclude bit-identical PC-speaker audio claims. No need for a CPU-blocking loop or a per-millisecond interrupt.

## Paula sequence renderer

`tools/generate_sound.py` samples a PIT mode3 model at the PAL Paula clock/period161 (22030.4037Hz). It retains cycle phase and applies pending divisors at reload boundaries, using the original floor(1193181/hz) divisor. Each original1ms frequency command is represented in the sample stream. Generated lengths are505.0293ms (ghost),502.0335ms (death),120.0160ms (12 active pellet steps at nominal10ms). PCM is8-bit square wave with hardware sample quantization; this does not establish acoustic identity with a PC speaker.

`dp_ocs_oneshot` starts PaulaDMA then points the next reload to a silent word. It avoids looping the sweep while the CPU/engine coordinates hitstop. The main loop starts/restarts sequences per logical event, rather than sampling sweep frequency only everyPALframe. Control/hitstop event dispatch is still quantized by rendering/logical scheduling. Model audio input was unavailable during the attempted CUA system recording, so no listening PASS is claimed.
