#!/usr/bin/env python3
import copy
import unittest
from validate_pal_fps import validate, MOD

def valid(count=3000, origin=MOD-10):
    env = dict(video='PAL', refresh_hz=50, lines_per_field=312, emulator='synthetic', version='test', cpu='68000', chipset='OCS', cycle_exact=True, chip_ram_bytes=524288, fast_ram_bytes=0, slow_ram_bytes=0, emulator_config_sha256='c'*64, build_flags='measurement only', input_trace_sha256='b'*64)
    frames = []
    for i in range(count):
        frames.append(dict(index=i, sample=dict(tod=(origin+i)%MOD,line=250), finish=dict(tod=(origin+i+1)%MOD,line=80), level=1, mode='cooperative', game_over=False, complete=False, finished=False, paused=False, players_alive=2, logic_calls=2, active_calls=2, hitstop_calls=0, paused_calls=0, terminal_calls=0, advanced_ms=20, pending_ms_after=0, actor_pixels_moved=6, actors_before=[[i%2,0] for _ in range(6)], actors_after=[[(i+1)%2,0] for _ in range(6)]))
    return dict(schema='dp-pal-active-v1', binary_sha256='a'*64, environment=env, sample_line=250, frames=frames, window_end=dict(tod=(origin+count)%MOD,line=250))

def valid_step(count=3000, step=27):
    """Trace for the 13.5 ms logical step: one or two calls per PAL field."""
    r = valid(count)
    r['environment']['step_half_ms'] = step
    pend = carry = 0
    for f in r['frames']:
        pend += 40
        calls = pend // step
        pend -= calls * step
        adv = 0
        for _ in range(calls):
            carry += step
            adv += carry >> 1
            carry &= 1
        f.update(logic_calls=calls, active_calls=calls, hitstop_calls=0, advanced_ms=adv, pending_half_after=pend)
        del f['pending_ms_after']
    return r

class PALValidation(unittest.TestCase):
    def test_full_trace_and_wrap(self):
        self.assertTrue(validate(valid())['ok'])
    def test_historical_summaries_insufficient(self):
        for report in ({'frames':3000,'pal_ticks':3000,'maxgap':1}, {'measured_frames':120,'measured_pal_ticks':120}, {}):
            self.assertEqual(validate(report)['classification'],'insufficient_evidence')
    def test_terminal_paused_flags(self):
        for key in ('game_over','complete','finished','paused'):
            r=valid();r['frames'][17][key]=True
            self.assertFalse(validate(r)['ok'],key)
    def test_terminal_calls_and_dead_players(self):
        for key,value in (('terminal_calls',1),('paused_calls',1),('players_alive',0)):
            r=valid();r['frames'][17][key]=value
            self.assertFalse(validate(r)['ok'])
    def test_zero_and_multiple_intervals(self):
        for delta in (-1,1):
            r=valid();r['frames'][20]['sample']['tod']=(r['frames'][20]['sample']['tod']+delta)%MOD
            self.assertFalse(validate(r)['ok'])
    def test_level_or_mode_change(self):
        for key,value in (('level',2),('mode','single')):
            r=valid();r['frames'][30][key]=value
            self.assertFalse(validate(r)['ok'])
    def test_last_frame_deadline(self):
        r=valid();r['frames'][-1]['finish']=copy.deepcopy(r['window_end'])
        self.assertFalse(validate(r)['ok'])
    def test_phase_and_endpoint_drift(self):
        r=valid();r['frames'][50]['sample']['line']=251
        self.assertFalse(validate(r)['ok'])
        r=valid();r['window_end']['tod']=(r['window_end']['tod']+1)%MOD
        self.assertFalse(validate(r)['ok'])
    def test_legitimate_hitstop(self):
        r=valid()
        for i,f in enumerate(r['frames']):
            if 100 <= i < 124:
                f.update(active_calls=0,hitstop_calls=2,actor_pixels_moved=0,actors_before=[[0,0] for _ in range(6)],actors_after=[[0,0] for _ in range(6)])
        self.assertTrue(validate(r)['ok'])
    def test_logic_backlog_or_static(self):
        for key,value in (('advanced_ms',10),('pending_ms_after',10),('logic_calls',1)):
            r=valid();r['frames'][10][key]=value
            self.assertFalse(validate(r)['ok'])
        r=valid()
        for f in r['frames']:f['actor_pixels_moved']=0
        self.assertFalse(validate(r)['ok'])
    def test_short_missing_bad_types(self):
        self.assertFalse(validate(valid(120))['ok'])
        for value in (None,True,'0',-1):
            r=valid();r['frames'][1]['active_calls']=value
            self.assertFalse(validate(r)['ok'])
        r=valid();del r['frames'][1]['finish']
        self.assertFalse(validate(r)['ok'])

    def test_wrong_target_profiles(self):
        for key,value in (('cpu','68060'),('chipset','AGA'),('cycle_exact',False),('chip_ram_bytes',1048576),('fast_ram_bytes',8388608),('slow_ram_bytes',524288)):
            r=valid();r['environment'][key]=value
            self.assertFalse(validate(r)['ok'],key)
        r=valid();r['environment']['chipset']='ECS'
        self.assertTrue(validate(r)['ok'])
    def test_fabricated_hitstop_motion_and_duration(self):
        r=valid()
        for f in r['frames']:f.update(active_calls=0,hitstop_calls=2)
        self.assertFalse(validate(r)['ok'])
        r=valid()
        for f in r['frames']:
            f.update(active_calls=0,hitstop_calls=2,actor_pixels_moved=0,actors_before=[[0,0] for _ in range(6)],actors_after=[[0,0] for _ in range(6)])
        self.assertFalse(validate(r)['ok'])
    def test_position_claims(self):
        r=valid();r['frames'][4]['actor_pixels_moved']=999
        self.assertFalse(validate(r)['ok'])
        r=valid();r['frames'][4]['actors_before'][0][0]=90
        self.assertFalse(validate(r)['ok'])

    def test_step_13_5ms(self):
        self.assertTrue(validate(valid_step())['ok'])
        calls = [f['logic_calls'] for f in valid_step()['frames']]
        self.assertEqual(set(calls), {1, 2})
        self.assertEqual(sum(calls), 3000 * 40 // 27)
    def test_step_13_5ms_tampering(self):
        for key, delta in (('logic_calls', 1), ('pending_half_after', 1), ('advanced_ms', 2)):
            r = valid_step(); r['frames'][77][key] += delta
            self.assertFalse(validate(r)['ok'], key)
        r = valid_step(); r['environment']['step_half_ms'] = 7
        self.assertFalse(validate(r)['ok'])

if __name__=='__main__':unittest.main()
