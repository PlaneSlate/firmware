"""Bounded, local-only endurance samples. No settings or raw status are saved."""
import argparse
import concurrent.futures
import json
from pathlib import Path
import time
import urllib.request

PRODUCTS = {'mini_800', 'micro_360'}
NETWORK_FIELDS = ('uptime_ms', 'wifi_rssi_dbm', 'wifi_channel', 'wifi_radio_alias', 'wifi_roaming_switches', 'internal_free', 'internal_largest',
                  'internal_minimum', 'psram_free', 'traffic_attempts', 'traffic_failures',
                  'traffic_consecutive_failures', 'traffic_http', 'traffic_tls',
                  'traffic_duration_ms', 'traffic_internal_free', 'traffic_internal_largest')

def redact_status(status, expected):
    if expected not in PRODUCTS or status.get('product_id') != expected:
        raise ValueError('Device identity mismatch')
    sample = {'product_id': expected}
    version = status.get('version')
    import re
    if isinstance(version, str) and re.fullmatch(r'\d+\.\d+\.\d+(?:-[a-zA-Z0-9.]+)?', version):
        sample['version'] = version
    for key in ('traffic_age_seconds', 'aircraft_count', 'radar_tiles_loaded', 'radar_tiles_expected'):
        if type(status.get(key)) is int and 0 <= status[key] <= 2**63-1:
            sample[key] = status[key]
    for key in ('traffic_last_attempt_ok', 'map_fallback'):
        if type(status.get(key)) is bool:
            sample[key] = status[key]
    sample['wifi_connected'] = status.get('phase') == 'online'
    diagnostics = status.get('network_diagnostics') or {}
    sample['network'] = {key: diagnostics[key] for key in NETWORK_FIELDS
                         if type(diagnostics.get(key)) is int and -2**31 <= diagnostics[key] <= 2**63-1}
    return sample

def assess(sample):
    warnings = []
    if not sample.get('wifi_connected'):
        warnings.append('WIFI_NOT_ONLINE')
    if sample.get('traffic_age_seconds', 0) >= 90:
        warnings.append('TRAFFIC_STALE')
    if not sample.get('traffic_last_attempt_ok', False):
        warnings.append('LAST_TRAFFIC_REQUEST_NOT_SUCCESSFUL')
    minimum = sample.get('network', {}).get('internal_minimum')
    if minimum is not None and minimum < 32768:
        warnings.append('LOW_MINIMUM_INTERNAL_HEAP')
    # A successful empty provider reply is healthy; aircraft_count is not a gate.
    return warnings

def fetch_sample(product, host):
    try:
        with urllib.request.urlopen('http://' + host + '/api/status', timeout=8) as response:
            wire = response.read(131073)
        if len(wire) > 131072:
            raise ValueError('Status response too large')
        sample = redact_status(json.loads(wire), product)
        sample['warnings'] = assess(sample)
        return sample
    except Exception as error:
        # Exception text can include URLs/credentials. Export only a fixed category.
        return {'product_id': product, 'error': 'STATUS_UNAVAILABLE', 'error_type': type(error).__name__}

def observe(devices, output, hours=72, interval=60, samples=None):
    start = time.monotonic()
    previous_uptime = {}
    count = 0
    output.parent.mkdir(parents=True, exist_ok=True)
    # Append mode never discards earlier endurance evidence.
    with output.open('a', encoding='utf8') as destination, concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        while time.monotonic() - start < hours * 3600:
            began = time.monotonic()
            jobs = [pool.submit(fetch_sample, product, host) for product, host in devices.items()]
            for job in concurrent.futures.as_completed(jobs):
                sample = job.result()
                sample['elapsed_seconds'] = int(time.monotonic() - start)
                uptime = sample.get('network', {}).get('uptime_ms')
                product = sample['product_id']
                sample['uptime_decreased'] = None
                if uptime is not None:
                    if product in previous_uptime:
                        sample['uptime_decreased'] = uptime < previous_uptime[product]
                    previous_uptime[product] = uptime
                destination.write(json.dumps(sample) + '\n')
                destination.flush()
                print(json.dumps(sample), flush=True)
            count += 1
            if samples is not None and count >= samples:
                break
            time.sleep(max(0, interval - (time.monotonic() - began)))

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mini', help='Local Mini hostname or IP')
    parser.add_argument('--micro', help='Local Micro hostname or IP')
    parser.add_argument('--hours', type=float, default=72)
    parser.add_argument('--interval', type=int, default=60)
    parser.add_argument('--samples', type=int)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    import re
    devices = {product: host for product, host in (('mini_800', args.mini), ('micro_360', args.micro)) if host}
    if not devices or any(not re.fullmatch(r'[a-zA-Z0-9.-]{1,253}', host) for host in devices.values()):
        parser.error('Provide local hostnames/IPs without URLs, ports or credentials.')
    if not 0 < args.hours <= 168 or args.interval < 30 or args.samples is not None and args.samples < 1:
        parser.error('Use 0–168 hours, an interval >=30 seconds and a positive sample count.')
    observe(devices, args.output, args.hours, args.interval, args.samples)
