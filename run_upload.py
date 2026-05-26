import subprocess
import sys
import os

r = subprocess.run(
    ['platformio', 'run', '--target', 'upload'],
    capture_output=True,
    text=True,
    cwd='d:/1002copiacopia2002ok/pro'
)
out = r.stdout + r.stderr
with open('d:/1002copiacopia2002ok/upload_fix.txt', 'w') as f:
    f.write(out)
lines = out.split('\n')
for l in lines[-30:]:
    print(l)
print(f"\nEXIT CODE: {r.returncode}")
