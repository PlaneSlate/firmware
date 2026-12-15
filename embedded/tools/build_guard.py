"""Enforce the source/product boundary on every PlatformIO build."""
from pathlib import Path
import runpy

Import("env")
runpy.run_path(str(Path(env['PROJECT_DIR'])/'tools/check_sources.py'))

if env['PIOENV'] in ('plus_1280_v13','plus_1280','mini_800','mini_800_v13'):
    import re, hashlib, json
    root=Path(env['PROJECT_DIR'])
    provenance=json.loads((root/'include/hosted-rpc-provenance.json').read_text())
    variant='esp32p4_es' if env['PIOENV'] in ('mini_800_v13','plus_1280_v13') else 'esp32p4'
    sdk=Path(env.PioPlatform().get_package_dir('framework-arduinoespressif32-libs'))/variant/'include'/provenance['header']
    assert hashlib.sha256(sdk.read_bytes()).hexdigest()==provenance['header_sha256'], 'Hosted RPC ABI changed; re-audit transaction guard'
    functions=re.findall(r'^HOSTED_RPC\((\w+)\)',(root/'include/hosted_rpc_functions.inc').read_text(),re.M)
    assert len(functions)==provenance['entries']
    env.Append(LINKFLAGS=['-Wl,--wrap='+name for name in functions])

    env.Append(LINKFLAGS=['-Wl,--wrap=heap_caps_aligned_alloc'])

    import os
    if os.environ.get('PLANESLATE_WIFI_SELFTEST')=='1':
        env.Append(CPPDEFINES=['PLANESLATE_WIFI_SELFTEST'])

# The Pre-v3 SDK supports a wider image revision range by default. This
# separately labelled Plus package must also refuse other revisions at boot.
if env['PIOENV'] == 'plus_1280_v13':
    def restrict_plus_revision(source, target, env):
        if '--min-rev-full' not in env.get('ELF2BINFLAGS', []):
            env.Append(ELF2BINFLAGS=['--min-rev-full','103','--max-rev-full','103'])
    env.AddPreAction('$BUILD_DIR/${PROGNAME}.bin', restrict_plus_revision)
