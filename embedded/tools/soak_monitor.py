"""Local, bounded status sampling. Never stores aircraft, locations or credentials."""
from datetime import datetime, timezone
from pathlib import Path
import ipaddress
import json
import re
import threading
import time
from urllib.parse import urlsplit
from urllib.request import build_opener, ProxyHandler, HTTPRedirectHandler


def status_url(address):
    value = urlsplit(address if '://' in address else 'http://'+address)
    host = value.hostname or ''
    try:
        local = ipaddress.ip_address(host).is_private
    except ValueError:
        local = host == 'planeslate.local'
    if (value.scheme != 'http' or not local or value.username or value.password or
            value.path not in ('', '/') or value.query or value.fragment or value.port not in (None, 80)):
        raise ValueError('Bitte die lokale IP-Adresse des Mini oder planeslate.local eingeben.')
    return f'http://{value.netloc}/api/status'


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        raise ValueError('Redirect refused')


def fetch(url):
    opener = build_opener(ProxyHandler({}), NoRedirect())
    with opener.open(url, timeout=10) as response:
        raw = response.read(65537)
    if len(raw) > 65536:
        raise ValueError('Oversized status')
    return json.loads(raw)


def sanitize(raw):
    if not isinstance(raw, dict) or raw.get('product') != 'PlaneSlate Mini' or raw.get('simulation') is not False:
        raise ValueError('Not a physical Mini status')
    # Allowlist only operational values. Never persist arbitrary status text or raw errors.
    result = {}
    version = raw.get('version', '')
    if isinstance(version, str) and re.fullmatch(r'[A-Za-z0-9.+_-]{1,40}', version):
        result['version'] = version
    phase = raw.get('phase')
    result['phase'] = phase if phase in ('online', 'reconnecting', 'connecting', 'setup', 'idle', 'failed') else 'unknown'
    age = raw.get('traffic_age_seconds')
    result['traffic_age_seconds'] = age if type(age) is int and 0 <= age <= 2**32 else None
    for key in ('traffic_last_attempt_ok', 'storage_error', 'setup_hotspot'):
        result[key] = raw.get(key) if type(raw.get(key)) is bool else None
    result['sd_mounted'] = raw.get('sd_status') == 'SD mounted'
    return result


def monitor(address, directory, hours=72, interval=60, stop=None, emit=lambda *args: None,
            reader=fetch, clock=time.monotonic, wall=time.time, wait=None):
    if not 0 < hours <= 168 or not 1 <= interval <= 300:
        raise ValueError('Invalid test duration or interval')
    url = status_url(address)
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=False)
    stop = stop or threading.Event()
    wait = wait or stop.wait
    start, start_wall = clock(), wall()
    last_wall = None
    summary = dict(state='running', requested_hours=hours, interval_seconds=interval,
                   started_utc=datetime.fromtimestamp(start_wall, timezone.utc).isoformat(),
                   samples=0, reachable_samples=0, failed_samples=0, traffic_age_over_120_samples=0,
                   traffic_age_unknown_samples=0, provider_failed_samples=0, sampling_gaps=0,
                   max_traffic_age_seconds=None, restart_detection='not_available',
                   scope='Local Traffic freshness and reachability; no tracking/landing or visual acceptance')
    def save():
        summary['elapsed_seconds'] = round(max(0, wall()-start_wall), 1)
        target = directory/'summary.json'
        temp = directory/'summary.tmp'
        temp.write_text(json.dumps(summary, indent=2), encoding='utf-8')
        temp.replace(target)
    save()
    try:
        with (directory/'samples.jsonl').open('x', encoding='utf-8', buffering=1) as stream:
            while not stop.is_set() and clock()-start < hours*3600:
                now = wall()
                gap = last_wall is not None and (now-last_wall > interval*1.5 or now < last_wall)
                if gap:
                    summary['sampling_gaps'] += 1
                last_wall = now
                sample = {'utc': datetime.fromtimestamp(now, timezone.utc).isoformat(), 'sampling_gap': gap}
                try:
                    sample.update(sanitize(reader(url)))
                    sample['reachable'] = True
                    summary['reachable_samples'] += 1
                    age = sample['traffic_age_seconds']
                    if age is None:
                        summary['traffic_age_unknown_samples'] += 1
                    else:
                        summary['max_traffic_age_seconds'] = max(age, summary['max_traffic_age_seconds'] or 0)
                        summary['traffic_age_over_120_samples'] += int(age > 120)
                    summary['provider_failed_samples'] += int(sample['traffic_last_attempt_ok'] is False)
                except Exception:
                    sample.update(reachable=False, error='unreachable_or_invalid_status')
                    summary['failed_samples'] += 1
                summary['samples'] += 1
                stream.write(json.dumps(sample)+'\n')
                save()
                emit('status', f"Dauertest: {summary['samples']} Messungen, {summary['failed_samples']} nicht erreichbar/ungueltig, {summary['traffic_age_over_120_samples']} mit Datenalter >120 s")
                emit('progress', min(100, 100*(clock()-start)/(hours*3600)))
                wait(min(interval, max(0, hours*3600-(clock()-start))))
        summary['state'] = 'stopped' if stop.is_set() else 'completed'
    except BaseException:
        summary['state'] = 'interrupted'
        raise
    finally:
        save()
    return summary
