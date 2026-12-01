"""Host simulations only; requires GCC and Node.js. Run from any directory."""
import os,subprocess,tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[2]
os.chdir(root)
env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0')
with tempfile.TemporaryDirectory() as temp:
    flags=['gcc','-std=c11','-Wall','-Wextra','-Werror','-Wno-misleading-indentation','-fsanitize=address,undefined']
    cases=[('patrol',['tools/tests/test_patrol.c'],['tools/tests/motion_stubs']),('motion',['tools/tests/test_motion.c'],['tools/tests/motion_stubs']),('photo',['tools/tests/test_photo.c','firmware/main/photo_store.c'],['tools/tests/stubs','firmware/main']),('auto_policy',['tools/tests/test_auto_policy.c'],['firmware/main']),('vision_target',['tools/tests/test_vision_target.c','firmware/main/vision_target.c'],['firmware/main']),('vision_control',['tools/tests/test_vision_control.c'],['tools/tests/motion_stubs']),('ota',['tools/tests/test_ota.c'],['tools/tests/ota_stubs','firmware/main'])]
    for name,sources,includes in cases:
        output=str(Path(temp)/name)
        extra=['-ffunction-sections','-fdata-sections','-Wl,--gc-sections'] if name=='ota' else []
        subprocess.run(flags+extra+['-I'+s for s in includes]+sources+['-o',output],check=True)
        result=subprocess.run([output],env=env,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        print(name,':',result.stdout.strip().splitlines()[-1] if result.stdout else '(no output)')
        if result.returncode: print(result.stdout);raise SystemExit(result.returncode)
    for script in Path('web').glob('*.js'):subprocess.run(['node','--check',str(script)],check=True)
    subprocess.run(['node','tools/tests/test_web_client.js'],check=True)
    generated=str(Path(temp)/'web_assets.c')
    subprocess.run(['python3','tools/embed_web.py','web',generated],check=True)
    subprocess.run(flags+['-Ifirmware/main','-c',generated,'-o',str(Path(temp)/'web.o')],check=True)
print('PASS: host suite and generated asset compilation. This is NOT an ESP-IDF build.')
