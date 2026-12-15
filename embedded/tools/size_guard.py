"""Check the actual OTA binary, including image padding, before release."""
from pathlib import Path

Import('env')
def check_binary(source,target,env):
    capacity={'micro_360':0x640000,'micro_480':0x640000,'micro_466':0x640000,'micro_466_waveshare':0x640000,'micro_240':0x640000,'mini_800':0x780000,'mini_800_v13':0x780000,'plus_1280':0x780000,'plus_1280_v13':0x780000}[env['PIOENV']]
    binary=Path(env.subst('$BUILD_DIR/firmware.bin'))
    size=binary.stat().st_size
    if size>capacity:
        raise RuntimeError(f'{env["PIOENV"]} OTA binary exceeds its partition: {size} > {capacity}')
    print(f'OTA binary verified: {size} / {capacity} bytes')

env.AddPostAction('$BUILD_DIR/${PROGNAME}.bin',check_binary)
