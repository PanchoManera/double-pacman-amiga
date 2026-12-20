# Independent FPS instrumentation audit

Read-only review of `platform/ocs.c`, `platform/main.c`, `docs/PLATFORM.md` and `docs/evidence/PLATFORM-EVIDENCE.json`; no emulator executed and no platform or artwork changed.

## What the counters establish

`dp_ocs_frame_counter` reads CIAA8520 TOD high, middle, low (registers10/9/8). High-first latches the24-bit counter and low releases it; the binary24-bit wrap subtraction is appropriate. CIAA TOD receives vertical-sync pulses on the Amiga and continues while CPU interrupts are disabled, so it is a materially better timebase than an OS interrupt counter here. The code does not stop or rewrite TOD. Its conversion assumes a PAL configuration:20ms per tick and50Hz; do not reuse that conclusion on NTSC or equate emulated seconds with host wallclock speed.

`dp_ocs_vblank` polls the beam until line250, once per frame. Each main-loop iteration samples TOD immediately after that wait, increments `frames`, then runs restoration, logical steps, palette/actors/HUD. `maxgap` is the largest sampled TOD difference. With a truly active scene, maxgap1 over3000samples is strong evidence that this renderer repeatedly reaches the next pacing point in one PAL field. It measures loop cadence, not an atomic front-buffer presentation, absence of tearing, or all-level worst-case performance. The code renders into a live display buffer rather than proving completed-frame swaps.

3000frames/3001ticks is49.9833fps using the recorded endpoints. It is consistent with a50Hz-paced loop plus one endpoint field, but the code alone cannot attribute the extra tick solely to harmless bookkeeping. The final sample is taken before the last frame's work; `elapsed` is read after that work, whereas maxgap has no following sample covering it. Thus an overrun on the last rendered iteration can affect elapsed without appearing in maxgap. Also maxgap1 does not report zero-gap counts. A histogram of0/1/>1 gaps and an explicit post-final-work counter would distinguish these cases.

Level transitions call `load`, then reset `last`, excluding their stalls from maxgap, while total elapsed still includes them. Counters are initialized once at function entry, not at every menu restart; old frames/maxgap can survive a return to menu. None invalidates a documented single-level/single-session run, but they limit broader claims.

## Active-play limitation: important

Under `DP_QA_FRAMES`, the normal `if(g.game_over) break` is compiled out. The engine returns immediately on game_over, complete, finished or pause. The platform nevertheless increments frames, runs actor/HUD rendering and consumes logical time. Therefore an idle QA session can lose both players and continue counting cheap, static game-over frames until3000. An in-game screenshot or the fact that the first level was loaded does not establish60seconds of sustained active simulation. Current evidence has no count of active/terminal/hitstop logical steps, surviving players, movement, or input schedule. Existing claims should remain "paced gameplay-loop sample" rather than "60seconds of active play" until that is recorded.

## Evidence consistency and next verifiable checks

PLATFORM.md describes3000/3000 OCS/ECS and3000/3001 complete-candidate runs. The checked-in PLATFORM-EVIDENCE.json inspected here still records older120/120,1500/1504(maxgap2), and1500/1639(maxgap2) candidates; it does not contain those3000 runs and their binary hashes/config receipts. Preserve the older failures, append new measured records tied to candidate hash, exact compiler/QA flags, emulator PAL/cycle-exact/chipset/RAM configuration and raw report. Do not transfer a PASS from an earlier hash to a gate/audio/input revision.

A useful next test (requires separate execution, not done in this audit) logs active versus terminal and hitstop steps, sampled gap histogram, post-work deadline misses, maximum backlog, level/mode, surviving players and movement/dot counts. Exercise recorded keyboard/joystick input in single/cooperative/competitive on OCS and ECS, with dots, frightened ghosts, popup/PCM, fruit, death and edge-clipped sprites; retain the exact executable hash and start/end state. If players die, end that measurement or explicitly classify later frames as terminal instead of counting them toward an active-play claim. Follow with level diversity/worst-case scenes. Measure host realtime separately if needed; emulated PAL tick ratios alone do not prove realtime emulation speed.

## Standalone trace validator (no game instrumentation added)

Run `python3 tests/validate_pal_fps.py <trace.json>`; exit0 means the supplied trace consistently supports a continuous active50Hz PAL segment of at least3000frames. Exit1 rejects it. `python3 tests/test_validate_pal_fps.py` runs fourteen synthetic regression tests without compiling or running a game. The supplied PLATFORM-EVIDENCE.json returns `insufficient_evidence` because it lacks per-frame data; it is preserved unchanged. A validator PASS does not authenticate a trace, demonstrate host realtime speed, establish tear-free output, or certify other modes/levels/hardware.

New collection should emit this JSON shape (the one frame shown is a schema illustration, not sufficient evidence):

```json
{
  "schema": "dp-pal-active-v1",
  "binary_sha256": "<64 lowercase hex digits of tested executable>",
  "environment": {
    "video": "PAL", "refresh_hz": 50, "lines_per_field": 312,
    "emulator": "FS-UAE", "version": "<measured version>",
    "cpu": "68000", "cycle_exact": true, "chipset": "OCS",
    "chip_ram_bytes": 524288, "fast_ram_bytes": 0, "slow_ram_bytes": 0,
    "emulator_config_sha256": "<64 lowercase hex digits of retained emulator configuration>",
    "build_flags": "<exact flags>",
    "input_trace_sha256": "<64 lowercase hex digits of retained input schedule>"
  },
  "sample_line": 250,
  "frames": [
    {
      "index": 0,
      "sample": {"tod": 123, "line": 250},
      "finish": {"tod": 124, "line": 80},
      "level": 1, "mode": "cooperative",
      "game_over": false, "complete": false,
      "finished": false, "paused": false,
      "players_alive": 2,
      "logic_calls": 2, "active_calls": 2, "hitstop_calls": 0,
      "paused_calls": 0, "terminal_calls": 0,
      "advanced_ms": 20, "pending_ms_after": 0,
      "actor_pixels_moved": 6,
      "actors_before": [[0,0],[0,0],[0,0],[0,0],[0,0],[0,0]],
      "actors_after": [[1,0],[1,0],[1,0],[1,0],[1,0],[1,0]]
    }
  ],
  "window_end": {"tod": 124, "line": 250}
}
```

`sample` is the coherent CIAA TOD plus beam-line timestamp at the fixed pacing phase, before work. `finish` is measured after all restoration, logic, palette, actors, HUD and blitter completion for that frame. Collect coherent TOD/beam pairs with a rollover check; do not simply combine reads that straddle field rollover. TOD is24-bit and may wrap; the validator unwraps within a segment shorter than half its range. The line belongs to the field identified by TOD. Finishing in the next field at line80 is valid for a line250 cadence; finishing at or after the next scheduled line250 is a missed deadline, including on the final frame.

Record at least3000contiguous samples at exactly one field apart and the same stated line phase. `window_end` must be an actually observed endpoint at the next scheduled phase after the final frame, not a derived or guessed timestamp. All frames must retain one level/mode and living players, with no terminal/paused states or calls. Split level transitions into separate measurement segments; they are not silently excluded. Legitimate audio hitstop calls count separately from active simulation calls and are allowed, but the segment must demonstrate actor movement. `actors_before` and `actors_after` contain six actor endpoints in stable order (two players, four ghosts), with x0..307/y0..179. Each frame must begin at the previous frame’s endpoints. `actor_pixels_moved` must equal the endpoint displacement sum, using the shorter horizontal wrapped distance; it is not the renderer-call count or a fabricated activity flag. Two-step motion that returns to its initial point contributes zero to this conservative activity metric. `active_calls` means calls verified to execute the nonterminal simulation; `hitstop_calls` means calls verified blocked only by active original sound. They sum to two10ms calls per PAL field. `advanced_ms` describes actual wallclock advancement of the audio/simulation adapter, and pending backlog must be zero. Rejected cases include missing fields, zero/multiple TOD intervals, phase or endpoint drift, last-frame overruns, terminal continuation, pauses, level/mode changes, static traces and insufficient duration.

These fields require independent measured collection before any new game PASS. This task adds only external Python tooling and tests, not a collector or changes to game code. Fourteen synthetic tests cover wraparound, correct50Hz, historical insufficiency, pauses/terminal calls, dead players, zero/multiple gaps, level/mode changes, final-frame completion, sample/endpoint drift, legitimate hitstop, backlog, static and malformed records.

### A500 profile and activity hardening

The validator now requires CPU exactly `68000`, `cycle_exact: true`, chipset `OCS` or `ECS`, exactly524288chip RAM bytes, and zero Fast/slow RAM. Free-form RAM descriptions or a68060/AGA/8MBFast trace cannot establish this target. A retained emulator-configuration SHA-256 supplements the executable and input-trace hashes; these remain evidence identifiers, not authentication.

Actor endpoint continuity and the displacement checksum are verified on every frame. Wholly hitstopped frames must have zero actor displacement; movement must occur in frames with verified active simulation calls. An uninterrupted sequence of wholly blocked frames cannot exceed505ms, the longest original nominal blocking sound; subsequent sounds require an intervening active call to trigger them. This bound derives from the existing audio contract, not an invented minimum movement rate or gameplay rule. The validator does not impose a minimum percentage of movement, require the player to survive differently, or alter the game. Fourteen synthetic tests include negative68060/AGA/non-cycle-exact/extra-memory profiles, fabricated hitstop movement, endlessly blocked traces, inconsistent endpoints and motion checksums; the legitimate24-frame hitstop case passes. Consistent forged telemetry remains possible: only trusted measured collection can establish provenance.

## Paired OCS and ECS measurements

Use `python3 -B tests/compare_pal_runs.py ocs.json ecs.json` with two recorded sessions. Both sessions must independently pass the active PAL timing checks. The comparison then requires the same executable digest, build flags, recorded input and duration. It compares observed gameplay state by frame number and reports the first differing fields. Clock origins may differ between cold boots. This comparison covers only the recorded interval, and cannot establish audiovisual fidelity or identity with the DOS original.

The six synthetic paired tests pass, alongside the fourteen single-report tests. The historical OCS and ECS summaries correctly fail the new check because they lack frame records. No measured matching pair is available for a final release. The two later runs recorded under `existing_adf_readonly_repeat` and `ecs_existing_adf_retry` in PLATFORM-EVIDENCE.json use the same older disk but different inputs and lengths. Both fall below 50 FPS.
