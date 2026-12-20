#!/usr/bin/env python3
"""Compare two measured PAL traces of one build and one input sequence."""
import argparse
import json
from pathlib import Path

from validate_pal_fps import validate

# Frame timestamps are local to each boot. Compare observable simulation state
# by tick instead, including the first and last frame.
FIELDS = ('index', 'mode', 'level', 'players_alive', 'actors_before', 'actors_after',
          'active_calls', 'hitstop_calls', 'advanced_ms', 'pending_ms_after')


def compare(left, right):
    checks = [validate(sample) for sample in (left, right)]
    if not all(check['ok'] for check in checks):
        return {'ok': False, 'reason': 'invalid_session', 'checks': checks}
    a, b = left['environment'], right['environment']
    if {a['chipset'], b['chipset']} != {'OCS', 'ECS'}:
        return {'ok': False, 'reason': 'missing_chipset'}
    if left['binary_sha256'] != right['binary_sha256'] or a['build_flags'] != b['build_flags']:
        return {'ok': False, 'reason': 'different_builds'}
    if a['input_trace_sha256'] != b['input_trace_sha256']:
        return {'ok': False, 'reason': 'different_inputs'}
    if len(left['frames']) != len(right['frames']):
        return {'ok': False, 'reason': 'different_duration'}
    for i, (first, second) in enumerate(zip(left['frames'], right['frames'])):
        diff = [field for field in FIELDS if first[field] != second[field]]
        if diff:
            return {'ok': False, 'reason': 'state_divergence', 'frame': i, 'fields': diff}
    return {'ok': True, 'binary_sha256': left['binary_sha256'],
            'input_trace_sha256': a['input_trace_sha256'], 'frames': len(left['frames']),
            'level': left['frames'][0]['level'], 'mode': left['frames'][0]['mode'],
            'scope': 'Matched observed states on OCS/ECS in the sampled window only. '
                     'No claim about other levels, original DOS fidelity, sound or graphics.'}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sessions', type=Path, nargs=2)
    try:
        result = compare(*(json.loads(p.read_text()) for p in parser.parse_args().sessions))
    except (OSError, ValueError) as exc:
        result = {'ok': False, 'reason': 'invalid_input', 'error': str(exc)}
    print(json.dumps(result, indent=2))
    raise SystemExit(0 if result['ok'] else 1)
