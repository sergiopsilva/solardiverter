#ifndef LITE_ACTIVATION_H
#define LITE_ACTIVATION_H

#include <Arduino.h>

/**
 * @file lite_activation.h
 * @brief Sistema de ativação LITE via Ed25519
 * 
 * Verifica assinatura Ed25519 do chip_id para desbloquear funcionalidades LITE.
 * A chave pública está embebida no firmware; a chave privada nunca sai do servidor.
 */

// Chave pública SPKI em Base64 (para auditoria/referência)
static const char* const PUBLIC_KEY_SPKI_B64 = "MCowBQYDK2VwAyEAXQQVHAttRt1D0MtHoYgsIEtU2KioubFxIA7smRrU7Ts=";

// Chave pública Ed25519 raw (32 bytes) — extraída do SPKI acima (offset 12)
static const uint8_t PUBLIC_KEY[32] = {
    0x5D, 0x04, 0x15, 0x1C, 0x0B, 0x6D, 0x46, 0xDD,
    0x43, 0xD0, 0xCB, 0x47, 0xA1, 0x88, 0x2C, 0x20,
    0x4B, 0x54, 0xD8, 0xA8, 0xA8, 0xB9, 0xB1, 0x71,
    0x20, 0x0E, 0xEC, 0x99, 0x1A, 0xD4, 0xED, 0x3B
};

// Estado global de ativação LITE
extern bool g_lite_enabled;

/**
 * Obtém o chip ID do ESP32 como string hex lowercase (12 chars)
 * @param out Buffer de pelo menos 13 bytes
 */
void get_chip_id_hex(char* out);

/**
 * Verifica uma activation key contra o chip_id deste dispositivo
 * @param activation_b64 Chave de ativação em Base64 (assinatura Ed25519)
 * @return true se a assinatura é válida para este chip
 */
bool verify_activation(const char* activation_b64);

/**
 * Carrega a activation key da NVS e valida automaticamente.
 * Define g_lite_enabled = true se válida.
 * @return true se LITE foi ativado com sucesso
 */
bool load_activation_from_nvs();

/**
 * Guarda a activation key na NVS.
 * @param activation_b64 Chave de ativação em Base64
 * @return true se guardado com sucesso
 */
bool save_activation_to_nvs(const char* activation_b64);

#endif // LITE_ACTIVATION_H
