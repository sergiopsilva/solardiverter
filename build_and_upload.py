import subprocess, sys

print("Building firmware...")
r = subprocess.run(
    ["pio", "run"],
    cwd=r"d:\1002copiacopia2002ok\pro",
    capture_output=False
)
print("Build RC:", r.returncode)
if r.returncode != 0:
    sys.exit(1)

print("\nUploading firmware...")
r2 = subprocess.run([
    'd:/1002copiacopia2002ok/releases/v1.3.3-pro/esptool.exe',
    '--chip','esp32','--port','COM4','--baud','921600',
    'write_flash','-z','--flash_mode','dio','--flash_freq','40m','--flash_size','4MB',
    '0x10000','d:/1002copiacopia2002ok/pro/.pio/build/esp32dev/firmware.bin'
])
print("Upload RC:", r2.returncode)
