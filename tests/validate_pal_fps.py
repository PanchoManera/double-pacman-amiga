#!/usr/bin/env python3
"""Validate measured PAL frame traces; never infer missing samples or run a game."""
import argparse
import json
import re
from pathlib import Path

MOD = 1 << 24

def validate(report, min_frames=3000):
    errors = []
    def fail(message):
        if len(errors) < 40:
            errors.append(message)
    if not isinstance(report, dict) or report.get('schema') != 'dp-pal-active-v1':
        return {'ok': False, 'classification': 'insufficient_evidence', 'errors': ['Missing dp-pal-active-v1 per-frame trace; historical summaries are preserved, not certified.']}
    def integer(value):
        return isinstance(value, int) and not isinstance(value, bool)
    if not re.fullmatch('[0-9a-f]{64}', str(report.get('binary_sha256', ''))):
        fail('Missing executable SHA-256')
    env = report.get('environment', {})
    if not isinstance(env, dict):
        env = {}
    if env.get('video') != 'PAL' or env.get('refresh_hz') != 50 or env.get('lines_per_field') != 312:
        fail('Expected explicit PAL 50 Hz, 312 lines per field')
    for key in ('emulator', 'version', 'cpu', 'chipset', 'build_flags', 'input_trace_sha256', 'emulator_config_sha256'):
        if not isinstance(env.get(key), str) or not env[key]:
            fail('Missing environment.' + key)
    if not re.fullmatch('[0-9a-f]{64}', str(env.get('input_trace_sha256', ''))):
        fail('Missing recorded input trace SHA-256')
    if env.get('cpu') != '68000' or env.get('cycle_exact') is not True or env.get('chipset') not in ('OCS', 'ECS'):
        fail('Target requires cycle-exact 68000 and OCS/ECS')
    for key, expected in (('chip_ram_bytes', 524288), ('fast_ram_bytes', 0), ('slow_ram_bytes', 0)):
        if not integer(env.get(key)) or env[key] != expected:
            fail('Target requires 512KiB chip only: ' + key)
    if not re.fullmatch('[0-9a-f]{64}', str(env.get('emulator_config_sha256', ''))):
        fail('Missing retained emulator configuration SHA-256')
    phase = report.get('sample_line')
    if not integer(phase) or not 0 <= phase < 312:
        fail('Invalid sampling phase')
        phase = 250
    samples = report.get('frames')
    if not isinstance(samples, list) or not samples:
        return {'ok': False, 'classification': 'insufficient_evidence', 'errors': errors + ['Missing per-frame samples']}
    n = len(samples)
    if n < min_frames:
        fail(f'Only {n} frames; need at least {min_frames}')
    anchor = None
    motion = 0
    first_level = first_mode = None
    def stamp(obj, label):
        nonlocal anchor
        if not isinstance(obj, dict) or not integer(obj.get('tod')) or not 0 <= obj['tod'] < MOD or not integer(obj.get('line')) or not 0 <= obj['line'] < 312:
            fail(label + ': invalid coherent TOD/beam timestamp')
            return None
        if anchor is None:
            anchor = obj['tod']
        delta = (obj['tod'] - anchor) % MOD
        if delta >= MOD // 2:
            fail(label + ': backward/ambiguous TOD')
            return None
        return delta * 312 + obj['line']
    step = env.get('step_half_ms', 20)
    if not integer(step) or not 20 <= step <= 40:
        fail('Invalid environment.step_half_ms')
        step = 20
    legacy = step == 20
    pending_prev = None
    total_calls = total_advanced = 0
    previous_finish = None
    previous_actors = None
    blocked_ms = 0
    active_motion = 0
    for i, frame in enumerate(samples):
        label = f'frame {i}'
        if not isinstance(frame, dict):
            fail(label + ': not an object')
            continue
        if not integer(frame.get('index')) or frame.get('index') != i:
            fail(label + ': missing/duplicate/out-of-order index')
        begin = stamp(frame.get('sample'), label + ' sample')
        finish = stamp(frame.get('finish'), label + ' finish')
        expected = i * 312 + phase
        if begin != expected:
            fail(label + ': sample has zero/multiple-field interval or phase drift')
        if begin is not None and finish is not None:
            if finish < begin or finish >= expected + 312:
                fail(label + ': render missed next sample deadline (includes final frame)')
            if previous_finish is not None and begin < previous_finish:
                fail(label + ': overlap with previous render')
        previous_finish = finish
        if i == 0:
            first_level, first_mode = frame.get('level'), frame.get('mode')
        if not integer(frame.get('level')) or not 1 <= frame['level'] <= 100 or frame['level'] != first_level:
            fail(label + ': level changed or unknown; transitions require a separate segment')
        if frame.get('mode') not in ('single', 'cooperative', 'competitive') or frame['mode'] != first_mode:
            fail(label + ': mode changed or unknown')
        for key in ('game_over', 'complete', 'finished', 'paused'):
            if frame.get(key) is not False:
                fail(label + ': terminal/paused/unknown state ' + key)
        if not integer(frame.get('players_alive')) or not 1 <= frame['players_alive'] <= 2:
            fail(label + ': no verified living player')
        for key in ('logic_calls', 'active_calls', 'hitstop_calls', 'paused_calls', 'terminal_calls', 'advanced_ms', 'pending_ms_after' if legacy else 'pending_half_after', 'actor_pixels_moved'):
            if not integer(frame.get(key)) or frame[key] < 0:
                fail(label + ': missing/invalid ' + key)
        if legacy:
            if all(integer(frame.get(k)) for k in ('logic_calls', 'active_calls', 'hitstop_calls')):
                if frame['logic_calls'] != 2 or frame['active_calls'] + frame['hitstop_calls'] != 2:
                    fail(label + ': logical cadence differs from two 10ms active/hitstop calls')
            if frame.get('advanced_ms') != 20 or frame.get('pending_ms_after') != 0:
                fail(label + ': simulation wallclock/backlog drift')
        else:
            # Each 20 ms field adds 40 half-ms; every logic call consumes one step.
            calls, pend = frame.get('logic_calls'), frame.get('pending_half_after')
            if not all(integer(v) for v in (calls, pend, frame.get('active_calls'), frame.get('hitstop_calls'))) or not 0 <= pend < step:
                fail(label + ': missing/invalid pending_half_after or call counts')
            else:
                if frame['active_calls'] + frame['hitstop_calls'] != calls:
                    fail(label + ': active plus hitstop calls differ from logic calls')
                if pending_prev is not None and pending_prev + 40 - calls * step != pend:
                    fail(label + f': logic calls disagree with {step / 2} ms step accounting')
                if pending_prev is None and not 0 <= pend + calls * step - 40 < step:
                    fail(label + ': first frame starts with a backlog')
                pending_prev = pend
                total_calls += calls
                if integer(frame.get('advanced_ms')):
                    total_advanced += frame['advanced_ms']
                    if abs(2 * total_advanced - total_calls * step) > 1:
                        fail(label + ': simulation wallclock drift')
        if frame.get('paused_calls') != 0 or frame.get('terminal_calls') != 0:
            fail(label + ': paused/terminal simulation calls')
        def actors(value):
            return isinstance(value, list) and len(value) == 6 and all(isinstance(a, list) and len(a) == 2 and integer(a[0]) and integer(a[1]) and 0 <= a[0] < 308 and 0 <= a[1] < 180 for a in value)
        before, after = frame.get('actors_before'), frame.get('actors_after')
        if not actors(before) or not actors(after):
            fail(label + ': missing six bounded actor position pairs')
        else:
            if previous_actors is not None and before != previous_actors:
                fail(label + ': actor endpoints discontinuous between frames')
            measured = sum(min(abs(a[0]-b[0]),308-abs(a[0]-b[0])) + abs(a[1]-b[1]) for a,b in zip(before,after))
            if frame.get('actor_pixels_moved') != measured:
                fail(label + ': actor motion disagrees with measured endpoints')
            if frame.get('active_calls') == 0 and measured:
                fail(label + ': motion claimed while simulation wholly in hitstop')
            if integer(frame.get('active_calls')) and frame['active_calls'] > 0:
                active_motion += measured
            previous_actors = after
        if frame.get('active_calls') == 0:
            blocked_ms += 20
            if blocked_ms > 505:
                fail(label + ': uninterrupted hitstop exceeds original longest 505ms sequence')
        else:
            blocked_ms = 0
        if integer(frame.get('actor_pixels_moved')):
            motion += max(0, frame['actor_pixels_moved'])
    end = stamp(report.get('window_end'), 'window_end')
    if end != n * 312 + phase:
        fail('Window endpoint differs from exactly N PAL fields; FPS/endpoint drift')
    if not motion or not active_motion:
        fail('No verified actor movement; static scene is insufficient')
    return {'ok': not errors, 'classification': 'active_pal_50hz_trace' if not errors else 'rejected', 'frames': n, 'seconds': n / 50, 'fps': 50 if not errors else None, 'errors': errors, 'scope': 'Trace consistency only; authenticity, realtime host speed, all-level coverage and tear-free presentation not established.'}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('report', type=Path)
    args = parser.parse_args()
    try:
        result = validate(json.loads(args.report.read_text()))
    except (OSError, ValueError) as exc:
        result = {'ok': False, 'classification': 'invalid_input', 'errors': [str(exc)]}
    print(json.dumps(result, indent=2))
    return 0 if result['ok'] else 1

if __name__ == '__main__':
    raise SystemExit(main())
