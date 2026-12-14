"""Compile actual gauge pages with actual LovyanGFX, no display or serial port."""
from pathlib import Path
import os, shutil, subprocess
root=Path(__file__).resolve().parents[1]
os.chdir(root)
tmp=root/'tmp'
tmp.mkdir(exist_ok=True)
(root/'design/preview-tech-trial').mkdir(parents=True,exist_ok=True)
lib=Path('.pio/libdeps/twai-gauge/LovyanGFX/src')
if not (lib/'LovyanGFX.hpp').is_file():
    raise SystemExit('LovyanGFX not found; run PlatformIO firmware build first')
zig_path=os.environ.get('ZIG') or shutil.which('zig')
if not zig_path:
    raise SystemExit('Zig compiler not found; set ZIG to the executable or add Zig to PATH')
zig=Path(zig_path)
env=os.environ.copy()
env['ZIG_GLOBAL_CACHE_DIR']=str(root/'tmp/zig-global')
env['ZIG_LOCAL_CACHE_DIR']=str(root/'tmp/zig-local')
sources=[Path('tools/host_preview/main.cpp')]+[Path('src')/n for n in ('buzzer.cpp','gauge_ui.cpp','gauge_pages.cpp','gauge_custom.cpp','gauge_pixel.cpp','gauge_model.cpp','boost_status.cpp','ui_fonts.cpp','ui_font_data.cpp','v1_font_data.cpp','settings_menu.cpp','settings_palette.cpp','touch_input.cpp','wifi_record_server.cpp','v1_protocol.cpp','ble_runtime.cpp','ble_elm327.cpp','wifi_elm327.cpp')]
sources += [lib/'lgfx/v1'/n for n in ('LGFXBase.cpp','LGFX_Sprite.cpp','lgfx_fonts.cpp')]
sources += [Path('src/uds_client.cpp'),Path('src/lamp_test.cpp')]
sources += list((lib/'lgfx/v1/misc').glob('*.cpp'))
sources += [lib/'lgfx/v1/panel/Panel_Device.cpp']
sources += list((lib/'lgfx/utility').glob('*.c'))
sources += list((lib/'lgfx/Fonts').rglob('*.c'))
objects=[]
for source in [s for s in sources if s.suffix=='.c']:
    obj=Path('tmp')/(source.stem+'.o')
    subprocess.run([str(zig),'cc','-O2','-I'+str(lib),'-c',str(source),'-o',str(obj)],env=env,check=True)
    objects.append(obj)
sources=[s for s in sources if s.suffix!='.c']+objects
preview_exe=Path(os.environ.get('GAUGE_PREVIEW_EXE','tmp/gauge-preview-test.exe'))
preview_exe.parent.mkdir(parents=True,exist_ok=True)
cmd=[str(zig),'c++','-std=c++17','-O2','-UNDEBUG','-DARDUINO=10800','-DGAUGE_HOST_PREVIEW=1','-Itools/host_preview','-Iinclude','-I'+str(lib),'-ffunction-sections','-fdata-sections','-Wno-deprecated-declarations',*map(str,sources),'-o',str(preview_exe)]
with open('tmp/host-preview-build.log','w',encoding='utf-8') as log:
    result=subprocess.run(cmd,env=env,stdout=log,stderr=subprocess.STDOUT)
if result.returncode:
    print(Path('tmp/host-preview-build.log').read_text(encoding='utf-8',errors='replace')[-12000:])
    raise SystemExit(result.returncode)
print('Host preview build passed. Full log in tmp/host-preview-build.log',flush=True)
checks=('PAGE_LIST','PROGRESS','V1_FIX','REVISIONS','LAMP_LAYOUT','BAR','UDS')
subprocess.run([str(preview_exe)],check=True)
if not any('GAUGE_'+check+'_ONLY' in env for check in checks):
    for check in checks:
        print('Running',check,flush=True)
        subprocess.run([str(preview_exe)],env={**env,'GAUGE_'+check+'_ONLY':'1'},check=True)
    popup=tmp/'v1-popup-test.exe'
    subprocess.run([str(zig),'c++','-std=c++17','-O2','-UNDEBUG','-Iinclude',
                    'tools/host_preview/v1_popup_test.cpp','-o',str(popup)],env=env,check=True)
    subprocess.run([str(popup)],check=True)
    print('All host checks passed')

