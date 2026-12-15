import sys
import json
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock
import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import installer as app


@pytest.fixture
def bundle(tmp_path):
    data = dict(schema=1, version='test', products={}, packages={})
    for product, policy in app.PRODUCTS.items():
        entries = []
        for offset in (policy['boot_offset'], 0x8000, 0xe000, 0x10000):
            name = f'{product}-{offset}.bin'
            (tmp_path/name).write_bytes(b'firmware')
            entries.append(dict(path=name, bytes=8, sha256=app.sha(b'firmware'), offset=offset))
        data['products'][product] = dict(images=entries)
    (tmp_path/'bundle.json').write_text(json.dumps(data))
    return app.Bundle(tmp_path)


def test_bundle_integrity_and_nvs_guard(bundle):
    images = bundle.firmware('mini_800')
    assert [a for a, _ in images] == [0x2000, 0x8000, 0xe000, 0x10000]
    images[0][1].write_bytes(b'corrupt!')
    with pytest.raises(ValueError, match='beschaedigt'):
        bundle.firmware('mini_800')
    bundle.manifest['products']['mini_800']['images'][0]['offset'] = 0x9000
    with pytest.raises(ValueError, match='Layout'):
        bundle.firmware('mini_800')


def test_bundle_path_escape(bundle):
    with pytest.raises(ValueError):
        bundle.file(dict(path='../outside', bytes=8, sha256=''))


def test_mini_bundle_rejects_micro_before_hardware_access(bundle):
    manifest = bundle.root/'bundle.json'
    data = json.loads(manifest.read_text())
    del data['products']['micro_360']
    manifest.write_text(json.dumps(data))
    mini = app.Bundle(bundle.root)
    assert mini.products == ['mini_800']
    assert len(mini.firmware('mini_800')) == 4
    connect, flash = Mock(), Mock()
    for flashing in (True, False):
        with pytest.raises(ValueError, match='nicht freigegeben'):
            app.install(mini, 'COM7', 'micro_360', flash=flashing, flasher=flash, connector=connect)
    flash.assert_not_called()
    connect.assert_not_called()


def board_commands(chip='ESP32-P4', revision=302, size='32MB'):
    esp = Mock(CHIP_NAME=chip)
    esp.get_chip_revision.return_value = revision
    esp.flash_md5sum.return_value = 'saved-settings'
    commands = Mock()
    commands.detect_chip.return_value = esp
    commands.run_stub.return_value = esp
    commands.detect_flash_size.return_value = size
    return esp, commands


@pytest.mark.parametrize('chip,revision,size', [('ESP32-S3', 0, '16MB'), ('ESP32-P4', 100, '32MB'), ('ESP32-P4', 302, '16MB')])
def test_wrong_hardware_never_writes(chip, revision, size):
    esp, commands = board_commands(chip, revision, size)
    with pytest.raises(ValueError):
        app.flash_firmware('COM7', 'mini_800', [], commands=commands)
    commands.write_flash.assert_not_called()
    esp._port.close.assert_called_once()


def test_flash_preserves_settings_and_resets(bundle):
    esp, commands = board_commands()
    result = app.flash_firmware('COM7', 'mini_800', bundle.firmware('mini_800'), commands=commands)
    assert result['settings_preserved']
    assert esp.flash_md5sum.call_count == 2
    assert commands.write_flash.call_args.kwargs['erase_all'] is False
    esp.hard_reset.assert_called_once()
    esp._port.close.assert_called_once()


def test_failed_flash_still_releases_usb(bundle):
    esp, commands = board_commands()
    commands.write_flash.side_effect = RuntimeError('unplugged')
    with pytest.raises(RuntimeError, match='unplugged'):
        app.flash_firmware('COM7', 'mini_800', bundle.firmware('mini_800'), commands=commands)
    esp._port.close.assert_called_once()


def test_reconnect_uses_identity():
    ports = [SimpleNamespace(device='COM7', serial_number='other'), SimpleNamespace(device='COM9', serial_number='AA:BB')]
    assert app.reconnect_port('COM7', 'aabb', ports) == 'COM9'
    assert app.reconnect_port('COM7', 'missing', ports) is None


def test_invalid_package_prevents_flashing(bundle, tmp_path):
    flash = Mock()
    bad = tmp_path/'bad.zip'
    bad.write_bytes(b'not a zip')
    with pytest.raises(Exception):
        app.install(bundle, 'COM7', 'mini_800', [bad], flasher=flash)
    flash.assert_not_called()


def test_post_flash_error_explains_recovery(bundle):
    connector = Mock(side_effect=RuntimeError('USB fehlt'))
    with pytest.raises(RuntimeError, match='Firmware ist installiert'):
        app.install(bundle, 'COM7', 'mini_800', flasher=Mock(return_value={}), connector=connector)


def test_cancel_preflight_never_flashes(bundle):
    flash = Mock()
    with pytest.raises(InterruptedError):
        app.install(bundle, 'COM7', 'mini_800', cancelled=lambda: True, flasher=flash)
    flash.assert_not_called()


def test_complete_sequence_and_cleanup(bundle, monkeypatch):
    order = []
    packages = []
    def package(kind, progress):
        value = SimpleNamespace(kind=kind, version='test', close=Mock())
        packages.append(value)
        order.append('validate-'+kind)
        return value
    monkeypatch.setattr(app, 'Package', package)
    client = Mock()
    client.call.return_value = {'sd': True, 'protocol': 1}
    def flash(*args):
        order.append('flash')
        return {'settings_preserved': True}
    def connect(*args):
        order.append('connect')
        return client, {'sd': True}, 'COM9'
    def upload(client, package, *args):
        order.append('upload-'+package.kind)
        return {'ok': True}
    monkeypatch.setattr(app, 'upload', upload)
    result = app.install(bundle, 'COM7', 'mini_800', ['library', 'maps'], flasher=flash, connector=connect)
    assert order == ['validate-library', 'validate-maps', 'flash', 'connect', 'upload-library', 'upload-maps']
    assert result['port'] == 'COM9'
    client.close.assert_called_once()
    for package in packages:
        package.close.assert_called_once()


def test_missing_sd_after_flash_is_recoverable(bundle, monkeypatch):
    package = SimpleNamespace(kind='library', version='test', close=Mock())
    monkeypatch.setattr(app, 'Package', Mock(return_value=package))
    upload = Mock()
    monkeypatch.setattr(app, 'upload', upload)
    client = Mock()
    with pytest.raises(RuntimeError, match='Firmware ist installiert.*Keine SD-Karte'):
        app.install(bundle, 'COM7', 'mini_800', ['library'], flasher=Mock(return_value={}),
                    connector=Mock(return_value=(client, {'sd': False}, 'COM7')))
    upload.assert_not_called()
    package.close.assert_called_once()
    client.close.assert_called_once()


@pytest.mark.parametrize('choice', [None, True, False])
def test_reporting_choice_preserved_or_explicitly_saved(bundle, choice):
    client = Mock()
    client.call.side_effect = lambda op, **kwargs: ({'ok': True, 'missing_reporting': kwargs['missing_reporting']}
        if op == 'preferences' else {'protocol': 1, 'sd': True})
    app.install(bundle, 'COM7', 'mini_800', flash=False, connector=lambda *args: (client, {'sd': True}, 'COM7'), missing_reporting=choice)
    calls = [c for c in client.call.call_args_list if c.args[0] == 'preferences']
    assert len(calls) == (0 if choice is None else 1)
    if calls:
        assert calls[0].kwargs == {'missing_reporting': choice}
    client.close.assert_called_once()


def test_bad_reporting_choice_cannot_flash(bundle):
    flash = Mock()
    with pytest.raises(ValueError):
        app.install(bundle, 'COM7', 'mini_800', flasher=flash, missing_reporting='yes')
    flash.assert_not_called()


def test_reporting_save_failure_is_not_success(bundle):
    client = Mock()
    client.call.side_effect = RuntimeError('Preference was not confirmed saved')
    with pytest.raises(RuntimeError, match='not confirmed'):
        app.install(bundle, 'COM7', 'mini_800', flash=False, connector=lambda *args: (client, {'sd': True}, 'COM7'), missing_reporting=True)
    client.close.assert_called_once()
