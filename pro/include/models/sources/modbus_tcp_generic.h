#ifndef MODBUS_TCP_GENERIC_H
#define MODBUS_TCP_GENERIC_H

#include "models/energy_source.h"
#include <WiFi.h>
#include "logger.h"

// Generic Modbus TCP Source for ESP32
// Supports Grid Power, PV Power and Battery Power (optional)
// Battery convention: Positive = charging, Negative = discharging
// Use battery_invert=true for inverters with opposite convention
// Supports both Holding Registers (FC 0x03) and Input Registers (FC 0x04)

class ModbusTcpGenericSource : public EnergySource {
public:
    // Enhanced constructor with all options
    ModbusTcpGenericSource(const char* ip, uint16_t port, uint8_t slave_id,
                       uint16_t grid_reg, uint16_t pv_reg, float scale,
                       uint16_t soc_reg = 0, uint16_t battery_reg = 0, 
                       bool battery_invert = false, bool use_input_registers = false,
                       bool use_32bit = true, bool swap_words = false, bool soc_scale_10 = true,
                       uint8_t phase_count = 1,
                       uint16_t grid_reg_l2 = 0, uint16_t grid_reg_l3 = 0,
                       uint16_t load_reg = 0, uint16_t load_reg_l2 = 0, uint16_t load_reg_l3 = 0,
                       int8_t grid_fc = -1, int8_t pv_fc = -1, int8_t soc_fc = -1, int8_t batt_fc = -1,
                       bool grid_is_float32 = false, float soc_divisor = 0.0f,
                       bool use_solarman_v5 = false, uint32_t logger_sn = 0)
        : ip_(ip), port_(port), slave_(slave_id),
          grid_reg_(grid_reg), pv_reg_(pv_reg), soc_reg_(soc_reg), battery_reg_(battery_reg),
          scale_(scale), battery_invert_(battery_invert), use_input_registers_(use_input_registers),
          use_32bit_(use_32bit), swap_words_(swap_words), soc_scale_10_(soc_scale_10),
          phase_count_(phase_count),
          grid_reg_l2_(grid_reg_l2), grid_reg_l3_(grid_reg_l3),
          load_reg_(load_reg), load_reg_l2_(load_reg_l2), load_reg_l3_(load_reg_l3),
          grid_fc_(grid_fc), pv_fc_(pv_fc), soc_fc_(soc_fc), batt_fc_(batt_fc),
          grid_is_float32_(grid_is_float32), soc_divisor_(soc_divisor),
          use_solarman_v5_(use_solarman_v5), logger_sn_(logger_sn) {
        snprintf(name_buffer_, sizeof(name_buffer_), "Generic %s", ip);
    }

    void begin() override {
        const char* fc_name = use_input_registers_ ? "Input(0x04)" : "Holding(0x03)";
        const char* bits = use_32bit_ ? "32bit" : "16bit";
        LOGI("MODBUS", "Init Generic Modbus TCP: %s:%d Slave=%d GridReg=%d PVReg=%d SOCReg=%d BattReg=%d Scale=%.3f FC=%s Bits=%s Swap=%d V5=%d SN=%u",
             ip_.c_str(), port_, slave_, grid_reg_, pv_reg_, soc_reg_, battery_reg_, scale_, fc_name, bits, swap_words_,
             use_solarman_v5_, logger_sn_);
    }

    void loop() override {
        uint32_t poll_interval = (consecutive_failures_ >= 3) ? 15000 : 3000;
        if (millis() - last_poll_ < poll_interval) return;
        last_poll_ = millis();

        // Force reconnect before each poll if previous attempt failed
        // This is critical for devices that close the TCP connection after each
        // transaction (e.g. SMA Sunny Boy/Tripower, some Huawei models).
        // client_.connected() can return true even on a dead (half-open) TCP
        // connection, causing silent timeouts on the next write.
        if (consecutive_failures_ > 0 && client_.connected()) {
            LOGI("MODBUS", "Closing stale connection before retry (%d failures).", consecutive_failures_);
            client_.stop();
            delay(50);
        }

        // Try to connect if not connected
        if (!client_.connected()) {
            client_.setTimeout(2000);
            if (!client_.connect(ip_.c_str(), port_)) {
                static uint32_t last_warn = 0;
                if (millis() - last_warn > 10000) {
                    last_warn = millis();
                    LOGW("MODBUS", "Connection failed to %s:%d", ip_.c_str(), port_);
                }
                has_error_ = true;
                if (consecutive_failures_ < 255) consecutive_failures_++;
                return;
            }
            LOGI("MODBUS", "Connected to %s:%d", ip_.c_str(), port_);
            has_error_ = false;
        }

        bool read_ok = false;

        // GRID POWER
        float g = grid_is_float32_ ? readRegisterFloat32(grid_reg_, grid_fc_)
                                   : (use_32bit_ ? readRegisterSigned32(grid_reg_, grid_fc_)
                                                 : readRegisterSigned16(grid_reg_, grid_fc_));
        if (g != INVALID_VALUE) {
            grid_power_ = g * scale_;
            read_ok = true;
            LOGI("MODBUS", "Grid raw=%d scaled=%.1fW", (int)g, grid_power_);

            // GRID L2+L3 (3-phase only)
            if (phase_count_ >= 3) {
                if (grid_reg_l2_ > 0) {
                    float g2 = use_32bit_ ? readRegisterSigned32(grid_reg_l2_, grid_fc_) : readRegisterSigned16(grid_reg_l2_, grid_fc_);
                    if (g2 != INVALID_VALUE) grid_power_ += g2 * scale_;
                }
                if (grid_reg_l3_ > 0) {
                    float g3 = use_32bit_ ? readRegisterSigned32(grid_reg_l3_, grid_fc_) : readRegisterSigned16(grid_reg_l3_, grid_fc_);
                    if (g3 != INVALID_VALUE) grid_power_ += g3 * scale_;
                }
            }
        }

        // PV POWER (optional)
        if (pv_reg_ > 0) {
            float pv = use_32bit_ ? readRegisterSigned32(pv_reg_, pv_fc_) : readRegisterSigned16(pv_reg_, pv_fc_);
            if (pv != INVALID_VALUE) {
                pv_power_ = pv * scale_;
                read_ok = true;  // PV alone is sufficient (e.g. SMA Sunny Boy string — no grid meter)
                LOGI("MODBUS", "PV raw=%d scaled=%.1fW", (int)pv, pv_power_);
            }
        }

        // BATTERY SOC (optional) - always read as 16-bit unsigned
        if (soc_reg_ > 0) {
            float soc = readRegister16(soc_reg_, soc_fc_);
            if (soc != INVALID_VALUE) {
                // Divisor: soc_divisor_ explicito > soc_scale_10 (10x) > 1x
                float div = (soc_divisor_ > 0.0f) ? soc_divisor_ : (soc_scale_10_ ? 10.0f : 1.0f);
                battery_soc_ = soc / div;
                if (battery_soc_ > 100.0f) battery_soc_ = 100.0f;
                if (battery_soc_ < 0.0f) battery_soc_ = 0.0f;
                LOGI("MODBUS", "SOC raw=%.0f div=%.1f scaled=%.1f%%", soc, div, battery_soc_);
            }
        }

        // BATTERY POWER (optional)
        if (battery_reg_ > 0) {
            float batt = use_32bit_ ? readRegisterSigned32(battery_reg_, batt_fc_) : readRegisterSigned16(battery_reg_, batt_fc_);
            if (batt != INVALID_VALUE) {
                battery_power_ = batt * scale_;
                if (battery_invert_) battery_power_ = -battery_power_;
                LOGI("MODBUS", "Batt raw=%d scaled=%.1fW inv=%d", (int)batt, battery_power_, battery_invert_);
            }
        }

        // HOUSE/LOAD POWER (optional, e.g. Victron reg 817 = AC Consumption L1)
        if (load_reg_ > 0) {
            float h = readRegister16(load_reg_);  // uint16, always positive
            if (h != INVALID_VALUE) {
                house_power_ = h * scale_;
                if (phase_count_ >= 3) {
                    if (load_reg_l2_ > 0) {
                        float h2 = readRegister16(load_reg_l2_);
                        if (h2 != INVALID_VALUE) house_power_ += h2 * scale_;
                    }
                    if (load_reg_l3_ > 0) {
                        float h3 = readRegister16(load_reg_l3_);
                        if (h3 != INVALID_VALUE) house_power_ += h3 * scale_;
                    }
                }
                LOGI("MODBUS", "House power=%.1fW (%d phases)", house_power_, phase_count_);
            }
        }

        if (read_ok) {
            last_update_ = millis();
            has_error_ = false;
            consecutive_failures_ = 0;
        } else {
            if (consecutive_failures_ < 255) consecutive_failures_++;
            // Disconnect immediately on any read failure so the next poll
            // triggers a clean reconnect (essential for SMA and other devices
            // that close the TCP connection after each transaction).
            if (client_.connected()) {
                client_.stop();
            }
        }
    }

    // Interface implementations
    float getPvPower() const override { return pv_power_; }
    float getGridPower() const override { return grid_power_; }
    float getBatterySOC() const override { return battery_soc_; }
    float getBatteryPower() const override { return battery_power_; }
    float getMaxBatteryChargePowerW() const override { return 0.0f; }
    float getHousePower() const override { return house_power_; }

    EnergySourceCapabilities capabilities() const override {
        return {
            .has_export_power = true,
            .has_pv_power = true,
            .has_soc = true,
            .has_ess_power = true,
            .has_max_charge_power = false
        };
    }

    const char* getName() const override { return name_buffer_; }
    bool hasError() const override { return has_error_; }
    bool isOnline() override { return client_.connected() && !has_error_; }
    uint32_t getLastUpdateMs() const override { return last_update_; }

private:
    static constexpr float INVALID_VALUE = -999999.0f;

    String ip_;
    uint16_t port_;
    uint8_t slave_;
    uint16_t grid_reg_;
    uint16_t pv_reg_;
    uint16_t soc_reg_;
    uint16_t battery_reg_;
    float scale_;
    bool battery_invert_;
    bool use_input_registers_;  // If true, use FC 0x04 instead of FC 0x03
    bool use_32bit_;            // If true, read 32-bit (2 registers) for power values
    bool swap_words_;           // If true, swap high/low words for 32-bit
    bool soc_scale_10_;         // If true, SOC value is 0-1000 (divide by 10), else 0-100
    uint8_t phase_count_;       // 1=monofasico, 3=trifasico
    uint16_t grid_reg_l2_;      // L2 grid power register (0 if unused)
    uint16_t grid_reg_l3_;      // L3 grid power register (0 if unused)
    uint16_t load_reg_;          // House/load power register (e.g. Victron reg 817)
    uint16_t load_reg_l2_;      // L2 house power register (0 if unused)
    uint16_t load_reg_l3_;      // L3 house power register (0 if unused)
    // Per-register function code override: -1 = herda use_input_registers_, 0 = FC03 (holding), 1 = FC04 (input)
    int8_t grid_fc_ = -1;
    int8_t pv_fc_ = -1;
    int8_t soc_fc_ = -1;
    int8_t batt_fc_ = -1;
    bool grid_is_float32_ = false;  // Grid lido como IEEE-754 float32 (ex: Ai-Logger SDM630)
    float soc_divisor_ = 0.0f;      // Divisor SOC explicito (0 = herda soc_scale_10_)
    // Solarman V5 (logger WiFi Solarman, porta 8899 — NÃO fala Modbus TCP puro)
    bool use_solarman_v5_ = false;  // Encapsula os pedidos Modbus RTU em frames V5
    uint32_t logger_sn_ = 0;        // Nº de série do LOGGER Solarman (não do inversor)
    uint8_t v5_seq_ = 1;            // Nº de sequência V5 (1 byte, incrementa)
    uint32_t last_poll_ = 0;
    uint32_t last_update_ = 0;
    bool has_error_ = true;
    uint8_t consecutive_failures_ = 0;

    float grid_power_ = 0;
    float pv_power_ = 0;
    float battery_soc_ = 0;
    float battery_power_ = 0;
    float house_power_ = 0;

    char name_buffer_[64];

    WiFiClient client_;
    uint16_t transaction_id_ = 0;

    // Resolve o function code efectivo: override por registo (-1 = usa o global)
    uint8_t fcFor(int8_t fc_override) const {
        if (fc_override >= 0) return fc_override ? 0x04 : 0x03;
        return use_input_registers_ ? 0x04 : 0x03;
    }

    // ══════════════════════════════════════════════════════════════
    // Leitura genérica de registos — Modbus TCP (MBAP) ou Solarman V5
    // ══════════════════════════════════════════════════════════════

    // CRC16 Modbus RTU (polinómio 0xA001)
    static uint16_t modbusCrc16(const uint8_t* data, uint16_t len) {
        uint16_t crc = 0xFFFF;
        for (uint16_t i = 0; i < len; i++) {
            crc ^= data[i];
            for (uint8_t b = 0; b < 8; b++) {
                crc = (crc & 1) ? ((crc >> 1) ^ 0xA001) : (crc >> 1);
            }
        }
        return crc;
    }

    // Lê 'count' registos para 'out'; transporte escolhido por use_solarman_v5_
    bool readRegistersRaw(uint16_t reg_addr, uint8_t count, uint8_t fc, uint16_t* out) {
        if (!client_.connected()) return false;
        if (use_solarman_v5_) return readRegistersV5(reg_addr, count, fc, out);
        return readRegistersMBAP(reg_addr, count, fc, out);
    }

    // Modbus TCP clássico (MBAP) — maioria dos inversores/dongles
    bool readRegistersMBAP(uint16_t reg_addr, uint8_t count, uint8_t fc, uint16_t* out) {
        while (client_.available()) client_.read();

        uint8_t adu[12];
        transaction_id_++;

        adu[0] = (transaction_id_ >> 8) & 0xFF;
        adu[1] = transaction_id_ & 0xFF;
        adu[2] = 0; adu[3] = 0;
        adu[4] = 0; adu[5] = 6;
        adu[6] = slave_;
        adu[7] = fc;
        adu[8] = (reg_addr >> 8) & 0xFF;
        adu[9] = reg_addr & 0xFF;
        adu[10] = 0;
        adu[11] = count;

        client_.write(adu, 12);

        uint32_t start = millis();
        while (client_.available() < 9) {
            if (millis() - start > 2000) {
                LOGW("MODBUS", "Timeout reading reg %d (MBAP) — closing connection", reg_addr);
                client_.stop();
                return false;
            }
            delay(10);
        }

        uint8_t head[9];
        client_.read(head, 9);

        if (head[7] & 0x80) {
            uint8_t err_code = 0;
            if (client_.available()) err_code = client_.read();
            LOGW("MODBUS", "Error FC=0x%02X reg=%d err=0x%02X", head[7], reg_addr, err_code);
            client_.stop();
            return false;
        }

        uint8_t bytes = head[8];
        if (bytes != count * 2) {
            while (client_.available()) client_.read();
            client_.stop();
            return false;
        }

        for (uint8_t i = 0; i < count; i++) {
            uint8_t d[2];
            client_.read(d, 2);
            out[i] = (uint16_t)((d[0] << 8) | d[1]);
        }
        return true;
    }

    // Solarman V5 — protocolo proprietário do logger WiFi (porta 8899).
    // O logger NÃO responde a Modbus TCP puro: é preciso encapsular o frame
    // Modbus RTU num frame V5:
    //   A5 | len(2, LE) | ctrl(2, LE=0x4510) | seq(2) | sn logger(4, LE)
    //      | frametype(0x02) | sensortype(2) | 3×time(4) | RTU+CRC16
    //      | checksum(1) | 15
    // Resposta: ctrl=0x1510, RTU a partir do offset 25.
    // Referência: pysolarmanv5 (jmccrohan) — protocolo documentado em
    // docs/solarmanv5_protocol.rst do mesmo projecto.
    bool readRegistersV5(uint16_t reg_addr, uint8_t count, uint8_t fc, uint16_t* out) {
        // 1) Frame Modbus RTU: [slave][fc][addr(2)][qty(2)][crc16(2, low first)]
        uint8_t rtu[8];
        rtu[0] = slave_;
        rtu[1] = fc;
        rtu[2] = (reg_addr >> 8) & 0xFF;
        rtu[3] = reg_addr & 0xFF;
        rtu[4] = 0;
        rtu[5] = count & 0xFF;
        uint16_t crc = modbusCrc16(rtu, 6);
        rtu[6] = crc & 0xFF;
        rtu[7] = (crc >> 8) & 0xFF;

        // 2) Frame V5 (pedido): payload = frametype(1) + sensortype(2) + 3×time(4) + rtu(8)
        v5_seq_ = (v5_seq_ + 1) & 0xFF;
        uint8_t v5[36];
        v5[0] = 0xA5;
        v5[1] = 15 + 8;          // length (LE) = payload + rtu
        v5[2] = 0;
        v5[3] = 0x10;            // control 0x4510 (LE) = Modbus RTU request
        v5[4] = 0x45;
        v5[5] = v5_seq_;         // sequência (1 byte)
        v5[6] = 0;
        v5[7]  =  logger_sn_ & 0xFF;
        v5[8]  = (logger_sn_ >> 8)  & 0xFF;
        v5[9]  = (logger_sn_ >> 16) & 0xFF;
        v5[10] = (logger_sn_ >> 24) & 0xFF;
        v5[11] = 0x02;           // frame type: inverter
        for (uint8_t i = 12; i < 26; i++) v5[i] = 0x00;  // sensortype + 3×time
        memcpy(&v5[26], rtu, 8);
        uint8_t checksum = 0;
        for (uint8_t i = 1; i < 34; i++) checksum += v5[i];
        v5[34] = checksum;
        v5[35] = 0x15;

        client_.write(v5, 36);

        // 3) Ler resposta — ignorar keep-alives (0x4710) até chegar o 0x1510 do nosso seq
        uint32_t deadline = millis() + 3000;
        while (millis() < deadline) {
            while (client_.available() < 3) {
                if (millis() > deadline) {
                    LOGW("MODBUS", "V5 timeout reading reg %d — closing connection", reg_addr);
                    client_.stop();
                    return false;
                }
                delay(10);
            }
            uint8_t head[3];
            client_.read(head, 3);
            uint16_t plen = (uint16_t)(head[1] | (head[2] << 8));
            if (head[0] != 0xA5 || plen < 10 || plen > 250) continue;  // ruído — descartar

            // frame completo = start(1) + len(2) + ctrl(2) + seq(2) + sn(4) + plen + ck(1) + end(1)
            uint16_t frame_len = plen + 13;
            uint8_t frame[263];
            frame[0] = head[0]; frame[1] = head[1]; frame[2] = head[2];
            uint16_t got = 3;
            while (got < frame_len) {
                while (client_.available() == 0) {
                    if (millis() > deadline) {
                        LOGW("MODBUS", "V5 partial frame (reg %d) — closing connection", reg_addr);
                        client_.stop();
                        return false;
                    }
                    delay(5);
                }
                frame[got++] = client_.read();
            }

            // Validações V5
            if (frame[frame_len - 1] != 0x15) continue;
            uint8_t cks = 0;
            for (uint16_t i = 1; i < frame_len - 2; i++) cks += frame[i];
            if (cks != frame[frame_len - 2]) continue;

            uint16_t ctrl = (uint16_t)(frame[3] | (frame[4] << 8));
            if (ctrl != 0x1510) continue;   // keep-alive 0x4710 / logger 0x4210 — ignorar

            if (frame[5] != v5_seq_) continue;  // resposta antiga — ignorar
            if (logger_sn_ != 0) {
                uint32_t rsn = (uint32_t)frame[7] | ((uint32_t)frame[8] << 8) |
                               ((uint32_t)frame[9] << 16) | ((uint32_t)frame[10] << 24);
                if (rsn != logger_sn_) continue;
            }

            // Frame RTU: começa no offset 25, termina antes do checksum V5
            uint16_t rtu_len = frame_len - 2 - 25;
            if (rtu_len < 5) continue;
            uint8_t* r = &frame[25];
            if (r[0] != slave_) continue;
            if (r[1] & 0x80) {
                LOGW("MODBUS", "V5 RTU exception FC=0x%02X reg=%d code=0x%02X", r[1], reg_addr, r[2]);
                client_.stop();
                return false;
            }
            if (r[1] != fc || r[2] != count * 2) continue;

            // CRC RTU (alguns loggers enviam CRC duplicado — tolerar)
            uint16_t rlen = rtu_len;
            if (modbusCrc16(r, rlen - 2) != (uint16_t)(r[rlen - 2] | (r[rlen - 1] << 8))) {
                if (rlen >= 7 && modbusCrc16(r, rlen - 4) == (uint16_t)(r[rlen - 4] | (r[rlen - 3] << 8))) {
                    rlen -= 2;   // CRC duplicado — ignorar os 2 bytes extra
                } else {
                    continue;
                }
            }
            for (uint8_t i = 0; i < count; i++) {
                out[i] = (uint16_t)((r[3 + i * 2] << 8) | r[3 + i * 2 + 1]);
            }
            return true;
        }

        LOGW("MODBUS", "V5: no valid response for reg %d — closing connection", reg_addr);
        client_.stop();
        return false;
    }

    // ══════════════════════════════════════════════════════════════
    // Leituras tipadas (16u/16s/32s/float32) em cima de readRegistersRaw
    // ══════════════════════════════════════════════════════════════

    // 16-bit unsigned (SOC, load)
    float readRegister16(uint16_t reg_addr, int8_t fc_override = -1) {
        uint16_t raw;
        if (!readRegistersRaw(reg_addr, 1, fcFor(fc_override), &raw)) return INVALID_VALUE;
        // 0xFFFF = Modbus NaN for U16 (SMA, Fronius, SunSpec standard)
        if (raw == 0xFFFF) return INVALID_VALUE;
        return (float)raw;
    }

    // 16-bit signed (potências quando use_32bit=false)
    float readRegisterSigned16(uint16_t reg_addr, int8_t fc_override = -1) {
        uint16_t raw;
        if (!readRegistersRaw(reg_addr, 1, fcFor(fc_override), &raw)) return INVALID_VALUE;
        int16_t sraw = (int16_t)raw;
        // 0x8000 = Modbus NaN for S16 (SMA, SunSpec standard)
        if (sraw == (int16_t)0x8000) return INVALID_VALUE;
        return (float)sraw;
    }

    // 32-bit signed (potências quando use_32bit=true)
    float readRegisterSigned32(uint16_t reg_addr, int8_t fc_override = -1) {
        uint16_t w[2];
        if (!readRegistersRaw(reg_addr, 2, fcFor(fc_override), w)) return INVALID_VALUE;

        int32_t raw;
        if (swap_words_) {
            // Little Endian word order (Low word first)
            raw = (int32_t)(((uint32_t)w[1] << 16) | w[0]);
        } else {
            // Big Endian word order (High word first)
            raw = (int32_t)(((uint32_t)w[0] << 16) | w[1]);
        }

        // 0x80000000 = Modbus NaN for S32 (SMA, Fronius, SunSpec standard)
        if (raw == (int32_t)0x80000000) return INVALID_VALUE;
        return (float)raw;
    }

    // 32-bit IEEE-754 float, big-endian — ex: Ai-Logger SDM630 block
    float readRegisterFloat32(uint16_t reg_addr, int8_t fc_override = -1) {
        uint16_t w[2];
        if (!readRegistersRaw(reg_addr, 2, fcFor(fc_override), w)) return INVALID_VALUE;

        uint32_t bits = ((uint32_t)w[0] << 16) | w[1];  // Big-endian IEEE-754
        float val;
        memcpy(&val, &bits, 4);
        if (!isfinite(val)) return INVALID_VALUE;  // NaN/Inf = registo não implementado
        return val;
    }

};

#endif
