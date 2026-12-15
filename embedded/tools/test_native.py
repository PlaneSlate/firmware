"""Build and run real C++ domain tests with a supplied C++ compiler or Zig."""
from pathlib import Path
import argparse
import os
import subprocess
import hashlib
import json

ROOT = Path(__file__).resolve().parents[1]

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--compiler', required=True, type=Path)
    parser.add_argument('--build-dir', type=Path, help='Isolated native output/cache directory')
    parser.add_argument('--services-case', choices=['all','airport-maps','rain-radar'], default='all',help='Run one focused service case after compiling the same services runner')
    parser.add_argument('--ui-case', choices=['free-rotation','native-micro','all','airport','sky-view','device-settings','radar-runways','radar-motion','tracking-screens'], default='all',help='Run focused UI cases after compiling the UI runner')
    parser.add_argument('--suite', choices=['domain', 'services', 'setup', 'ui', 'reports', 'history', 'wifi', 'startup', 'details', 'details_ui'], nargs='+', default=['domain', 'services', 'setup', 'ui', 'reports', 'history', 'wifi', 'startup'])
    args = parser.parse_args()
    build = args.build_dir.resolve() if args.build_dir else ROOT/'build/native'
    build.mkdir(parents=True, exist_ok=True)
    from image_fixtures import generate
    if args.suite != ['ui'] or args.ui_case not in ('radar-runways','radar-motion','tracking-screens'):
        generate(build)
    command = [str(args.compiler)]
    if args.compiler.stem == 'zig':
        command += ['c++']
    command += ['-std=c++17', '-Wall', '-Wextra', '-Werror', '-O1',
                '-I'+str(ROOT/'lib/domain/include'), '-I'+str(ROOT/'include'),
                '-isystem', str(ROOT/'lib/png/src'), '-isystem', str(ROOT/'lib/jpeg/src'), '-D__LINUX__', '-DPNG_MAX_BUFFERED_PIXELS=16386',
                '-I'+str(ROOT/'lib/ui/include'), '-I'+str(ROOT/'lib/services/include'), '-I'+str(ROOT/'lib/setup/include')]
    if args.ui_case=='native-micro':command += ['-DPLANESLATE_NATIVE_UI_TEST=1']
    env = os.environ.copy()
    env['ZIG_GLOBAL_CACHE_DIR'] = str(build/'zig-cache')
    suites = {}
    for suite in args.suite:
        exe = build/(suite+'_tests'+('.exe' if os.name == 'nt' else ''))
        sources = sorted((ROOT/'lib/domain/src').glob('*.cpp')) + [ROOT/f'tests/{suite}_tests.cpp']
        if suite in ['wifi', 'startup']: sources = [ROOT/f'tests/{"ui" if suite == "details_ui" else suite}_tests.cpp']
        arguments = []
        if suite == 'history':
            sources += [ROOT/'lib/services/src/aircraft_interest.cpp']
        if suite in ['services', 'setup', 'ui', 'reports', 'details', 'details_ui']:
            sources += sorted((ROOT/'lib/services/src').glob('*.cpp'))
        if suite == 'services':
            arguments = [str(ROOT/'tests/fixtures/adsb-point.json'), str(build)]
        if suite == 'details':
            arguments = [str(build)]
        if suite == 'setup':
            arguments = ['--places-assets',str(ROOT/'web/airports.json.gz'),str(ROOT/'web/cities.json.gz'),'--place-index',str(ROOT/'web/place-index.bin.gz')]
        objects = []
        if suite in ['services', 'setup', 'ui', 'reports', 'details', 'details_ui']:
            for source in sorted((ROOT/'lib/png/src').glob('*'))+sorted((ROOT/'lib/jpeg/src').glob('*.cpp')):
                if source.suffix not in ['.c','.cpp']: continue
                obj=build/(source.stem+'.o')
                driver=[str(args.compiler), 'cc' if source.suffix=='.c' else 'c++']
                subprocess.run(driver+['-O1','-D__LINUX__','-DPNG_MAX_BUFFERED_PIXELS=16386','-I'+str(ROOT/'lib/png/src'),'-I'+str(ROOT/'lib/jpeg/src'),'-c',str(source),'-o',str(obj)],cwd=build,env=env,check=True)
                objects.append(str(obj))
        if suite in ['ui', 'details_ui']:
            sources += sorted((ROOT/'lib/ui/src').glob('*.cpp'))
            arguments = [str(build)]
        if suite in ['setup', 'ui', 'details_ui']:
            sources += sorted((ROOT/'lib/setup/src').glob('*.cpp'))
            c_command = [str(args.compiler), 'cc'] if args.compiler.stem == 'zig' else [str(args.compiler), '-x', 'c']
            obj = build/'qrcodegen.o'
            subprocess.run(c_command + ['-std=c99','-O1','-I'+str(ROOT/'lib/setup/include'),'-c',str(ROOT/'lib/setup/src/qrcodegen.c'),'-o',str(obj)], cwd=build, env=env, check=True)
            objects += [str(obj)]
        subprocess.run(command + [str(p) for p in sources] + objects + ['-o', str(exe)], cwd=build, env=env, check=True)
        if suite=='services' and args.services_case!='all':arguments=['--'+args.services_case,str(build)]
        if suite=='ui' and args.ui_case=='free-rotation':arguments=['--free-rotation',str(build)]
        if suite=='ui' and args.ui_case=='native-micro':arguments=['--native-micro',str(build)]
        if suite=='ui' and args.ui_case=='airport':arguments=['--airport-ui',str(build)]
        if suite=='ui' and args.ui_case=='sky-view':arguments=['--sky-view',str(build)]
        if suite=='ui' and args.ui_case=='device-settings':arguments=['--device-settings',str(build)]
        if suite=='ui' and args.ui_case=='radar-runways':arguments=['--radar-runways',str(build)]
        if suite=='ui' and args.ui_case=='radar-motion':arguments=['--radar-motion',str(build)]
        if suite=='ui' and args.ui_case=='tracking-screens':arguments=['--tracking-screens',str(build)]
        result = subprocess.run([str(exe)] + arguments, cwd=build, capture_output=True, text=True)
        if result.returncode:
            print(result.stderr, end='', flush=True)
            result.check_returncode()
        print(result.stdout, end='', flush=True)
        key=args.services_case.replace('-','_') if suite=='services' and args.services_case!='all' else 'airport_ui' if suite=='ui' and args.ui_case=='airport' else args.ui_case.replace('-','_') if suite=='ui' and args.ui_case!='all' else suite
        suites[key] = int(result.stdout.split()[0]) if suite != 'reports' else 1
    sources = sorted(p for folder in ['lib/domain', 'lib/services', 'lib/setup', 'lib/ui', 'lib/png', 'lib/jpeg', 'tests'] for p in (ROOT/folder).rglob('*') if p.is_file() and '__pycache__' not in p.parts)
    report = {'status': 'passed', 'checks': sum(suites.values()), 'suites': suites,
              'compiler': str(args.compiler), 'sources': {p.relative_to(ROOT).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in sources}}
    filename = 'results.json' if set(args.suite) == {'domain', 'services', 'setup', 'ui', 'reports', 'history', 'wifi', 'startup'} and args.services_case==args.ui_case=='all' else 'partial-results.json'
    (build/filename).write_text(json.dumps(report, indent=2), encoding='utf-8')
