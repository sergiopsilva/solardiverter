# 📡 Guia de Atualização OTA - SolarDiverter PRO

## ✅ IMPLEMENTAÇÃO CONCLUÍDA

O SolarDiverter PRO agora suporta atualizações **OTA (Over-The-Air)** via rede WiFi!

---

## 🎯 O QUE FOI IMPLEMENTADO

### 1. **Partições OTA Configuradas**
Arquivo: `partitions_ota.csv`

```
Partição       Tamanho    Função
─────────────  ─────────  ──────────────────────────────────
factory (app0) 1.5 MB     Firmware principal
ota_0 (app1)   1.5 MB     Partição de atualização OTA
spiffs         896 KB     Interface web + configurações
nvs            24 KB      Credenciais WiFi + configs
```

**Firmware atual:** ~1.35 MB ✅ **Cabe perfeitamente** (margem de 150 KB)

### 2. **Endpoints HTTP Disponíveis**
- ✅ `POST /update` - Upload de firmware (.bin)
- ✅ `POST /update-spiffs` - Upload de filesystem (.bin)
- ✅ Autenticação obrigatória
- ✅ Verificação de integridade
- ✅ Reinício automático

### 3. **Interface de Upload**
Arquivo: `pro/data_src/ota.html`
- Interface gráfica moderna
- Drag & drop de arquivos
- Barra de progresso em tempo real
- Validação de tamanho
- Mensagens de status

---

## 🚀 COMO USAR

### **Método 1: Interface Web (Recomendado)**

1. **Acesse a página OTA:**
   ```
   http://192.168.1.86/ota.html
   ```

2. **Faça upload do firmware:**
   - Clique em "Escolher firmware.bin"
   - Selecione o arquivo `.pio/build/esp32dev/firmware.bin`
   - Clique em "Enviar Firmware"
   - Aguarde a barra de progresso chegar a 100%
   - O dispositivo reinicia automaticamente

3. **Atualize a interface web (opcional):**
   - Clique em "Escolher spiffs.bin"
   - Selecione o arquivo `.pio/build/esp32dev/spiffs.bin`
   - Clique em "Enviar SPIFFS"
   - Aguarde a conclusão e reinício

### **Método 2: cURL (Linha de Comando)**

**Upload de Firmware:**
```powershell
curl -F "file=@.pio\build\esp32dev\firmware.bin" http://192.168.1.86/update
```

**Upload de SPIFFS:**
```powershell
curl -F "file=@.pio\build\esp32dev\spiffs.bin" http://192.168.1.86/update-spiffs
```

### **Método 3: PlatformIO (Desenvolvimento)**

**Configurar upload OTA no `platformio.ini`:**
```ini
upload_protocol = espota
upload_port = 192.168.1.86
upload_flags = --port=3232
```

**Comando:**
```powershell
platformio run --target upload
```

---

## 🔄 PROCESSO OTA (Como Funciona)

```
┌─────────────────────────────────────────────────────────┐
│ 1. Usuário envia firmware.bin para /update             │
│    ↓                                                    │
│ 2. ESP32 verifica autenticação                         │
│    ↓                                                    │
│ 3. Escreve novo firmware na partição ota_0 (app1)      │
│    ↓                                                    │
│ 4. Valida checksum e integridade                       │
│    ↓                                                    │
│ 5. Marca app1 como próximo boot                        │
│    ↓                                                    │
│ 6. Reinicia o ESP32                                     │
│    ↓                                                    │
│ 7. Bootloader carrega firmware de app1                 │
│    ↓                                                    │
│ 8. Novo firmware em execução! ✅                        │
│    ↓                                                    │
│ 9. Próxima atualização vai para app0 (ping-pong)       │
└─────────────────────────────────────────────────────────┘
```

---

## 📦 GERAR ARQUIVOS BINÁRIOS

### **1. Compilar Firmware PRO:**
```powershell
cd pro
platformio run
```
**Output:** `.pio\build\esp32dev\firmware.bin` (~1.35 MB)

### **2. Gerar SPIFFS (Interface Web):**
```powershell
cd pro
python compress_pro.py     # Comprimir HTML/CSS/JS
platformio run -t buildfs  # Gerar spiffs.bin
```
**Output:** `.pio\build\esp32dev\spiffs.bin` (~896 KB)

---

## ⚠️ AVISOS IMPORTANTES

### ✅ **FAÇA ANTES DA ATUALIZAÇÃO:**
- [ ] Backup das configurações (`/backup` endpoint)
- [ ] Verifique conexão WiFi estável
- [ ] Confirme que tem espaço suficiente (~1.5 MB)
- [ ] Teste o firmware localmente antes

### ❌ **NÃO FAÇA DURANTE A ATUALIZAÇÃO:**
- ❌ Desligar o dispositivo
- ❌ Desconectar da rede WiFi
- ❌ Fechar o navegador antes da confirmação
- ❌ Enviar múltiplos arquivos simultaneamente

### 🔒 **SEGURANÇA:**
- OTA requer autenticação (se ativada em `/sistema`)
- Arquivos são validados antes da instalação
- Rollback automático em caso de falha
- Partição factory preservada como backup

---

## 🐛 TROUBLESHOOTING

### **Problema: "Update failed"**
**Solução:**
- Verifique se o arquivo .bin é válido
- Confirme que o firmware cabe em 1.5 MB
- Tente novamente (pode ser conexão instável)

### **Problema: "Device not responding after update"**
**Solução:**
- Aguarde 30 segundos para reinício completo
- Verifique se o LED está piscando
- Acesse via serial monitor para logs
- Faça upload via USB se necessário

### **Problema: "Authentication failed"**
**Solução:**
- Desative autenticação temporariamente em `/sistema`
- Ou forneça credenciais corretas no cabeçalho HTTP

### **Problema: "Out of memory"**
**Solução:**
- O firmware está muito grande (>1.5 MB)
- Compile com optimizações: `-Os` ou `-flto`
- Remova funcionalidades não usadas

---

## 📊 COMPARAÇÃO: ANTES vs DEPOIS

| Característica | Antes (huge_app) | Depois (OTA) |
|----------------|------------------|--------------|
| **App Space**  | 3 MB (single)    | 2x 1.5 MB    |
| **SPIFFS**     | 1 MB             | 896 KB       |
| **OTA**        | ❌ Não           | ✅ Sim       |
| **Update**     | USB obrigatório  | WiFi remoto  |
| **Downtime**   | 5-10 min         | 30-60 seg    |

---

## 🎓 EXEMPLOS AVANÇADOS

### **Upload com autenticação:**
```powershell
$user = "admin"
$pass = "senha123"
$pair = "$($user):$($pass)"
$encodedCreds = [System.Convert]::ToBase64String([System.Text.Encoding]::ASCII.GetBytes($pair))
$headers = @{ Authorization = "Basic $encodedCreds" }

Invoke-RestMethod -Uri "http://192.168.1.86/update" `
    -Method Post `
    -InFile ".pio\build\esp32dev\firmware.bin" `
    -Headers $headers
```

### **Script de atualização batch:**
```powershell
# update_ota.ps1
$IP = "192.168.1.86"

Write-Host "Compilando firmware..." -ForegroundColor Yellow
cd pro
platformio run

Write-Host "Enviando firmware via OTA..." -ForegroundColor Yellow
curl -F "file=@.pio\build\esp32dev\firmware.bin" http://$IP/update

Write-Host "Aguardando reinício..." -ForegroundColor Yellow
Start-Sleep -Seconds 30

Write-Host "✅ Atualização concluída!" -ForegroundColor Green
```

---

## 📝 LOGS E DEBUGGING

**Monitorar OTA via Serial:**
```powershell
platformio device monitor --port COM11
```

**Logs esperados:**
```
[OTA] Update starting: firmware.bin
[OTA] Update complete: 1352145 bytes
[INFO] Rebooting...
```

---

## 🔗 REFERÊNCIAS

- **ESP32 OTA Docs:** https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/ota.html
- **Partition Tables:** https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/partition-tables.html
- **Arduino OTA:** https://arduino-esp8266.readthedocs.io/en/latest/ota_updates/readme.html

---

**Criado por:** GitHub Copilot  
**Data:** 02/05/2026  
**Versão:** 1.0  
**Projeto:** SolarDiverter PRO com suporte OTA
