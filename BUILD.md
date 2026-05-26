# ☀️ SolarDiverter — Build Instructions

## Pré-requisitos

### Sistema Operativo
- Windows, Linux ou macOS
- Python 3.6 ou superior

### Software Necessário
1. **PlatformIO Core** (recomendado via Visual Studio Code)
   ```bash
   pip install platformio
   ```

2. **Dependências de construção**
   - GCC arm (incluído no PlatformIO)
   - esptool.py (incluído no PlatformIO)

3. **Ambiente de Desenvolvimento (opcional)**
   - Visual Studio Code com extensão PlatformIO

## Instalação Rápida

### 1. Clone ou descarregue o repositório

```bash
git clone https://github.com/usuario/SolarDiverter.git
cd SolarDiverter
```

### 2. Instalar PlatformIO (se não tiver)

**Via VS Code:**
1. Abrir VS Code
2. Extensões → Procurar "PlatformIO"
3. Instalar "PlatformIO IDE"
4. Reiniciar VS Code

**Via CLI:**
```bash
pip install platformio
```

### 3. Compilar o projeto

```bash
# Build para ESP32-WROOM-32U
pio run -e esp32-wroom-32u

# Ou (shorthand)
platformio run
```

**Esperado:**
```
Memory Usage:
Data:     xxx bytes (yyy%)
Progra:   xxxx bytes (zzz%)
Build successful!
```

### 4. Flash para o ESP32

#### Opção A: Via PlatformIO (automático)

```bash
# Conectar ESP32 por USB, depois:
pio run -t upload

# Ou selecionar porta específica:
pio run -t upload --upload-port COM3
```

#### Opção B: Via script manual

**Windows:**
```cmd
esptool\flash.bat COM3
```

**Linux/macOS:**
```bash
chmod +x esptool/flash.sh
esptool/flash.sh /dev/ttyUSB0
```

#### Opção C: Via esptool.py direto

```bash
python -m esptool --chip esp32 --port COM3 --baud 921600 \
    --before default_reset --after hard_reset write_flash -z \
    --flash_mode dio --flash_freq 40m --flash_size keep \
    0x1000 .pio/build/esp32-wroom-32u/firmware.bin
```

## Troubleshooting Build

### Erro: "Platform esp32 is not installed"

```bash
pio platform install espressif32@latest
```

### Erro: "Library not found"

```bash
pio run --update-libraries
```

### Erro: Compilação lenta

PlatformIO baixa as toolchains na primeira execução (pode demorar 5-10 min):
- Ser paciente ☕
- Verificar conexão à internet
- Usar `-v` para verbose mode:
  ```bash
  pio run -v
  ```

### Erro: "firmware.bin too large"

O ESP32 tem memória limitada. Se o firmware não cabe:
1. Remover bibliotecas não usadas em `platformio.ini`
2. Reduzir buffers em `config.h`
3. Usar `pio run -t compiledb` para análise

## Optimizações de Build

### Build rápido (development)

```ini
# platformio.ini
build_flags = -O1 -DDEBUG=1
```

### Build optimizado (release)

```ini
# platformio.ini
build_flags = -Os -DNDEBUG
```

### Gerar arquivo de mapa (para debug)

```bash
pio run -e esp32-wroom-32u
# Output: .pio/build/esp32-wroom-32u/firmware.elf
```

## Desenvolvimento

### Modo Watch (recompila automaticamente)

```bash
pio run --watch
```

### Monitor Serial durante compilação

```bash
pio run -t upload -t monitor
```

### Debug com GDB (avançado)

```bash
pio debug
```

## Estrutura de Output

```
.pio/
├── build/
│   └── esp32-wroom-32u/
│       ├── firmware.bin      ← Arquivo para flash
│       ├── firmware.elf      ← Para debug
│       ├── .sconsign.dblite  ← Cache de build
│       └── ... (objetos compilados)
└── libdeps/
    ├── ArduinoJson/
    ├── PubSubClient/
    └── ... (bibliotecas baixadas)
```

## Limpeza

### Limpar build anterior

```bash
pio run -t clean
```

### Reset completo (risco!)

```bash
pio run --update-libraries --update-platforms
```

## Custom Build Flags

Adicionar ao `platformio.ini`:

```ini
build_flags =
    -std=c++17
    -Wall
    -Wextra
    -DLOG_LEVEL=3
    -DMAX_DEVICES=3
```

Usar no código:

```cpp
#ifdef LOG_LEVEL
Serial.printf("Debug level: %d\n", LOG_LEVEL);
#endif
```

## Continuous Integration (CI)

### GitHub Actions

Criar `.github/workflows/build.yml`:

```yaml
name: Build SolarDiverter

on: [push, pull_request]

jobs:
  build:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v2
      - name: Set up Python
        uses: actions/setup-python@v2
        with:
          python-version: '3.9'
      - name: Install PlatformIO
        run: pip install platformio
      - name: Run PlatformIO Build
        run: pio run
```

## Deploy e Distribuição

### Copiar firmware para release

```bash
mkdir -p bin
cp .pio/build/esp32dev/firmware.bin bin/solardiverter-lite-v1.0.3.bin
cp .pio/build/esp32dev/firmware.elf bin/solardiverter-lite-v1.0.3.elf
```

### Gerar checksum

```bash
sha256sum bin/solardiverter-lite-v1.0.3.bin > bin/checksum.sha256
```

## Environment Variables

Para CI/CD ou build remoto:

```bash
export PLATFORMIO_BUILD_FLAGS="-DVERSION=1.0.3"
pio run
```

## Troubleshooting Port/Upload

### Timeout durante upload

```bash
pio run -t upload --upload-port COM3 --verbose
```

### Dispositivo não é encontrado

```bash
# Listar portas disponíveis
python -m esptool detect_chip --port auto
```

### Reinstalar driver USB

- Driver CH340G padrão (Windows):
  https://sparks.gogo.co.nz/ch340.html
- Linux: `apt install ch340-dkms`

## Próximos Passos

1. Flash bem-sucedido ✓
2. Abrir Serial Monitor: `pio device monitor`
3. Verificar boot messages
4. Testar hardware com botão
5. Configurar WiFi via AP
6. Aceder Web UI

---

## Dicas Finais

- **Sempreguardar configurações**: Usar Web UI para persistir
- **Monitoramento**: Abrir Serial Monitor durante operação
- **Logs**: Adicionar `Serial.println()` para debug
- **Teste incremental**: Build → Flash → Teste 1 coisa
- **Backup**: Copiar `firmware.bin` após sucesso

Boa compilação! 🚀
