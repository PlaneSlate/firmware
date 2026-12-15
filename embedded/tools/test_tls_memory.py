import argparse
from pathlib import Path
import os,subprocess,json,hashlib
root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser();parser.add_argument('--compiler',type=Path,required=True);parser.add_argument('--build-dir',type=Path);args=parser.parse_args()
output=args.build_dir.resolve() if args.build_dir else root/'build/tls-memory';output.mkdir(parents=True,exist_ok=True)
env=dict(os.environ,ZIG_GLOBAL_CACHE_DIR=str(output/'zig-cache'))
for product,macro in [('micro_360','PLANESLATE_MICRO'),('mini_800','PLANESLATE_MINI')]:
    exe=output/(product+'.exe')
    command=[str(args.compiler.resolve()),'c++','-std=c++17','-Wall','-Wextra','-Werror','-O1','-D'+macro+'=1',
        '-I'+str(root/'tests/tls_memory/fakes'),str(root/'src/esp_tls_memory.cpp'),str(root/'tests/tls_memory/allocator_test.cpp'),'-o',str(exe)]
    subprocess.run(command,env=env,check=True);subprocess.run([str(exe)],check=True)
exe=output/'json_allocator.exe'
subprocess.run([str(args.compiler.resolve()),'c++','-std=c++17','-Wall','-Wextra','-Werror','-O1','-UNDEBUG','-DARDUINO_ARCH_ESP32=1',
    '-I'+str(root/'tests/tls_memory/fakes'),'-I'+str(root/'lib/services/include'),str(root/'tests/tls_memory/json_allocator_test.cpp'),'-o',str(exe)],env=env,check=True)
subprocess.run([str(exe)],check=True)
exe=output/'reports_allocator.exe'
report_sources=[*sorted((root/'lib/domain/src').glob('*.cpp')),root/'lib/services/src/aircraft_interest.cpp',root/'lib/services/src/storage.cpp',root/'lib/services/src/missing_reports.cpp',root/'tests/tls_memory/reports_allocator_test.cpp']
subprocess.run([str(args.compiler.resolve()),'c++','-std=c++17','-Wall','-Wextra','-Werror','-O1','-UNDEBUG','-DARDUINO_ARCH_ESP32=1',
    '-I'+str(root/'tests/tls_memory/fakes'),'-I'+str(root/'lib/domain/include'),'-I'+str(root/'lib/services/include'),*map(str,report_sources),'-o',str(exe)],env=env,check=True)
subprocess.run([str(exe)],check=True)
exe=output/'network_client.exe'
subprocess.run([str(args.compiler.resolve()),'c++','-std=c++17','-Wall','-Wextra','-Werror','-O1','-UNDEBUG',
    '-I'+str(root/'tests/network_client/fakes'),'-I'+str(root/'include'),'-I'+str(root/'lib/services/include'),
    str(root/'tests/network_client/client_test.cpp'),'-o',str(exe)],env=env,check=True)
subprocess.run([str(exe)],check=True)
sources=[root/'src/esp_tls_memory.cpp',root/'tests/tls_memory/allocator_test.cpp',root/'tests/tls_memory/json_allocator_test.cpp',root/'lib/services/include/planeslate/json_helpers.hpp',root/'include/esp_diagnostic_client.hpp',root/'lib/services/include/planeslate/network_diagnostics.hpp',*report_sources,*sorted((root/'tests/tls_memory/fakes').rglob('*')),*sorted((root/'tests/network_client').rglob('*'))]
(output/'results.json').write_text(json.dumps(dict(status='passed',products=['micro_360','mini_800'],sources={p.relative_to(root).as_posix():hashlib.sha256(p.read_bytes()).hexdigest() for p in sources if p.is_file()}),indent=2))
