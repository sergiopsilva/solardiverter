import subprocess
r = subprocess.run([
    'd:/1002copiacopia2002ok/releases/v1.3.3-pro/esptool.exe',
    '--chip','esp32','--port','COM4','--baud','921600',
    'write_flash','-z','--flash_mode','dio','--flash_freq','40m','--flash_size','4MB',
    '0x10000','d:/1002copiacopia2002ok/pro/.pio/build/esp32dev/firmware.bin'
])
print('FW RC:', r.returncode)
