import json
import sys
import threading
from pathlib import Path
import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import soak_monitor as soak


def status(age=10):
    return dict(product='PlaneSlate Mini', simulation=False, version='0.9.0-dev', phase='online',
                traffic_age_seconds=age, traffic_last_attempt_ok=True, sd_status='SD mounted',
                ssid='SECRET', request_key='SECRET', location_name='SECRET', selected_airline='SECRET')


def test_allowlist_does_not_record_private_fields():
    value = soak.sanitize(status())
    assert 'SECRET' not in json.dumps(value)
    assert value['traffic_age_seconds'] == 10
    raw = status(); raw['phase'] = 'SECRET'; raw['version'] = 'SECRET with spaces'
    assert 'SECRET' not in json.dumps(soak.sanitize(raw))
    for raw in ({}, dict(status(), simulation=True), dict(status(), product='PlaneSlate Micro')):
        with pytest.raises(ValueError): soak.sanitize(raw)


@pytest.mark.parametrize('address', ['https://planeslate.local', 'example.com', '192.168.1.2/path',
                                     'http://user:password@192.168.1.2', '192.168.1.2?secret=1'])
def test_only_local_status_endpoint(address):
    with pytest.raises(ValueError): soak.status_url(address)


def test_failed_samples_recovery_and_sampling_gap(tmp_path):
    now = [0]
    reads = iter([status(200), OSError('SECRET'), status(5)])
    def reader(url):
        result = next(reads)
        if isinstance(result, Exception): raise result
        return result
    def wait(seconds): now[0] += 100 if now[0] == 60 else seconds
    result = soak.monitor('192.168.1.2', tmp_path/'run', hours=180/3600, reader=reader,
                          clock=lambda: now[0], wall=lambda: now[0], wait=wait)
    assert result['state'] == 'completed' and result['samples'] == 3
    assert result['sampling_gaps'] == 1 and result['failed_samples'] == 1
    assert result['traffic_age_over_120_samples'] == 1
    assert result['restart_detection'] == 'not_available'
    assert 'SECRET' not in (tmp_path/'run/samples.jsonl').read_text()
    assert json.loads((tmp_path/'run/summary.json').read_text()) == result


def test_stop_and_never_overwrite_report(tmp_path):
    stop = threading.Event()
    def wait(seconds): stop.set()
    result = soak.monitor('planeslate.local', tmp_path/'run', reader=lambda url: status(), stop=stop, wait=wait)
    assert result['state'] == 'stopped' and result['samples'] == 1
    with pytest.raises(FileExistsError): soak.monitor('planeslate.local', tmp_path/'run')
