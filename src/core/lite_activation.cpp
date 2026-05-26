#include "core/lite_activation.h"
#include "logger.h"
#include <nvs_flash.h>
#include <nvs.h>
#include <esp_mac.h>

// Ed25519 via libsodium (incluído no ESP-IDF)
#include <sodium.h>

#define TAG "ACTIV"

// NVS key para a activation key (max 15 chars)
// Namespace separado para não ser apagado pelo factory reset
#define NVS_ACTIVATION_NAMESPACE "solar_lic"
#define NVS_ACTIVATION_KEY "act_key"

// Estado global
bool g_lite_enabled = false;

// ─── Base64 decode (RFC 4648) ─────────────────────────────────────
// Implementação mínima para evitar dependência de mbedtls_base64
static const int8_t b64_table[256] = {
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
    52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-1,-1,-1,
    -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
    15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
    -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
    41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
};

static int base64_decode(const char* input, size_t in_len, uint8_t* output, size_t max_out, size_t* out_len) {
    // Strip padding
    while (in_len > 0 && input[in_len - 1] == '=') in_len--;

    size_t estimated = (in_len * 3) / 4;
    if (estimated > max_out) return -1;

    size_t j = 0;
    uint32_t accum = 0;
    int bits = 0;

    for (size_t i = 0; i < in_len; i++) {
        int8_t val = b64_table[(uint8_t)input[i]];
        if (val < 0) return -1;  // Invalid character

        accum = (accum << 6) | val;
        bits += 6;

        if (bits >= 8) {
            bits -= 8;
            output[j++] = (uint8_t)(accum >> bits);
        }
    }

    *out_len = j;
    return 0;
}

// ─── Chip ID ──────────────────────────────────────────────────────

void get_chip_id_hex(char* out) {
    uint64_t mac = ESP.getEfuseMac();
    // Formato: 12 chars hex lowercase (consistente com ativar.py)
    snprintf(out, 13, "%04x%08x",
             (uint16_t)(mac >> 32), (uint32_t)mac);
}

// ─── Verificação Ed25519 ──────────────────────────────────────────

bool verify_activation(const char* activation_b64) {
    if (!activation_b64 || strlen(activation_b64) < 10) {
        LOGE(TAG, "Activation key vazia ou muito curta");
        return false;
    }

    // 1. Decode Base64 → 64 bytes (assinatura Ed25519)
    uint8_t signature[64];
    size_t sig_len = 0;
    if (base64_decode(activation_b64, strlen(activation_b64), signature, sizeof(signature), &sig_len) != 0 || sig_len != 64) {
        LOGE(TAG, "Falha no decode Base64 (got %d bytes, esperado 64)", sig_len);
        return false;
    }

    // 2. Obter chip_id
    char chip_id[13];
    get_chip_id_hex(chip_id);

    // 3. Verificar assinatura contra "LITE:<chip_id>" ou "PRO:<chip_id>"
    //    A chave PRO também activa o LITE (caminho de upgrade).
    char msg_lite[18];  // "LITE:" + 12 chars + null
    char msg_pro[17];   // "PRO:"  + 12 chars + null
    snprintf(msg_lite, sizeof(msg_lite), "LITE:%s", chip_id);
    snprintf(msg_pro,  sizeof(msg_pro),  "PRO:%s",  chip_id);

    int result = crypto_sign_ed25519_verify_detached(
        signature,
        (const unsigned char*)msg_lite,
        strlen(msg_lite),
        PUBLIC_KEY
    );

    if (result != 0) {
        // Tentar chave PRO (upgrade)
        result = crypto_sign_ed25519_verify_detached(
            signature,
            (const unsigned char*)msg_pro,
            strlen(msg_pro),
            PUBLIC_KEY
        );
    }

    if (result == 0) {
        LOGI(TAG, "Ativacao LITE VALIDA para chip %s", chip_id);
        return true;
    } else {
        LOGW(TAG, "Ativacao INVALIDA para chip %s", chip_id);
        return false;
    }
}

// ─── NVS Load/Save ───────────────────────────────────────────────

bool load_activation_from_nvs() {
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_ACTIVATION_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        LOGI(TAG, "NVS open failed (primeiro boot?)");
        g_lite_enabled = false;
        return false;
    }

    // Ler activation key (Base64 string, max ~88 chars + null)
    char activation_b64[128] = {0};
    size_t len = sizeof(activation_b64);
    err = nvs_get_str(handle, NVS_ACTIVATION_KEY, activation_b64, &len);
    nvs_close(handle);

    if (err == ESP_ERR_NVS_NOT_FOUND || strlen(activation_b64) == 0) {
        LOGI(TAG, "Nenhuma activation key guardada");
        g_lite_enabled = false;
        return false;
    }

    if (err != ESP_OK) {
        LOGE(TAG, "Erro ao ler activation key: %s", esp_err_to_name(err));
        g_lite_enabled = false;
        return false;
    }

    // Validar a key guardada
    g_lite_enabled = verify_activation(activation_b64);

    char chip_id[13];
    get_chip_id_hex(chip_id);

    if (g_lite_enabled) {
        LOGI(TAG, "LITE ATIVADO no arranque (chip: %s)", chip_id);
    } else {
        LOGW(TAG, "Activation key invalida para este chip (%s) - removida", chip_id);
        // Limpar key inválida da NVS
        nvs_handle_t wh;
        if (nvs_open(NVS_ACTIVATION_NAMESPACE, NVS_READWRITE, &wh) == ESP_OK) {
            nvs_erase_key(wh, NVS_ACTIVATION_KEY);
            nvs_commit(wh);
            nvs_close(wh);
        }
    }

    return g_lite_enabled;
}

bool save_activation_to_nvs(const char* activation_b64) {
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_ACTIVATION_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        LOGE(TAG, "NVS open for write failed: %s", esp_err_to_name(err));
        return false;
    }

    err = nvs_set_str(handle, NVS_ACTIVATION_KEY, activation_b64);
    if (err != ESP_OK) {
        LOGE(TAG, "NVS set_str failed: %s", esp_err_to_name(err));
        nvs_close(handle);
        return false;
    }

    err = nvs_commit(handle);
    nvs_close(handle);

    if (err != ESP_OK) {
        LOGE(TAG, "NVS commit failed: %s", esp_err_to_name(err));
        return false;
    }

    LOGI(TAG, "Activation key guardada na NVS");
    return true;
}
