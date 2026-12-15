import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('observe_health', Path(__file__).parents[1] / 'tools/observe_health.py')
health = importlib.util.module_from_spec(spec)
spec.loader.exec_module(health)

class HealthObservationTests(unittest.TestCase):
    def test_secrets_urls_locations_and_freeform_errors_are_never_exported(self):
        status = {'product_id': 'micro_360', 'version': '0.9.35', 'phase': 'online',
                  'password': 'SECRET', 'ssid': 'SECRET', 'latitude': 47.123456,
                  'request_key': 'SECRET', 'carto_api_key': 'SECRET', 'map_error': 'https://SECRET',
                  'traffic_status': 'https://SECRET', 'network_diagnostics': {'internal_minimum': 736,
                  'ip': 'SECRET', 'url': 'SECRET', 'traffic_http': 'SECRET'}}
        result = health.redact_status(status, 'micro_360')
        self.assertNotIn('SECRET', str(result))
        self.assertNotIn('latitude', result)
        self.assertNotIn('traffic_http', result['network'])
        self.assertIn('LOW_MINIMUM_INTERNAL_HEAP', health.assess(result))

    def test_empty_success_is_healthy(self):
        result = health.redact_status({'product_id': 'mini_800', 'phase': 'online',
                'traffic_last_attempt_ok': True, 'traffic_age_seconds': 0, 'aircraft_count': 0}, 'mini_800')
        self.assertEqual(health.assess(result), [])

    def test_stale_data_and_wrong_hardware_do_not_pass(self):
        with self.assertRaises(ValueError):
            health.redact_status({'product_id': 'mini_800'}, 'micro_360')
        result = health.redact_status({'product_id': 'mini_800', 'phase': 'online',
                'traffic_last_attempt_ok': True, 'traffic_age_seconds': 90}, 'mini_800')
        self.assertIn('TRAFFIC_STALE', health.assess(result))

if __name__ == '__main__':
    unittest.main()
