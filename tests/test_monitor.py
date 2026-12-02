import unittest
from monitor import normalize, demo


class MonitorTests(unittest.TestCase):
    def test_demo(self):
        result = demo()
        self.assertEqual(result['v'], 1)
        self.assertEqual(result['status'], 'demo')
        self.assertEqual(result['primary']['remaining'], 78)
        self.assertEqual(result['secondary']['minutes'], 10080)

    def test_normalize(self):
        result = normalize({'rateLimitsByLimitId': {'codex': {
            'limitId': 'codex',
            'primary': {'usedPercent': 22, 'windowDurationMins': 300, 'resetsAt': 2000},
            'secondary': {'usedPercent': 66, 'windowDurationMins': 10080, 'resetsAt': 3000},
        }}}, now=1000)
        self.assertEqual(result['primary'], {'remaining': 78, 'minutes': 300, 'reset': 1000})
        self.assertEqual(result['secondary']['remaining'], 34)

    def test_missing_and_clamped(self):
        result = normalize({'rateLimits': {'primary': {'usedPercent': 105, 'resetsAt': 900}}}, now=1000)
        self.assertEqual(result['primary']['remaining'], 0)
        self.assertEqual(result['primary']['reset'], 0)
        self.assertIsNone(result['secondary'])

    def test_empty(self):
        with self.assertRaises(RuntimeError):
            normalize({})
