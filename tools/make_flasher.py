import base64, hashlib, subprocess, sys
# make_flasher.py <version> [image] [installer]
b = open(sys.argv[2] if len(sys.argv) > 2 else 'build/wavex-dm32.bin', 'rb').read()
subprocess.check_call(['gcc', '-Isrc', '-o', 'build/layout', 'tools/layout.c'])	# no pointers or 64-bit fields: the same layout as on the radio
layout = subprocess.check_output(['build/layout']).decode()
t = open('tools/flasher-template.html').read()
t = t.replace('__VERSION__', sys.argv[1]).replace('__B64__', base64.b64encode(b).decode()) \
     .replace('__SHA__', hashlib.sha256(b).hexdigest()).replace('__SIZE__', str(round(len(b) / 1024))) \
     .replace('__LAYOUT__', layout)
open(sys.argv[3] if len(sys.argv) > 3 else 'build/wavex-dm32-installer.html', 'w').write(t)
print('installer', len(t), layout)
