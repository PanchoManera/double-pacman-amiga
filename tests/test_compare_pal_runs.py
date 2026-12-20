import unittest
from compare_pal_runs import compare
from test_validate_pal_fps import valid


class PairedRuns(unittest.TestCase):
    def setUp(self):
        self.ocs = valid()
        self.ecs = valid(origin=500)
        self.ecs['environment'].update(chipset='ECS', emulator_config_sha256='e'*64)

    def test_different_boot_origins(self):
        self.assertTrue(compare(self.ocs, self.ecs)['ok'])
        self.assertTrue(compare(self.ecs, self.ocs)['ok'])

    def test_wrong_pair(self):
        self.ecs['environment']['chipset'] = 'OCS'
        self.assertEqual(compare(self.ocs, self.ecs)['reason'], 'missing_chipset')

    def test_identity(self):
        for obj, key in ((self.ecs, 'binary_sha256'), (self.ecs['environment'], 'build_flags'),
                         (self.ecs['environment'], 'input_trace_sha256')):
            old = obj[key]
            obj[key] = 'd'*64
            reason = 'different_inputs' if key=='input_trace_sha256' else 'different_builds'
            self.assertEqual(compare(self.ocs, self.ecs)['reason'], reason)
            obj[key] = old

    def test_first_divergence(self):
        self.ecs['frames'][1337]['players_alive'] = 1
        self.assertEqual(compare(self.ocs, self.ecs),
                         {'ok':False, 'reason':'state_divergence', 'frame':1337, 'fields':['players_alive']})

    def test_lost_frame_at_end(self):
        self.ecs['frames'][-1]['finish'] = self.ecs['window_end']
        self.assertEqual(compare(self.ocs, self.ecs)['reason'], 'invalid_session')

    def test_unequal_duration(self):
        self.assertEqual(compare(valid(3001), self.ecs)['reason'], 'different_duration')


if __name__ == '__main__':
    unittest.main()
