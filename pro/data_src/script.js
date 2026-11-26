// ============================================================
// CONSTANTS
// ============================================================
const MAX_FIRMWARE_SIZE_BYTES = 1572864;  // 1.5MB max for ESP32 OTA
const MAX_SPIFFS_SIZE_BYTES = 1572864;    // 1.5MB max for SPIFFS
const DEFAULT_MAX_PV_POWER = 4000;        // Default max PV power for gauges
const DEFAULT_MAX_GRID_POWER = 4000;      // Default max grid power for gauges
const DEFAULT_MAX_LOAD_POWER = 2000;      // Default max load power for gauges
const STATUS_UPDATE_INTERVAL_MS = 2000;   // Status polling interval (2s — less load on ESP32 single-threaded server)
const LOG_UPDATE_INTERVAL_MS = 5000;      // Log polling interval
let statusIntervalId = null;              // Track setInterval ID so OTA can pause polling

// ============================================================
// INTERNATIONALIZATION (i18n)
// ============================================================
let i18nData = null;
let currentLang = 'pt'; // Default language

function loadI18n() {
    fetch('/i18n.json?v=' + new Date().getTime())
        .then(res => res.json())
        .then(data => {
            i18nData = data;
            // Get saved language from config or localStorage
            const savedLang = localStorage.getItem('solardiverter_lang') || 'pt';
            setLanguage(savedLang);
        })
        .catch(err => console.error('Failed to load i18n:', err));
}

function setLanguage(lang) {
    if (!i18nData) return;
    if (!i18nData[lang]) lang = 'en'; // Fallback to English
    currentLang = lang;
    localStorage.setItem('solardiverter_lang', lang);
    
    // Update language selector if exists
    const langSelect = document.getElementById('language');
    if (langSelect) langSelect.value = lang;
    
    // Translate all elements with data-i18n attribute
    document.querySelectorAll('[data-i18n]').forEach(el => {
        const key = el.getAttribute('data-i18n');
        const text = t(key);
        if (!text) return;
        if (el.tagName === 'INPUT' && el.type === 'button') {
            el.value = text;
        } else {
            el.textContent = text;
        }
    });

    // Translate placeholders using data-i18n-placeholder
    document.querySelectorAll('[data-i18n-placeholder]').forEach(el => {
        const key = el.getAttribute('data-i18n-placeholder');
        const text = t(key);
        if (text && el.placeholder !== undefined) {
            el.placeholder = text;
        }
    });

    // Translate weekday short labels in schedule checkboxes
    updateScheduleWeekdayLabels();
    
    // Update HTML lang attribute
    document.documentElement.lang = lang === 'pt' ? 'pt-PT' : lang;
}

function updateScheduleWeekdayLabels() {
    const dayKeys = ['sun', 'mon', 'tue', 'wed', 'thu', 'fri', 'sat'];
    document.querySelectorAll('input[id^="sched_"][id*="_d"]').forEach(input => {
        const parts = input.id.split('_d');
        if (parts.length !== 2) return;
        const dayIdx = parseInt(parts[1], 10);
        if (Number.isNaN(dayIdx) || dayIdx < 0 || dayIdx > 6) return;

        const label = input.parentElement;
        if (!label) return;

        Array.from(label.childNodes).forEach(node => {
            if (node.nodeType === Node.TEXT_NODE) {
                label.removeChild(node);
            }
        });
        label.appendChild(document.createTextNode(t(dayKeys[dayIdx])));
    });
}

function t(key) {
    // Translation function - returns translated string or key if not found
    if (!i18nData || !i18nData[currentLang]) return key;
    return i18nData[currentLang][key] || i18nData['en'][key] || key;
}

function onLanguageChange(lang) {
    setLanguage(lang);
    // Also save to config
    saveConfig({ language: lang }, false, false);
    // Redraw charts with new language labels
    if (typeof fetchEnergyHistory === 'function') fetchEnergyHistory();
}

// Tab switching
function switchTab(tabName) {
    const tabs = document.querySelectorAll('.tab-content');
    tabs.forEach(tab => tab.classList.remove('active'));

    const buttons = document.querySelectorAll('.tab-button');
    buttons.forEach(btn => btn.classList.remove('active'));

    const targetTab = document.getElementById(tabName);
    if (targetTab) {
        targetTab.classList.add('active');
    }

    buttons.forEach(btn => {
        if (btn.getAttribute('onclick') && btn.getAttribute('onclick').includes(`'${tabName}'`)) {
            btn.classList.add('active');
        }
    });
}

// ============================================================
// INVERTER PROFILES - Hierarchical Dropdown System
// ============================================================
let inverterProfiles = null;
let currentSelectedModel = null;
let pendingProfileId = null;
let isRestoringFromConfig = false;  // Flag to prevent modbus_id override during restore
let lastModeChangeTime = 0; // Prevent UI flickering on mode change
// Últimos valores sincronizados dos sliders do Boost — só sincronizar em mudança real
// (senão o polling de /status pisa os valores que o utilizador arrastou)
let lastSyncedBoostDuration = null;
let lastSyncedBoostDuty = null;
const AUTH_REQUIRED_TYPES = ['freeds_http', 'solax_http', 'sma_webconnect_http', 'goodwe_sems'];

function loadInverterProfiles() {
    // Cache bust to ensure we get the latest profiles
    fetch('/inverter_profiles.json?v=' + new Date().getTime())
        .then(res => {
            if (!res.ok) throw new Error('Failed to load profiles');
            return res.json();
        })
        .then(data => {
            inverterProfiles = data;
            populateBrandDropdown();
            populatePvBrandDropdown(1);
            populatePvBrandDropdown(2);
            if (pendingProfileId) {
                restoreInverterSelection(pendingProfileId);
                pendingProfileId = null;
            }
            // Restore pending PV selections if any
            if (window._pendingPvProfile) {
                if (window._pendingPvProfile[1]) restorePvInverterSelection(1, window._pendingPvProfile[1]);
                if (window._pendingPvProfile[2]) restorePvInverterSelection(2, window._pendingPvProfile[2]);
                window._pendingPvProfile = null;
            }
        })
        .catch(err => {
            console.error('Error loading inverter profiles:', err);
            const brandSelect = document.getElementById('inverter_brand');
            if (brandSelect) {
                brandSelect.innerHTML = '<option value="">' + t('profiles_load_error') + '</option>';
            }
        });
}

function populateBrandDropdown() {
    const brandSelect = document.getElementById('inverter_brand');
    if (!brandSelect || !inverterProfiles) return;

    brandSelect.innerHTML = '<option value="">' + t('select_brand_option') + '</option>';
    
    inverterProfiles.brands.forEach(brand => {
        const opt = document.createElement('option');
        opt.value = brand.id;
        opt.textContent = `${brand.icon} ${brand.name}`;
        brandSelect.appendChild(opt);
    });
}

function onBrandChange() {
    const brandSelect = document.getElementById('inverter_brand');
    const modelSelect = document.getElementById('inverter_model');
    const brandId = brandSelect.value;

    // Reset model dropdown
    modelSelect.innerHTML = '<option value="">' + t('select_model_option') + '</option>';
    currentSelectedModel = null;
    updateModelBadges(null);
    
    if (!brandId || !inverterProfiles) {
        applyFieldVisibility(null);
        return;
    }

    const brand = inverterProfiles.brands.find(b => b.id === brandId);
    if (!brand) return;

    brand.models.forEach(model => {
        const opt = document.createElement('option');
        opt.value = model.id;
        // Add status indicator to name
        let label = model.name;
        if (!model.tested) label = `⚠️ ${label}`;
        if (model.supports_battery) label = `🔋 ${label}`;
        opt.textContent = label;
        modelSelect.appendChild(opt);
    });
}

function onModelChange(isRestoring = false) {
    const brandSelect = document.getElementById('inverter_brand');
    const modelSelect = document.getElementById('inverter_model');
    const brandId = brandSelect.value;
    const modelId = modelSelect.value;

    if (!brandId || !modelId || !inverterProfiles) {
        currentSelectedModel = null;
        updateModelBadges(null);
        applyFieldVisibility(null);
        return;
    }

    const brand = inverterProfiles.brands.find(b => b.id === brandId);
    if (!brand) return;

    const model = brand.models.find(m => m.id === modelId);
    if (!model) return;

    currentSelectedModel = model;
    
    // Update hidden fields
    document.getElementById('source_type').value = model.type;
    document.getElementById('source_profile_id').value = model.id;

    // Apply presets
    applyModelPresets(model, brand, isRestoring);
    
    // Update badges
    updateModelBadges(model);
    
    // Update hint
    const hint = document.getElementById('source-hint');
    if (hint) {
        hint.textContent = model.hint || '';
        hint.style.display = model.hint ? 'block' : 'none';
    }
}

function updateModelBadges(model) {
    const badgeContainer = document.getElementById('model-status-badge');
    const testedBadge = document.getElementById('badge-tested');
    const testingBadge = document.getElementById('badge-testing');
    const batteryBadge = document.getElementById('badge-battery');

    // Guard: badge UI may not exist on all pages/builds
    if (!badgeContainer) return;

    if (!model) {
        badgeContainer.style.display = 'none';
        return;
    }

    badgeContainer.style.display = 'block';
    
    if (testedBadge && testingBadge) {
        if (model.tested) {
            testedBadge.style.display = 'inline-block';
            testingBadge.style.display = 'none';
        } else {
            testedBadge.style.display = 'none';
            testingBadge.style.display = 'inline-block';
        }
    }
    
    if (batteryBadge) batteryBadge.style.display = model.supports_battery ? 'inline-block' : 'none';
}

function applyModelPresets(model, brand, isRestoring = false) {
    // Store current model for phase register access during save
    window._currentPhaseModel = model;
    const portGroup = document.getElementById('group-source-port');
    const idGroup = document.getElementById('group-source-id');
    const advGroup = document.getElementById('group-modbus-advanced');
    const portInput = document.getElementById('source_port');
    const gridReg = document.getElementById('grid_reg');
    const pvReg = document.getElementById('pv_reg');
    const socReg = document.getElementById('soc_reg');
    const scale = document.getElementById('scale_factor');
    const authGroup = document.getElementById('group-source-auth');
    const usernameInput = document.getElementById('source_username');
    const passwordInput = document.getElementById('source_password');

    // Default: show all, hide advanced
    portGroup.style.display = 'block';
    idGroup.style.display = 'block';
    advGroup.style.display = 'none';
    if (authGroup) authGroup.style.display = 'none';
    const ipGroupReset = document.getElementById('source_ip')?.closest('.form-group');
    if (ipGroupReset) ipGroupReset.style.display = 'block';

    // Protocol-based visibility
    const protocol = (model && model.protocol) ? model.protocol : brand.protocol;
    if (protocol === 'http' || protocol === 'sse' || protocol === 'none') {
        portGroup.style.display = 'none';
        idGroup.style.display = 'none';
    }
    // Hide IP field for "none" type (no hardware needed)
    if (model && model.type === 'none') {
        const ipGroup = document.getElementById('source_ip')?.closest('.form-group');
        if (ipGroup) ipGroup.style.display = 'none';
    }

    // Profile may force port visibility (ex: SMA WebConnect com porta 9080/80 configurável)
    if (model && model.show_port) {
        portGroup.style.display = 'block';
    }

    // Apply port preset
    if (model.port) {
        portInput.value = model.port;
    }
    
    // Apply default Modbus ID preset ONLY on manual model selection (not when restoring saved config)
    const modbusIdInput = document.getElementById('modbus_id');
    if (modbusIdInput && model.default_modbus_id && !isRestoring && !isRestoringFromConfig) {
        modbusIdInput.value = model.default_modbus_id;
    }

    // Apply register presets
    if (model.registers) {
        if (model.registers.grid_power) gridReg.value = model.registers.grid_power;
        if (model.registers.pv_power) pvReg.value = model.registers.pv_power;
        if (model.registers.battery_soc) socReg.value = model.registers.battery_soc;
    }

    // Show advanced fields for custom/generic or modbus_generic types
    if (model.custom_fields || model.type === 'modbus_generic') {
        advGroup.style.display = 'block';
    }

    // Set SOC scale 10 preset from model (only on new selection, not restore)
    if (model.soc_scale_10 !== undefined && !isRestoring && !isRestoringFromConfig) {
        const socScale10El = document.getElementById('soc_scale_10');
        if (socScale10El) socScale10El.checked = model.soc_scale_10;
    }

    // Apply 32-bit registers setting from profile (only on new selection)
    if (model.use_32bit_registers !== undefined && !isRestoring && !isRestoringFromConfig) {
        const use32bitEl = document.getElementById('use_32bit_registers');
        if (use32bitEl) use32bitEl.checked = model.use_32bit_registers;
    }

    // Apply scale factor from profile (only on new selection)
    if (model.scale_factor !== undefined && !isRestoring && !isRestoringFromConfig) {
        const scaleEl = document.getElementById('scale_factor');
        if (scaleEl) scaleEl.value = model.scale_factor;
    }

    // Apply battery_power register from profile
    if (model.registers && model.registers.battery_power && !isRestoring && !isRestoringFromConfig) {
        const battPwrEl = document.getElementById('batt_power_reg');
        if (battPwrEl) battPwrEl.value = model.registers.battery_power;
    }

    // Apply load_power register from profile (e.g. Victron reg 817)
    if (model.registers && model.registers.load_power && !isRestoring && !isRestoringFromConfig) {
        const loadRegEl = document.getElementById('load_reg');
        if (loadRegEl) loadRegEl.value = model.registers.load_power;
    }

    // Phase count selector visibility (for multi-phase profiles like Victron)
    const phaseCountGroup = document.getElementById('group-phase-count');
    if (phaseCountGroup) {
        const supportsPhases = model && model.phases_supported && model.phases_supported.length > 1;
        phaseCountGroup.style.display = supportsPhases ? 'block' : 'none';
        if (!supportsPhases) {
            const pcSel = document.getElementById('phase_count');
            if (pcSel) pcSel.value = '1';
        }
    }

    // Scale factor default
    if (scale && !scale.value) {
        scale.value = 1.0;
    }

    if (authGroup) {
        const requiresAuth = model && (model.requires_auth || AUTH_REQUIRED_TYPES.includes(model.type));
        if (requiresAuth) {
            authGroup.style.display = 'block';
            if (usernameInput && !usernameInput.value) {
                usernameInput.value = (model && model.default_username) ? model.default_username : 'admin';
            }
            if (passwordInput && model && model.default_password && !passwordInput.value) {
                passwordInput.value = model.default_password;
            }
        } else {
            authGroup.style.display = 'none';
        }
    }
    
    // Shelly 3EM Phase Configuration visibility
    const shelly3emPhaseGroup = document.getElementById('group-shelly-3em-phase');
    if (shelly3emPhaseGroup) {
        const isShelly3EM = model && model.type === 'shelly_3em';
        shelly3emPhaseGroup.style.display = isShelly3EM ? 'block' : 'none';
    }
    
    // Shelly Pro 3EM Phase Configuration visibility
    const shellyPro3emPhaseGroup = document.getElementById('group-shelly-pro-3em-phase');
    if (shellyPro3emPhaseGroup) {
        const isShellyPro3EM = model && (model.type === 'shelly_pro_http' || model.type === 'shelly_pro_3em');
        shellyPro3emPhaseGroup.style.display = isShellyPro3EM ? 'block' : 'none';
    }
    
    // Sigenergy hint visibility
    const sigenergyHint = document.getElementById('sigenergy-id-hint');
    if (sigenergyHint) {
        const isSigenergy = model && (model.type === 'sigenergy_tcp' || model.type === 'sigenergy');
        sigenergyHint.style.display = isSigenergy ? 'block' : 'none';
    }

    // MQTT Source visibility (mqtt_source type)
    const mqttGroup = document.getElementById('group-source-mqtt');
    if (mqttGroup) {
        const isMqttSource = model && model.type === 'mqtt_source';
        mqttGroup.style.display = isMqttSource ? 'block' : 'none';
        if (isMqttSource) {
            // Hide irrelevant network fields for MQTT source
            const ipGroup = document.getElementById('source_ip')?.closest('.form-group');
            if (ipGroup) ipGroup.style.display = 'none';
            portGroup.style.display = 'none';
            idGroup.style.display = 'none';
        }
    }

    // GoodWe SEMS Cloud visibility (goodwe_sems type): usa ID da central em vez de IP
    const semsGroup = document.getElementById('group-sems-plant');
    if (semsGroup) {
        const isSems = model && model.type === 'goodwe_sems';
        semsGroup.style.display = isSems ? 'block' : 'none';
        if (isSems) {
            // Esconder campos irrelevantes para a nuvem
            const ipGroup = document.getElementById('source_ip')?.closest('.form-group');
            if (ipGroup) ipGroup.style.display = 'none';
            portGroup.style.display = 'none';
            idGroup.style.display = 'none';
        }
    }

    // Solarman V5 (loggers Solarman/LSW-3, porta 8899 — Deye/Sunsynk, Sofar)
    const solarmanGroup = document.getElementById('group-solarman-v5');
    if (solarmanGroup) {
        const isSolarman = model && model.transport === 'solarman_v5';
        solarmanGroup.style.display = isSolarman ? 'block' : 'none';
        const useV5El = document.getElementById('use_solarman_v5');
        if (isSolarman && useV5El && !isRestoring && !isRestoringFromConfig) {
            useV5El.checked = true;
        }
    }
}

function applyFieldVisibility(model) {
    const portGroup = document.getElementById('group-source-port');
    const idGroup = document.getElementById('group-source-id');
    const advGroup = document.getElementById('group-modbus-advanced');
    const hint = document.getElementById('source-hint');
    const authGroup = document.getElementById('group-source-auth');

    // Default state when no model selected
    portGroup.style.display = 'block';
    idGroup.style.display = 'block';
    advGroup.style.display = 'none';
    if (authGroup) authGroup.style.display = 'none';
    const solarmanGroup = document.getElementById('group-solarman-v5');
    if (solarmanGroup) solarmanGroup.style.display = 'none';
    hint.textContent = t('select_brand_model_hint');
}

// Legacy function - kept for compatibility but now uses new system
function selectIntegration(type, element) {
    document.getElementById('source_type').value = type;
    // The new dropdown system handles everything else
}

// Legacy function - no longer used but kept for safety
function showModelSelector(type) {
    // Deprecated - now handled by hierarchical dropdowns
}

function applySourcePreset() {
    // This function is now mostly handled by applyModelPresets
    // Kept for backwards compatibility with form submissions
    const type = document.getElementById('source_type').value;
    if (!type || type === 'simulated') {
        document.getElementById('group-source-port').style.display = 'none';
        document.getElementById('group-source-id').style.display = 'none';
    }
}

function toggleStaticIP() {
    const dhcpCheckbox = document.getElementById('wifi-dhcp');
    const staticFields = document.getElementById('static-ip-fields');
    if (dhcpCheckbox && staticFields) {
        staticFields.style.display = dhcpCheckbox.checked ? 'none' : 'block';
        
        // Se desligou o DHCP, preencher com os valores atuais se os campos estiverem vazios
        if (!dhcpCheckbox.checked && window.currentNetwork) {
            const ipField = document.getElementById('wifi-static-ip');
            if (ipField && !ipField.value) {
                ipField.value = window.currentNetwork.ip || '';
                document.getElementById('wifi-gateway').value = window.currentNetwork.gateway || '';
                document.getElementById('wifi-subnet').value = window.currentNetwork.subnet || '';
                document.getElementById('wifi-dns1').value = window.currentNetwork.dns1 || '';
                document.getElementById('wifi-dns2').value = window.currentNetwork.dns2 || '';
            }
        }
    }
}

function updateStatus() {
    fetch('/status')
        .then(response => {
            if (!response.ok) throw new Error(`HTTP ${response.status}`);
            return response.json();
        })
        .then(data => {
            // Guardar dados de rede atuais para uso no tab de rede
            if (data.ip) {
                window.currentNetwork = {
                    ip: data.ip,
                    gateway: data.gateway,
                    subnet: data.subnet,
                    dns1: data.dns1,
                    dns2: data.dns2
                };
            }


            const wifiElement = document.getElementById('wifi-status');
            if (wifiElement) {
                wifiElement.textContent = data.wifi_connected ? t('connected') : t('offline');
                wifiElement.className = 'value ' + (data.wifi_connected ? 'online' : 'offline');
            }

            // Device IP (shown under WiFi status when connected)
            const ipElement = document.getElementById('device-ip');
            if (ipElement) {
                ipElement.textContent = (data.wifi_connected && data.ip) ? data.ip : '';
            }

            // Atualizar estado do MQTT na UI
            const mqttElement = document.getElementById('mqtt-status');
            if (mqttElement) {
                mqttElement.textContent = data.mqtt_connected ? t('connected') : t('disconnected');
                mqttElement.className = 'value ' + (data.mqtt_connected ? 'online' : 'offline');
            }

            // Data Source (Inverter/Meter)
            const sourceElement = document.getElementById('source-type');
            if (sourceElement && data.source_type) {
                // Formatar nome da fonte para exibição
                let sourceName = data.source_type;
                const sourceNames = {
                    'none': 'Sem fonte de dados configurada',
                    'shelly_em': 'Shelly EM',
                    'shelly_3em': 'Shelly 3EM',
                    'shelly_pro_em': 'Shelly Pro EM',
                    'goodwe_et': 'GoodWe ET',
                    'goodwe_es': 'GoodWe ES/EM',
                    'goodwe_dns': 'GoodWe DNS',
                    'growatt_tcp': 'Growatt TCP',
                    'foxess_tcp': 'FoxESS TCP',
                    'solax_rtu': 'Solax RTU',
                    'solax_tcp': 'Solax TCP',
                    'fronius_http': 'Fronius HTTP',
                    'huawei_tcp': 'Huawei TCP',
                    'sma_tcp': 'SMA TCP',
                    'solaredge_tcp': 'SolarEdge TCP',
                    'victron_tcp': 'Victron TCP',
                    'sungrow_tcp': 'Sungrow TCP',
                    'deye_tcp': 'Deye/Sunsynk TCP',
                    'sofar_tcp': 'Sofar TCP',
                    'modbus_tcp_generic': 'Generic Modbus TCP',
                    'modbus_generic': 'Modbus TCP',
                    'freeds_http': 'FreeDS HTTP',
                    'solax_http': 'Solax HTTP',
                    'easyhan_http': 'EasyHAN',
                    'onofre_sse': 'Onofre SSE',
                    'simulated': 'Simulated'
                };
                // Prefer profile name from catalog (e.g. "Victron Cerbo GX") over raw type string
                let profileModelName = null;
                if (data.profile_id && inverterProfiles && inverterProfiles.brands) {
                    for (const brand of inverterProfiles.brands) {
                        if (brand.models) {
                            const model = brand.models.find(m => m.id === data.profile_id);
                            if (model) {
                                profileModelName = brand.name + ' — ' + model.name;
                                break;
                            }
                        }
                    }
                }
                sourceName = profileModelName || sourceNames[data.source_type] || data.source_type;
                if (data.source_type !== 'none' && data.source_ip && data.source_ip !== '') {
                    sourceName += ' (' + data.source_ip + ')';
                }
                sourceElement.textContent = sourceName;

                // Leituras de potência da fonte principal (ex.: Shelly EM com 2
                // pinças: pinça 1 = rede, pinça 2 = PV) — "Rede: X W · PV: Y W"
                const readingsEl = document.getElementById('source-readings');
                if (readingsEl) {
                    if (data.source_type && data.source_type !== 'none') {
                        let rl = t('data_source_grid') + ': ' + Math.round(data.source_grid_w || 0) + ' W';
                        if ((data.source_pv_w || 0) > 0) {
                            rl += ' · ' + t('data_source_pv') + ': ' + Math.round(data.source_pv_w) + ' W';
                        }
                        readingsEl.textContent = rl;
                    } else {
                        readingsEl.textContent = '';
                    }
                }

                // Show red (offline) if data timeout or source error
                if (data.source_type === 'none') {
                    sourceElement.className = 'value';
                } else if (data.data_timeout === true) {
                    sourceElement.className = 'value offline';
                    sourceElement.textContent = sourceName + ' - TIMEOUT';
                } else if (data.source_error === true) {
                    sourceElement.className = 'value offline';
                    sourceElement.textContent = sourceName + ' - ERRO';
                } else {
                    sourceElement.className = 'value online';
                }
            }

            // Secondary PV sources status (PRO)
            const pv1Row = document.getElementById('status-pv1-row');
            const pv1El = document.getElementById('status-pv1');
            if (pv1Row && pv1El) {
                if (data.source_pv1_enabled && data.source_pv1_status) {
                    pv1Row.style.display = '';
                    const s = data.source_pv1_status;
                    let label = (s.ip && s.ip !== '') ? s.ip : (s.type || '--');
                    let pw = Math.round(s.power_w || 0) + ' W';
                    pv1El.textContent = `${pw} (${label})`;
                    if (s.error) { pv1El.className = 'value offline'; pv1El.textContent += ' ⚠️'; }
                    else if (!s.fresh) { pv1El.className = 'value offline'; pv1El.textContent += ' ⏱'; }
                    else { pv1El.className = 'value online'; }
                } else {
                    pv1Row.style.display = 'none';
                }
            }
            const pv2Row = document.getElementById('status-pv2-row');
            const pv2El = document.getElementById('status-pv2');
            if (pv2Row && pv2El) {
                if (data.source_pv2_enabled && data.source_pv2_status) {
                    pv2Row.style.display = '';
                    const s = data.source_pv2_status;
                    let label = (s.ip && s.ip !== '') ? s.ip : (s.type || '--');
                    let pw = Math.round(s.power_w || 0) + ' W';
                    pv2El.textContent = `${pw} (${label})`;
                    if (s.error) { pv2El.className = 'value offline'; pv2El.textContent += ' ⚠️'; }
                    else if (!s.fresh) { pv2El.className = 'value offline'; pv2El.textContent += ' ⏱'; }
                    else { pv2El.className = 'value online'; }
                } else {
                    pv2Row.style.display = 'none';
                }
            }

            // Update AC battery status widget
            updateBatteryAcStatus(data);

            // Update Load Meter status widget
            updateLoadMeterStatus(data);

            const uptimeElement = document.getElementById('uptime');
            if (uptimeElement) {
                const uptime_ms = data.uptime_ms || 0;
                const hours = Math.floor(uptime_ms / 3600000);
                const minutes = Math.floor((uptime_ms % 3600000) / 60000);
                uptimeElement.textContent = hours + 'h ' + minutes + 'm';
            }

            if (document.getElementById('solar-power')) {
                document.getElementById('solar-power').textContent = Math.round(data.solar_power || 0) + ' W';
            }

            if (document.getElementById('battery-soc')) {
                const soc = data.battery_soc !== undefined ? Math.round(data.battery_soc) : 0;
                document.getElementById('battery-soc').textContent = soc + ' %';
            }

            if (document.getElementById('grid-power')) {
                const gridPower = Math.round(data.grid_power || 0);
                document.getElementById('grid-power').textContent = Math.abs(gridPower) + ' W';
                if (document.getElementById('grid-direction')) {
                    document.getElementById('grid-direction').textContent = gridPower > 0 ? '→ Import' : gridPower < 0 ? '← Export' : '—';
                }
            }

            if (document.getElementById('load-pwm')) {
                const loadPercent = Math.round(((data.pwm_duty || 0) * 100) / 255);
                document.getElementById('load-pwm').textContent = loadPercent + ' %';
                if (document.getElementById('pwm-bar')) {
                    document.getElementById('pwm-bar').style.width = loadPercent + '%';
                }
            }
            
            if (document.getElementById('excess-power')) {
                document.getElementById('excess-power').textContent = Math.round(data.excess_power || 0) + ' W';
            }
            
            if (document.getElementById('load-power-est')) {
                document.getElementById('load-power-est').textContent = Math.round(data.load_power || 0) + ' W';
            }
            
            // Potências por Fase (sistemas trifásicos)
            const phaseSection = document.getElementById('phase-power-section');
            if (phaseSection) {
                if (data.has_phase_data) {
                    phaseSection.style.display = 'block';
                    
                    const p1 = Math.round(data.phase1_power || 0);
                    const p2 = Math.round(data.phase2_power || 0);
                    const p3 = Math.round(data.phase3_power || 0);
                    const pTotal = p1 + p2 + p3;
                    const margin = data.phase_margin !== undefined ? Math.round(data.phase_margin) : null;
                    const marginDisplay = (margin === null || margin >= 99990) ? 'N/A' : margin + ' W';
                    
                    document.getElementById('phase1-power').textContent = p1 + ' W';
                    document.getElementById('phase2-power').textContent = p2 + ' W';
                    document.getElementById('phase3-power').textContent = p3 + ' W';
                    const totalEl = document.getElementById('phase-total');
                    if (totalEl) {
                        totalEl.textContent = pTotal + ' W';
                        totalEl.style.color = pTotal > 10 ? 'var(--danger)' : pTotal < -10 ? 'var(--ok)' : 'var(--text-muted)';
                    }
                    document.getElementById('phase-margin').textContent = marginDisplay;
                    
                    // Colorir fases conforme importação/exportação
                    document.getElementById('phase1-power').style.color = p1 > 10 ? 'var(--danger)' : p1 < -10 ? 'var(--ok)' : 'var(--text-muted)';
                    document.getElementById('phase2-power').style.color = p2 > 10 ? 'var(--danger)' : p2 < -10 ? 'var(--ok)' : 'var(--text-muted)';
                    document.getElementById('phase3-power').style.color = p3 > 10 ? 'var(--danger)' : p3 < -10 ? 'var(--ok)' : 'var(--text-muted)';
                    
                    // Calcular desequilíbrio de fases (%) — usar média com sinal para evitar mistura abs/signed
                    const avg = (p1 + p2 + p3) / 3;
                    const avgAbs = Math.abs(avg);
                    const maxDev = Math.max(Math.abs(p1 - avg), Math.abs(p2 - avg), Math.abs(p3 - avg));
                    const imbalance = avgAbs > 50 ? Math.min(100, Math.round((maxDev / avgAbs) * 100)) : 0;
                    
                    document.getElementById('phase-imbalance-pct').textContent = imbalance + '%';
                    document.getElementById('phase-imbalance-bar').style.width = imbalance + '%';
                } else {
                    phaseSection.style.display = 'none';
                }
            }

            // Temps (with error indication)
            if (document.getElementById('temp-water-val') && data.water_sensor_configured) {
                const waterEl = document.getElementById('temp-water-val');
                if (data.water_sensor_error) {
                    waterEl.textContent = 'ERR!';
                    waterEl.classList.add('sensor-error');
                } else {
                    waterEl.textContent = data.temp_water.toFixed(1) + ' °C';
                    waterEl.classList.remove('sensor-error');
                }
            }
            if (document.getElementById('temp-triac-val') && data.temp_triac !== undefined) {
                const triacEl = document.getElementById('temp-triac-val');
                if (data.triac_sensor_error) {
                    triacEl.textContent = 'ERR!';
                    triacEl.classList.add('sensor-error');
                } else {
                    triacEl.textContent = data.temp_triac.toFixed(1) + ' °C';
                    triacEl.classList.remove('sensor-error');
                }
            }
            if (document.getElementById('temp-env-val') && data.temp_env !== undefined) {
                const envEl = document.getElementById('temp-env-val');
                if (data.env_sensor_error) {
                    envEl.textContent = 'ERR!';
                    envEl.classList.add('sensor-error');
                } else {
                    envEl.textContent = data.temp_env.toFixed(1) + ' °C';
                    envEl.classList.remove('sensor-error');
                }
            }
            
            // Extra sensor (show only if configured)
            const extraItem = document.getElementById('extra-sensor-item');
            const extraVal = document.getElementById('temp-extra-val');
            const extraLabel = document.getElementById('temp-extra-label');
            if (extraItem && extraVal && data.temp_extra !== undefined && data.temp_extra !== 0) {
                extraItem.style.display = 'block';
                if (data.extra_sensor_error) {
                    extraVal.textContent = 'ERR!';
                    extraVal.classList.add('sensor-error');
                } else {
                    extraVal.textContent = data.temp_extra.toFixed(1) + ' °C';
                    extraVal.classList.remove('sensor-error');
                }
                if (extraLabel && data.extra_sensor_name) {
                    extraLabel.textContent = data.extra_sensor_name;
                }
            } else if (extraItem) {
                extraItem.style.display = 'none';
            }

            // Update per-channel status (v1.4.0)
            if (data.channels && Array.isArray(data.channels)) {
                const modeNames = ['OFF', 'AUTO', 'MAN', 'BOOST'];
                const modeColors = {0: '#6c757d', 1: '#17a2b8', 2: '#ffc107', 3: '#ff9800'};
                data.channels.forEach((ch, idx) => {
                    const chBox = document.getElementById(`channel-status-${idx}`);
                    if (!chBox) return;
                    
                    const dot = chBox.querySelector('.ch-status-dot');
                    const label = chBox.querySelector('.label');
                    const modeBadge = chBox.querySelector('.ch-mode-badge');
                    const dutyVal = chBox.querySelector('.ch-duty-val');
                    const powerVal = chBox.querySelector('.ch-power-val');
                    const dutyBar = chBox.querySelector('.ch-duty-bar');
                    const tempDisplay = chBox.querySelector('.ch-temp-display');
                    const tempValue = chBox.querySelector('.ch-temp-value');
                    
                    // Update label with channel name if available
                    if (label && ch.name) {
                        label.textContent = ch.name;
                    }
                    
                    // Status dot: green if enabled and duty > 0, red otherwise
                    const isActive = ch.enabled && ch.duty_pct > 0;
                    if (dot) {
                        dot.style.background = isActive ? '#28a745' : '#dc3545';
                    }
                    
                    // Mode badge
                    const modeName = modeNames[ch.mode] || 'OFF';
                    if (modeBadge) {
                        modeBadge.textContent = modeName;
                        modeBadge.style.background = modeColors[ch.mode] || '#6c757d';
                    }
                    
                    // Power and duty (power shown first, duty second)
                    if (powerVal) powerVal.textContent = ch.power_w + ' W';
                    if (dutyVal) dutyVal.textContent = ch.duty_pct + '%';
                    if (dutyBar) dutyBar.style.width = ch.duty_pct + '%';
                    
                    // Temperature display (if sensor configured)
                    if (tempDisplay && tempValue) {
                        if (ch.temp_sensor_role && ch.temp_sensor_role.length > 0 && ch.temp_value !== undefined) {
                            if (ch.temp_error) {
                                tempValue.textContent = 'ERR!';
                                tempValue.style.color = '#b71c1c';
                            } else {
                                const t = ch.temp_value;
                                tempValue.textContent = t.toFixed(1) + '°C';
                                // Color by temperature
                                let tempColor;
                                if (t >= 53) tempColor = '#b71c1c';        // DARK RED — hot (>=53°C)
                                else if (t >= 45) tempColor = '#e65100';    // DARK ORANGE — warm
                                else if (t >= 30) tempColor = '#ef6c00';    // MEDIUM ORANGE — moderate
                                else tempColor = '#0d47a1';                  // DARK BLUE — cool
                                tempValue.style.color = tempColor;
                            }
                            tempDisplay.style.display = '';
                        } else {
                            tempDisplay.style.display = 'none';
                        }
                    }
                    
                    // Highlight box if active
                    if (isActive) {
                        chBox.style.background = 'var(--bx-ok)';
                        chBox.style.borderLeft = '3px solid var(--ok)';
                    } else {
                        chBox.style.background = 'var(--bx-neutral)';
                        chBox.style.borderLeft = 'none';
                    }
                });
            }

            // Update channels in Energy Flow panel (new flow-style boxes)
            if (data.channels && Array.isArray(data.channels)) {
                const modeNames = ['OFF', 'AUTO', 'MAN', 'BOOST'];
                let activeChannelCount = 0;
                
                data.channels.forEach((ch, idx) => {
                    const chFlowBox = document.getElementById(`channel-flow-${idx}`);
                    if (!chFlowBox) return;
                    
                    const modeBadge = chFlowBox.querySelector('.channel-flow-mode');
                    const powerDiv = chFlowBox.querySelector('.channel-flow-power');
                    const dutyDiv = chFlowBox.querySelector('.channel-flow-duty');
                    const tempDiv = chFlowBox.querySelector('.channel-flow-temp');
                    const tempSpan = tempDiv ? tempDiv.querySelector('span') : null;
                    
                    // Active state - show if channel is enabled (even if power is 0)
                    const isActive = ch.enabled;
                    
                    // Show only if active, hide otherwise
                    if (isActive) {
                        chFlowBox.style.display = 'flex';
                        chFlowBox.classList.add('active');
                        activeChannelCount++;
                    } else {
                        chFlowBox.style.display = 'none';
                        chFlowBox.classList.remove('active');
                    }
                    
                    // Mode badge
                    const modeName = modeNames[ch.mode] || 'OFF';
                    if (modeBadge) {
                        modeBadge.textContent = modeName;
                    }
                    
                    // Power and duty
                    if (powerDiv) powerDiv.textContent = ch.power_w + ' W';
                    if (dutyDiv) dutyDiv.textContent = ch.duty_pct + '%';
                    
                    // Temperature display
                    if (tempDiv && tempSpan) {
                        let showTemp = false;
                        let tempValue = 0;
                        let hasError = false;
                        
                        // Canal 1 (idx=0) SEMPRE mostra temperatura da água
                        if (idx === 0) {
                            if (data.water_sensor_configured && !data.water_sensor_error) {
                                showTemp = true;
                                tempValue = data.temp_water;
                                hasError = false;
                            } else if (data.water_sensor_error) {
                                showTemp = true;
                                hasError = true;
                            }
                        } 
                        // Outros canais: mostram sensor configurado em temp_sensor_role
                        else {
                            if (ch.temp_sensor_role && ch.temp_sensor_role.length > 0 && ch.temp_value !== undefined) {
                                showTemp = true;
                                tempValue = ch.temp_value;
                                hasError = ch.temp_error || false;
                            }
                        }
                        
                        if (showTemp) {
                            if (hasError) {
                                tempSpan.textContent = 'ERR!';
                                tempSpan.style.color = '#b71c1c';
                            } else {
                                tempSpan.textContent = tempValue.toFixed(1) + '°C';
                                // Color by temperature
                                let tempColor;
                                if (tempValue >= 53) tempColor = '#b71c1c';        // DARK RED — hot (>=53°C)
                                else if (tempValue >= 45) tempColor = '#e65100';    // DARK ORANGE — warm
                                else if (tempValue >= 30) tempColor = '#ef6c00';    // MEDIUM ORANGE — moderate
                                else tempColor = '#0d47a1';                  // DARK BLUE — cool
                                tempSpan.style.color = tempColor;
                            }
                            tempDiv.classList.add('visible');
                        } else {
                            tempDiv.classList.remove('visible');
                        }
                    }
                });
                
                // Hide entire channels panel if no active channels
                const channelsPanel = document.querySelector('.channels-flow-panel');
                if (channelsPanel) {
                    if (activeChannelCount > 0) {
                        channelsPanel.style.display = 'flex';
                    } else {
                        channelsPanel.style.display = 'none';
                    }
                }
            }

            // Atualizar modo na UI status se disponível
            if (data.pwm_mode !== undefined) {
                const modeMap = { 0: t('mode_off'), 1: t('mode_auto'), 2: t('mode_manual') };
                const modeText = modeMap[data.pwm_mode] || t('mode_unknown');
                const modeEl = document.getElementById('mode');
                if (modeEl) modeEl.textContent = modeText;
                
                // Update mode buttons in Status section
                if (Date.now() - lastModeChangeTime > 5000) {
                    updateModeButtons(data.pwm_mode);
                    updateModeUI(data.pwm_mode);
                    // Check radio programmatically
                    const pwmModeRadios = document.getElementsByName('pwm_mode');
                    pwmModeRadios.forEach(radio => {
                        if (parseInt(radio.value) === data.pwm_mode) radio.checked = true;
                    });
                }
            }

            // System Time with Date and Weekday
            if (data.time) {
                const clockTime = document.getElementById('clock-time');
                const clockDate = document.getElementById('clock-date');
                const weekDays = ['Dom', 'Seg', 'Ter', 'Qua', 'Qui', 'Sex', 'Sáb'];
                
                if (clockTime) clockTime.textContent = data.time;
                if (clockDate && data.date) {
                    const dayName = data.weekday >= 0 && data.weekday <= 6 ? weekDays[data.weekday] : '';
                    clockDate.textContent = dayName + ' ' + data.date;
                }
            }

            // Schedule Active Alert
            const alertEl = document.getElementById('schedule-alert');
            if (alertEl) {
                if (data.schedule_active === true) {
                    alertEl.style.display = 'block';
                    window.isScheduleActive = true;
                } else {
                    alertEl.style.display = 'none';
                    window.isScheduleActive = false;
                }
            }
            
            // Min Temp Safety Alert
            const minTempAlertEl = document.getElementById('min-temp-alert');
            const minTempOffWarnEl = document.getElementById('min-temp-off-warning');
            const minTempEnabled = document.getElementById('min_temp_enabled')?.checked;
            const currentMode = data.pwm_mode; // 0=OFF, 1=AUTO, 2=MANUAL
            if (minTempAlertEl) {
                minTempAlertEl.style.display = (data.min_temp_safety_active === true) ? 'block' : 'none';
            }
            if (minTempOffWarnEl) {
                // Show warning if: min_temp is enabled in config AND device is in OFF mode
                const isOff = (currentMode === 0);
                minTempOffWarnEl.style.display = (minTempEnabled && isOff) ? 'block' : 'none';
            }
            
            // Data Timeout Alert (no energy readings for 30s)
            const dataTimeoutAlertEl = document.getElementById('data-timeout-alert');
            if (dataTimeoutAlertEl) {
                if (data.data_timeout === true) {
                    dataTimeoutAlertEl.style.display = 'block';
                } else {
                    dataTimeoutAlertEl.style.display = 'none';
                }
            }
            
            // Thermal Cutoff Alert (TRIAC overtemp)
            const thermalCutoffAlertEl = document.getElementById('thermal-cutoff-alert');
            if (thermalCutoffAlertEl) {
                if (data.thermal_cutoff === true) {
                    thermalCutoffAlertEl.style.display = 'block';
                } else {
                    thermalCutoffAlertEl.style.display = 'none';
                }
            }
            
            // Schedule Sensor Fail Alert
            const schedSensorFailEl = document.getElementById('schedule-sensor-fail-alert');
            if (schedSensorFailEl) {
                if (data.schedule_sensor_fail === true) {
                    schedSensorFailEl.style.display = 'block';
                } else {
                    schedSensorFailEl.style.display = 'none';
                }
            }
            
            // Source Error Alert (data source unreachable)
            const sourceErrorAlertEl = document.getElementById('source-error-alert');
            if (sourceErrorAlertEl) {
                if (data.source_error === true && data.data_timeout !== true) {
                    sourceErrorAlertEl.style.display = 'block';
                } else {
                    sourceErrorAlertEl.style.display = 'none';
                }
            }

            // Thermostat Open Alert (thermostat saturation detected)
            const thermostatAlertEl = document.getElementById('thermostat-open-alert');
            if (thermostatAlertEl) {
                thermostatAlertEl.style.display = data.thermostat_open === true ? 'block' : 'none';
            }
            
            // Update About tab version info
            if (data.firmware_version) {
                const versionEl = document.getElementById('about-version');
                if (versionEl) versionEl.textContent = 'V' + data.firmware_version;
            }

            // Energy + Boost + Tariff status (PRO)
            const energyTodayEl = document.getElementById('energy-today');
            if (energyTodayEl && data.energy_today_kwh !== undefined) {
                energyTodayEl.textContent = parseFloat(data.energy_today_kwh).toFixed(2) + ' kWh';
            }
            const tariffPeriodEl = document.getElementById('tariff-period');
            if (tariffPeriodEl) {
                const periodNames = { 0: '--', 1: 'Vazio', 2: 'Fora Vazio', 3: 'Ponta', 4: 'Super Vazio' };
                tariffPeriodEl.textContent = periodNames[data.tariff_period] || '--';
            }
            const tariffHeatingEl = document.getElementById('tariff-heating');
            if (tariffHeatingEl) {
                tariffHeatingEl.textContent = data.tariff_heating ? 'Sim' : 'Não';
                tariffHeatingEl.style.color = data.tariff_heating ? 'var(--danger)' : 'var(--text-muted)';
            }
            const boostStatusEl = document.getElementById('boost-status');
            if (boostStatusEl) {
                if (data.boost_active) {
                    const rem = data.boost_remaining_s || 0;
                    const m = Math.floor(rem / 60);
                    boostStatusEl.textContent = t('boost_active_prefix') + ' — ' + m + ' ' + t('boost_minutes_remaining') + ' (' + (data.boost_duty_pct || 0) + '%)';
                    boostStatusEl.style.color = '#ff9800';
                } else {
                    boostStatusEl.textContent = t('boost_inactive');
                    boostStatusEl.style.color = '#666';
                }
            }
            // Sync boost sliders with server state (keeps web UI and HA in sync)
            // Só atualizar quando o valor do dispositivo mudou de facto — caso contrário
            // o polling pisa os valores que o utilizador arrastou sem carregar em Activar.
            if (data.boost_duration_min !== undefined && data.boost_duration_min !== lastSyncedBoostDuration) {
                lastSyncedBoostDuration = data.boost_duration_min;
                const durSlider = document.getElementById('boost-duration');
                const durVal = document.getElementById('boost-duration-val');
                if (durSlider && document.activeElement !== durSlider) {
                    durSlider.value = data.boost_duration_min;
                    if (durVal) {
                        const h = Math.floor(data.boost_duration_min / 60), m = data.boost_duration_min % 60;
                        durVal.textContent = (h > 0 ? h + 'h ' : '') + (m > 0 ? m + 'min' : '');
                    }
                }
            }
            if (data.boost_duty_pct !== undefined && data.boost_duty_pct !== lastSyncedBoostDuty) {
                lastSyncedBoostDuty = data.boost_duty_pct;
                const dutySlider = document.getElementById('boost-duty');
                const dutyVal = document.getElementById('boost-duty-val');
                if (dutySlider && document.activeElement !== dutySlider) {
                    dutySlider.value = data.boost_duty_pct;
                    if (dutyVal) dutyVal.textContent = data.boost_duty_pct + '%';
                }
            }
            // Update BOOST button highlight and inline status
            const boostBtn = document.getElementById('mode-btn-boost');
            const boostInlineStatus = document.getElementById('boost-inline-status');
            if (boostBtn) {
                if (data.boost_active) {
                    boostBtn.style.background = '#e65100';
                    boostBtn.textContent = t('boost_button_active');
                } else {
                    boostBtn.style.background = '#ff9800';
                    boostBtn.textContent = t('boost_button');
                }
            }
            if (boostInlineStatus) {
                if (data.boost_active) {
                    const rem = data.boost_remaining_s || 0;
                    const m = Math.floor(rem / 60);
                    boostInlineStatus.textContent = t('boost_active_prefix') + ' — ' + m + ' ' + t('boost_minutes_remaining') + ' (' + (data.boost_duty_pct || 0) + '%)';
                } else {
                    boostInlineStatus.textContent = '';
                }
            }
            if (data.build_date && data.build_time) {
                const buildEl = document.getElementById('about-build');
                if (buildEl) buildEl.textContent = data.build_date + ' ' + data.build_time;
            }
            if (data.build_number !== undefined) {
                const buildNumEl = document.getElementById('about-build-number');
                if (buildNumEl) buildNumEl.textContent = data.build_number;
            }
            if (data.chip_id) {
                // Also update PRO activation card
                const proChipEl = document.getElementById('pro-chip-id');
                if (proChipEl) proChipEl.textContent = data.chip_id;
            }
            if (data.device_name) {
                // Update page title and header h1 with device name
                document.title = data.device_name;
                const h1 = document.querySelector('header h1');
                if (h1) h1.textContent = '☀️ ' + data.device_name;
                const aboutNameEl = document.getElementById('about-device-name');
                if (aboutNameEl) aboutNameEl.textContent = data.device_name;
            }
            
            // PRO activation gating
            updateProGating(data.pro_enabled);
            
            // Per-channel BOOST countdown (live decrement from last config load)
            if (window._boostState) {
                const container = document.getElementById('pwm-channels-container');
                if (container) {
                    container.querySelectorAll('.channel-config').forEach((chDiv, idx) => {
                        const bs = window._boostState[idx];
                        if (!bs || bs.mode !== 3 || bs.remSec < 0 || bs.durationMin === 0) return;
                        const elapsed = Math.floor((Date.now() - bs.loadedAt) / 1000);
                        const cur = Math.max(0, bs.remSec - elapsed);
                        const remEl = chDiv.querySelector('.ch-boost-remaining');
                        if (!remEl) return;
                        if (cur === 0) { remEl.textContent = ''; return; }
                        const h = Math.floor(cur / 3600), m = Math.floor((cur % 3600) / 60), s = cur % 60;
                        remEl.textContent = h > 0 ? `${h}h ${m}m restantes` : m > 0 ? `${m}m ${s}s restantes` : `${s}s restantes`;
                    });
                }
            }
            
            updateEnergyFlow(data);
        })
        .catch(error => console.error('Error fetching status:', error));
}

function updateEnergyFlow(data) {
    // Helper function to update a flow line's animation class
    function setFlowClass(element, flowClass) {
        if (!element) return;
        element.classList.remove('flow-inactive', 'flow-green', 'flow-red', 'flow-blue', 
                                  'flow-green-vertical', 'flow-red-vertical',
                                  'flow-red-right', 'flow-green-left');
        element.classList.add(flowClass);
    }

    // Helper function to update gauge
    function updateGauge(gaugeId, percent, color) {
        const gauge = document.getElementById(gaugeId);
        if (gauge) {
            gauge.style.width = Math.min(100, Math.max(0, percent)) + '%';
            if (color) gauge.style.background = color;
        }
    }

    // Max power references (dynamic from config, with fallbacks)
    const maxPvPower = 4000;
    const maxGridPower = window.maxGridPowerConfig || 4000;
    const maxResPower = window.maxLoadPowerConfig || 2000;

    // PV → Inversor (horizontal line showing solar production)
    const linePv = document.getElementById('line-pv');
    const valPv = document.getElementById('val-pv');
    const gaugePvVal = document.getElementById('gauge-pv-val');
    const solarP = Math.round(data.solar_power || 0);
    if (valPv) valPv.textContent = solarP + ' W';
    if (gaugePvVal) gaugePvVal.textContent = solarP + ' W';
    updateGauge('gauge-pv', (solarP / maxPvPower) * 100);
    if (linePv) {
        setFlowClass(linePv, solarP > 10 ? 'flow-green' : 'flow-inactive');
    }

    // Grid <-> Casa
    const lineGrid = document.getElementById('line-grid');
    const valGrid = document.getElementById('val-grid');
    const gaugeGridVal = document.getElementById('gauge-grid-val');
    const gridP = Math.round(data.grid_power || 0);
    if (valGrid) valGrid.textContent = Math.abs(gridP) + ' W';
    
    // Update bidirectional gauge for grid
    const gaugeGrid = document.getElementById('gauge-grid');
    if (gaugeGrid) {
        const gridPercent = Math.min(50, (Math.abs(gridP) / maxGridPower) * 50);
        if (gridP > 10) {  // Import (consuming from grid)
            gaugeGrid.style.left = '50%';
            gaugeGrid.style.width = gridPercent + '%';
            gaugeGrid.style.background = 'linear-gradient(90deg, #ff5252, #ff8a80)';
            if (gaugeGridVal) gaugeGridVal.textContent = '+' + Math.abs(gridP) + ' W';
        } else if (gridP < -10) {  // Export (sending to grid)
            gaugeGrid.style.left = (50 - gridPercent) + '%';
            gaugeGrid.style.width = gridPercent + '%';
            gaugeGrid.style.background = 'linear-gradient(90deg, #69f0ae, #00c853)';
            if (gaugeGridVal) gaugeGridVal.textContent = '-' + Math.abs(gridP) + ' W';
        } else {
            gaugeGrid.style.width = '0%';
            if (gaugeGridVal) gaugeGridVal.textContent = '0 W';
        }
    }
    
    if (lineGrid) {
        if (gridP > 10) { // Import: rede -> casa (RED, animação →)
            setFlowClass(lineGrid, 'flow-red-right');
        } else if (gridP < -10) { // Export: casa -> rede (GREEN, animação ←)
            setFlowClass(lineGrid, 'flow-green-left');
        } else {
            setFlowClass(lineGrid, 'flow-inactive');
        }
    }

    // Casa - calculate house consumption
    const battPower = Math.round(data.battery_power !== undefined ? data.battery_power : (data.batt_power || 0));
    const housePower = Math.round(data.house_power || (solarP + gridP - battPower));
    const gaugeHouseVal = document.getElementById('gauge-house-val');
    if (gaugeHouseVal) gaugeHouseVal.textContent = Math.abs(housePower) + ' W';

    // Inversor → Casa (vertical line showing solar energy flowing down)
    const lineInv = document.getElementById('line-inv');
    const valInv = document.getElementById('val-inv');
    const gaugeInvVal = document.getElementById('gauge-inv-val');
    if (valInv) valInv.textContent = solarP + ' W';
    if (gaugeInvVal) gaugeInvVal.textContent = solarP + ' W';
    
    // Inversor icon spinning
    const inversorIcon = document.getElementById('inversor-icon');
    if (inversorIcon) {
        if (solarP > 10 || Math.abs(battPower) > 10) {
            inversorIcon.classList.add('spinning');
        } else {
            inversorIcon.classList.remove('spinning');
        }
    }
    
    if (lineInv) {
        if (solarP > 10) { // Inversor → Casa (GREEN, vertical down)
            setFlowClass(lineInv, 'flow-green-vertical');
        } else {
            setFlowClass(lineInv, 'flow-inactive');
        }
    }

    // Inversor <-> Bateria
    const lineBatt = document.getElementById('line-batt');
    const valBatt = document.getElementById('val-batt');
    const valSoc = document.getElementById('val-soc');
    const battSOC = data.battery_soc !== undefined ? Math.round(data.battery_soc) : (data.batt_soc !== undefined ? Math.round(data.batt_soc) : null);
    
    if (valBatt) valBatt.textContent = Math.abs(battPower) + ' W';
    if (valSoc && battSOC !== null) valSoc.textContent = 'SOC: ' + battSOC + '%';
    
    // Battery gauge (SOC)
    const gaugeBatt = document.getElementById('gauge-batt');
    if (gaugeBatt && battSOC !== null) {
        gaugeBatt.style.width = battSOC + '%';
        // Color based on SOC level
        if (battSOC > 50) {
            gaugeBatt.style.background = 'linear-gradient(90deg, #4caf50, #8bc34a)';
        } else if (battSOC > 20) {
            gaugeBatt.style.background = 'linear-gradient(90deg, #ffc107, #ffeb3b)';
        } else {
            gaugeBatt.style.background = 'linear-gradient(90deg, #f44336, #ff5722)';
        }
    }
    
    if (lineBatt) {
        if (battPower > 10) { // Charge: inversor -> bateria (GREEN →)
            setFlowClass(lineBatt, 'flow-green');
        } else if (battPower < -10) { // Discharge: bateria -> inversor (RED ←)
            setFlowClass(lineBatt, 'flow-red');
        } else {
            setFlowClass(lineBatt, 'flow-inactive');
        }
    }

    // Casa -> Diverter (Total Power from all channels)
    const lineDiverter = document.getElementById('line-diverter');
    const valPwm = document.getElementById('val-pwm');
    const gaugeDivVal = document.getElementById('gauge-div-val');
    
    // Calculate total power from all channels
    let totalChannelPower = 0;
    if (data.channels && Array.isArray(data.channels)) {
        totalChannelPower = data.channels.reduce((sum, ch) => sum + (ch.power_w || 0), 0);
    }
    // Se medidor de carga real activo e válido, usa leitura real
    const usingRealMeter = !!(data.load_meter_enabled && data.load_power_from_meter);
    const totalPowerW = usingRealMeter ? Math.round(data.load_power || 0) : Math.round(totalChannelPower);
    const pwmPercent = data.pwm_duty !== undefined ? Math.round((data.pwm_duty / 255) * 100) : 0;
    
    if (valPwm) valPwm.textContent = totalPowerW + ' W';
    if (gaugeDivVal) gaugeDivVal.textContent = pwmPercent + '% · ' + totalPowerW + ' W';
    updateGauge('gauge-diverter', pwmPercent);
    // Badge "real" no box do diverter
    const meterBadge = document.getElementById('diverter-meter-badge');
    if (meterBadge) meterBadge.style.display = usingRealMeter ? '' : 'none';
    if (lineDiverter) {
        setFlowClass(lineDiverter, totalPowerW > 0 ? 'flow-green' : 'flow-inactive');
    }

    // Temperature in diverter box (triac)
    const flowTempTriac = document.getElementById('flow-temp-triac');
    const flowTempTriacValue = document.getElementById('flow-temp-triac-value');
    if (flowTempTriac && flowTempTriacValue) {
        if (data.triac_sensor_configured && !data.triac_sensor_error) {
            const tt = data.temp_triac;
            flowTempTriacValue.textContent = tt.toFixed(1) + '°C';
            flowTempTriac.style.display = '';
            let triacColor;
            if (tt >= 70) triacColor = '#b71c1c';       // DARK RED — critical
            else if (tt >= 55) triacColor = '#e65100';   // DARK ORANGE — hot
            else if (tt >= 40) triacColor = '#ef6c00';   // MEDIUM ORANGE — warm
            else triacColor = '#0d47a1';                 // DARK BLUE — cool
            flowTempTriacValue.style.color = triacColor;
        } else if (data.triac_sensor_error) {
            flowTempTriacValue.textContent = 'ERR!';
            flowTempTriac.style.display = '';
            flowTempTriacValue.style.color = '#b71c1c';
        } else {
            flowTempTriac.style.display = 'none';
        }
    }

    // Temperature sensors row (env + extra)
    const tempsRow = document.getElementById('flow-temps-row');
    const flowTempEnvBox = document.getElementById('flow-temp-env-box');
    const flowTempEnvValue = document.getElementById('flow-temp-env-value');
    const flowTempExtraBox = document.getElementById('flow-temp-extra-box');
    const flowTempExtraValue = document.getElementById('flow-temp-extra-value');
    const flowTempExtraLabel = document.getElementById('flow-temp-extra-label');
    let anyTempVisible = false;

    // Build set of sensor roles already assigned to an enabled channel —
    // these will be hidden here to avoid duplication with the channel block.
    const assignedRoles = new Set();
    if (Array.isArray(data.channels)) {
        data.channels.forEach((ch, idx) => {
            if (!ch || ch.enabled === false) return;
            // Channel 1 always shows water sensor in its block
            if (idx === 0) assignedRoles.add('water');
            const role = ch.temp_sensor_role;
            if (role && role !== 'none' && role !== '') assignedRoles.add(role);
        });
    }

    // Environment sensor
    if (flowTempEnvBox && flowTempEnvValue) {
        if (!data.env_sensor_configured || assignedRoles.has('env')) {
            flowTempEnvBox.style.display = 'none';
        } else if (data.env_sensor_error) {
            flowTempEnvValue.textContent = 'ERR!';
            flowTempEnvBox.style.display = '';
            flowTempEnvValue.style.color = '#b71c1c';
            anyTempVisible = true;
        } else if (data.temp_env !== undefined) {
            const te = data.temp_env;
            flowTempEnvValue.textContent = te.toFixed(1) + '°C';
            flowTempEnvBox.style.display = '';
            let envColor;
            if (te >= 40) envColor = '#b71c1c';
            else if (te >= 30) envColor = '#e65100';
            else if (te >= 20) envColor = '#2e7d32';
            else envColor = '#0d47a1';
            flowTempEnvValue.style.color = envColor;
            anyTempVisible = true;
        } else {
            flowTempEnvBox.style.display = 'none';
        }
    }

    // Extra sensor (custom name)
    if (flowTempExtraBox && flowTempExtraValue) {
        if (!data.extra_sensor_configured || assignedRoles.has('extra')) {
            flowTempExtraBox.style.display = 'none';
        } else if (data.extra_sensor_error) {
            flowTempExtraValue.textContent = 'ERR!';
            flowTempExtraBox.style.display = '';
            flowTempExtraValue.style.color = '#b71c1c';
            if (flowTempExtraLabel && data.extra_sensor_name) {
                flowTempExtraLabel.textContent = data.extra_sensor_name;
            }
            anyTempVisible = true;
        } else if (data.temp_extra !== undefined) {
            const tx = data.temp_extra;
            flowTempExtraValue.textContent = tx.toFixed(1) + '°C';
            flowTempExtraBox.style.display = '';
            if (flowTempExtraLabel && data.extra_sensor_name) {
                flowTempExtraLabel.textContent = data.extra_sensor_name;
            }
            let extraColor;
            if (tx >= 50) extraColor = '#b71c1c';
            else if (tx >= 35) extraColor = '#e65100';
            else if (tx >= 20) extraColor = '#2e7d32';
            else extraColor = '#0d47a1';
            flowTempExtraValue.style.color = extraColor;
            anyTempVisible = true;
        } else {
            flowTempExtraBox.style.display = 'none';
        }
    }

    // Extra 2 sensor
    const flowTempExtra2Box = document.getElementById('flow-temp-extra2-box');
    const flowTempExtra2Value = document.getElementById('flow-temp-extra2-value');
    const flowTempExtra2Label = document.getElementById('flow-temp-extra2-label');
    if (flowTempExtra2Box && flowTempExtra2Value) {
        if (!data.extra2_sensor_configured || assignedRoles.has('extra2')) {
            flowTempExtra2Box.style.display = 'none';
        } else if (data.extra2_sensor_error) {
            flowTempExtra2Value.textContent = 'ERR!';
            flowTempExtra2Box.style.display = '';
            flowTempExtra2Value.style.color = '#b71c1c';
            if (flowTempExtra2Label && data.extra2_sensor_name) flowTempExtra2Label.textContent = data.extra2_sensor_name;
            anyTempVisible = true;
        } else if (data.temp_extra2 !== undefined) {
            const tx2 = data.temp_extra2;
            flowTempExtra2Value.textContent = tx2.toFixed(1) + '°C';
            flowTempExtra2Box.style.display = '';
            if (flowTempExtra2Label && data.extra2_sensor_name) flowTempExtra2Label.textContent = data.extra2_sensor_name;
            let c = tx2 >= 50 ? '#b71c1c' : tx2 >= 35 ? '#e65100' : tx2 >= 20 ? '#2e7d32' : '#0d47a1';
            flowTempExtra2Value.style.color = c;
            anyTempVisible = true;
        } else {
            flowTempExtra2Box.style.display = 'none';
        }
    }

    // Extra 3 sensor
    const flowTempExtra3Box = document.getElementById('flow-temp-extra3-box');
    const flowTempExtra3Value = document.getElementById('flow-temp-extra3-value');
    const flowTempExtra3Label = document.getElementById('flow-temp-extra3-label');
    if (flowTempExtra3Box && flowTempExtra3Value) {
        if (!data.extra3_sensor_configured || assignedRoles.has('extra3')) {
            flowTempExtra3Box.style.display = 'none';
        } else if (data.extra3_sensor_error) {
            flowTempExtra3Value.textContent = 'ERR!';
            flowTempExtra3Box.style.display = '';
            flowTempExtra3Value.style.color = '#b71c1c';
            if (flowTempExtra3Label && data.extra3_sensor_name) flowTempExtra3Label.textContent = data.extra3_sensor_name;
            anyTempVisible = true;
        } else if (data.temp_extra3 !== undefined) {
            const tx3 = data.temp_extra3;
            flowTempExtra3Value.textContent = tx3.toFixed(1) + '°C';
            flowTempExtra3Box.style.display = '';
            if (flowTempExtra3Label && data.extra3_sensor_name) flowTempExtra3Label.textContent = data.extra3_sensor_name;
            let c = tx3 >= 50 ? '#b71c1c' : tx3 >= 35 ? '#e65100' : tx3 >= 20 ? '#2e7d32' : '#0d47a1';
            flowTempExtra3Value.style.color = c;
            anyTempVisible = true;
        } else {
            flowTempExtra3Box.style.display = 'none';
        }
    }

    // Extra 4 sensor
    const flowTempExtra4Box = document.getElementById('flow-temp-extra4-box');
    const flowTempExtra4Value = document.getElementById('flow-temp-extra4-value');
    const flowTempExtra4Label = document.getElementById('flow-temp-extra4-label');
    if (flowTempExtra4Box && flowTempExtra4Value) {
        if (!data.extra4_sensor_configured || assignedRoles.has('extra4')) {
            flowTempExtra4Box.style.display = 'none';
        } else if (data.extra4_sensor_error) {
            flowTempExtra4Value.textContent = 'ERR!';
            flowTempExtra4Box.style.display = '';
            flowTempExtra4Value.style.color = '#b71c1c';
            if (flowTempExtra4Label && data.extra4_sensor_name) flowTempExtra4Label.textContent = data.extra4_sensor_name;
            anyTempVisible = true;
        } else if (data.temp_extra4 !== undefined) {
            const tx4 = data.temp_extra4;
            flowTempExtra4Value.textContent = tx4.toFixed(1) + '°C';
            flowTempExtra4Box.style.display = '';
            if (flowTempExtra4Label && data.extra4_sensor_name) flowTempExtra4Label.textContent = data.extra4_sensor_name;
            let c = tx4 >= 50 ? '#b71c1c' : tx4 >= 35 ? '#e65100' : tx4 >= 20 ? '#2e7d32' : '#0d47a1';
            flowTempExtra4Value.style.color = c;
            anyTempVisible = true;
        } else {
            flowTempExtra4Box.style.display = 'none';
        }
    }

    // Extra 5 sensor
    const flowTempExtra5Box = document.getElementById('flow-temp-extra5-box');
    const flowTempExtra5Value = document.getElementById('flow-temp-extra5-value');
    const flowTempExtra5Label = document.getElementById('flow-temp-extra5-label');
    if (flowTempExtra5Box && flowTempExtra5Value) {
        if (!data.extra5_sensor_configured || assignedRoles.has('extra5')) {
            flowTempExtra5Box.style.display = 'none';
        } else if (data.extra5_sensor_error) {
            flowTempExtra5Value.textContent = 'ERR!';
            flowTempExtra5Box.style.display = '';
            flowTempExtra5Value.style.color = '#b71c1c';
            if (flowTempExtra5Label && data.extra5_sensor_name) flowTempExtra5Label.textContent = data.extra5_sensor_name;
            anyTempVisible = true;
        } else if (data.temp_extra5 !== undefined) {
            const tx5 = data.temp_extra5;
            flowTempExtra5Value.textContent = tx5.toFixed(1) + '°C';
            flowTempExtra5Box.style.display = '';
            if (flowTempExtra5Label && data.extra5_sensor_name) flowTempExtra5Label.textContent = data.extra5_sensor_name;
            let c = tx5 >= 50 ? '#b71c1c' : tx5 >= 35 ? '#e65100' : tx5 >= 20 ? '#2e7d32' : '#0d47a1';
            flowTempExtra5Value.style.color = c;
            anyTempVisible = true;
        } else {
            flowTempExtra5Box.style.display = 'none';
        }
    }

    // Show/hide the entire temps row
    if (tempsRow) {
        tempsRow.style.display = anyTempVisible ? 'flex' : 'none';
    }
}

function scanSensors() {
    fetch('/api/sensors/scan')
        .then(res => res.json())
        .then(sensors => {
             // sensors is array of {address: "...", temp: 25.0, role: "..."}
             const selects = ['sensor-water', 'sensor-triac', 'sensor-env', 'sensor-extra', 'sensor-extra2', 'sensor-extra3', 'sensor-extra4', 'sensor-extra5'];
             selects.forEach(id => {
                const sel = document.getElementById(id);
                if(!sel) return;
                const currentVal = sel.value;
                sel.innerHTML = '<option value="">' + t('select_sensor') + '</option>';
                sel.innerHTML += '<option value="none">❌ Desativado</option>';
                sensors.forEach(s => {
                    const opt = document.createElement('option');
                    opt.value = s.address;
                    opt.textContent = `${s.address} (${s.temp.toFixed(1)}°C)`;
                    sel.appendChild(opt);
                });
                sel.value = currentVal;
             });
             
             // Restore pending sensor config from loadConfig
             if (window.pendingSensorConfig) {
                 restoreSensorSelections(window.pendingSensorConfig);
             }
             
               alert(t('found_sensors') + ': ' + sensors.length);
        })
           .catch(err => alert(t('scan_failed_prefix') + ': ' + err));
}

function populateSourceFormFields(source) {
    if (!source) return;
    const setValue = (id, value) => {
        const el = document.getElementById(id);
        if (!el) return;
        el.value = (value !== undefined && value !== null) ? value : '';
    };

    setValue('source_ip', source.ip || '');
    setValue('sems_plant_id', source.sems_plant_id || '');
    setValue('source_port', source.port);
    setValue('modbus_id', source.modbus_id);
    setValue('grid_reg', source.grid_reg);
    setValue('pv_reg', source.pv_reg);
    setValue('soc_reg', source.soc_reg);
    setValue('batt_power_reg', source.batt_power_reg);
    setValue('phase_count', source.phase_count || 1);
    setValue('load_reg', source.load_reg);
    setValue('scale_factor', source.scale_factor !== undefined ? source.scale_factor : 1.0);
    setValue('source_username', source.username || 'admin');
    setValue('source_password', source.password || '');
    setValue('source_profile_id', source.profile_id || '');
    
    // Invert battery sign checkbox
    const invertBattEl = document.getElementById('invert_battery_sign');
    if (invertBattEl) invertBattEl.checked = source.invert_battery_sign || false;
    
    // Use input registers checkbox
    const useInputRegEl = document.getElementById('use_input_registers');
    if (useInputRegEl) useInputRegEl.checked = source.use_input_registers || false;
    
    // Use 32-bit registers checkbox (default true)
    const use32bitEl = document.getElementById('use_32bit_registers');
    if (use32bitEl) use32bitEl.checked = source.use_32bit_registers !== false; // default true
    
    // Swap words checkbox
    const swapWordsEl = document.getElementById('swap_words');
    if (swapWordsEl) swapWordsEl.checked = source.swap_words || false;
    
    // SOC scale 10 checkbox (default true)
    const socScale10El = document.getElementById('soc_scale_10');
    if (socScale10El) socScale10El.checked = source.soc_scale_10 !== false; // default true

    // Solarman V5 (logger WiFi, porta 8899)
    const useV5El = document.getElementById('use_solarman_v5');
    if (useV5El) useV5El.checked = source.use_solarman_v5 || false;
    setValue('logger_sn', source.logger_sn || '');

    const typeField = document.getElementById('source_type');
    if (typeField && source.type) {
        typeField.value = source.type;
    }

    // MQTT source fields
    setValue('src_mqtt_broker', source.mqtt_broker);
    setValue('src_mqtt_port', source.mqtt_port || 1883);
    setValue('src_mqtt_user', source.mqtt_user);
    // Don't populate password (security)
    setValue('src_mqtt_topic_grid', source.mqtt_topic_grid);
    setValue('src_mqtt_topic_solar', source.mqtt_topic_solar);
    setValue('src_mqtt_topic_battery', source.mqtt_topic_battery);
    setValue('src_mqtt_topic_soc', source.mqtt_topic_soc);
}

function loadConfig() {
    fetch('/config')
        .then(response => {
            if (!response.ok) throw new Error(`HTTP ${response.status}`);
            return response.json();
        })
        .then(data => {
            // Aplicar tema guardado no firmware (preferência do dispositivo)
            if (data.ui_theme === 'light' || data.ui_theme === 'dark') {
                applyTheme(data.ui_theme);
            }
            // Fill normal inputs
            for (const key in data) {
                const inputs = document.getElementsByName(key);
                inputs.forEach(input => {
                    if (input.type === 'radio') {
                        if (input.value == data[key]) input.checked = true;
                    } else if (input.type === 'checkbox') {
                        input.checked = data[key] === true;
                    } else {
                        input.value = data[key];
                    }
                });
            }

            // Load Schedules
            if (data.schedules && Array.isArray(data.schedules)) {
                for (let i = 0; i < data.schedules.length && i < 4; i++) {
                    const sched = data.schedules[i];
                    const enabledEl = document.getElementById(`sched_${i}_enabled`);
                    if (enabledEl) enabledEl.checked = sched.enabled || false;
                    
                    const startH = document.getElementById(`sched_${i}_start_h`);
                    const startM = document.getElementById(`sched_${i}_start_m`);
                    const endH = document.getElementById(`sched_${i}_end_h`);
                    const endM = document.getElementById(`sched_${i}_end_m`);
                    
                    if (startH) startH.value = sched.start_hour || 0;
                    if (startM) startM.value = sched.start_min || 0;
                    if (endH) endH.value = sched.end_hour || 0;
                    if (endM) endM.value = sched.end_min || 0;
                    
                    const pwmEl = document.getElementById(`sched_${i}_pwm`);
                    if (pwmEl) pwmEl.value = Math.round((sched.pwm_duty || 178) * 100 / 255);
                    
                    const tMinEl = document.getElementById(`sched_${i}_tmin`);
                    const tMaxEl = document.getElementById(`sched_${i}_tmax`);
                    if (tMinEl) tMinEl.value = sched.temp_min || 45.0;
                    if (tMaxEl) tMaxEl.value = sched.temp_max || 60.0;
                    
                    // Load days bitmask (bit0=Dom, ..., bit6=Sab)
                    const days = sched.days !== undefined ? sched.days : 0x7F; // Default all days
                    for (let d = 0; d < 7; d++) {
                        const dayEl = document.getElementById(`sched_${i}_d${d}`);
                        if (dayEl) dayEl.checked = (days & (1 << d)) !== 0;
                    }
                    
                    // Load use_temp_sensor
                    const useTempEl = document.getElementById(`sched_${i}_use_temp`);
                    if (useTempEl) useTempEl.checked = sched.use_temp_sensor !== false; // Default true

                    // Load use_auto_on_tmax
                    const useAutoTmaxEl = document.getElementById(`sched_${i}_use_auto_tmax`);
                    if (useAutoTmaxEl) useAutoTmaxEl.checked = sched.use_auto_on_tmax === true; // Default false

                    // Load channel_id
                    const chEl = document.getElementById(`sched_${i}_channel`);
                    if (chEl) chEl.value = sched.channel_id !== undefined ? sched.channel_id : 0;
                }
            }

            // Sliders specifically
            if (data.pwm_manual_duty !== undefined) {
                document.getElementById('pwm_manual_duty').value = data.pwm_manual_duty;
                document.getElementById('manual-val').textContent = Math.round(data.pwm_manual_duty * 100 / 255);
            }
            if (data.pwm_max_duty !== undefined) {
                document.getElementById('pwm_max_duty').value = data.pwm_max_duty;
                document.getElementById('auto-limit-val').textContent = Math.round(data.pwm_max_duty * 100 / 255);
            }

            // Sync UIs
            updateModeUI(data.pwm_mode);
            toggleStaticIP();

            if (data.source) {
                populateSourceFormFields(data.source);
            }
            
            // Apply saved language
            if (data.language) {
                setLanguage(data.language);
            }
            
            // Restore inverter dropdown selection from saved profile
            if (data.profile_id) {
                if (inverterProfiles) {
                    restoreInverterSelection(data.profile_id);
                } else {
                    pendingProfileId = data.profile_id;
                }
            }

            // Restore PV secondary sources (PRO)
            const pv1Chk = document.getElementById('source_pv1_enabled');
            if (pv1Chk) pv1Chk.checked = !!data.source_pv1_enabled;
            const pv2Chk = document.getElementById('source_pv2_enabled');
            if (pv2Chk) pv2Chk.checked = !!data.source_pv2_enabled;
            if (data.source_pv1) populatePvFormFields(1, data.source_pv1);
            if (data.source_pv2) populatePvFormFields(2, data.source_pv2);
            const pv1Profile = data.source_pv1?.profile_id;
            const pv2Profile = data.source_pv2?.profile_id;
            if (inverterProfiles) {
                if (pv1Profile) restorePvInverterSelection(1, pv1Profile);
                if (pv2Profile) restorePvInverterSelection(2, pv2Profile);
            } else {
                window._pendingPvProfile = { 1: pv1Profile, 2: pv2Profile };
            }

            // Restore AC-coupled battery (PRO)
            populateBatteryAcForm(data);

            // Restore Load Meter (PRO)
            populateLoadMeterForm(data);
            
            // Auth config
            const authEnabled = document.getElementById('auth_enabled');
            if (authEnabled) {
                authEnabled.checked = data.auth_enabled || false;
                toggleAuthFields();
            }
            const authUser = document.getElementById('auth_username');
            if (authUser && data.auth_username) authUser.value = data.auth_username;
            // Don't populate password field (security)

            // DuckDNS config
            const duckEnabled = document.getElementById('duckdns_enabled');
            if (duckEnabled) {
                duckEnabled.checked = data.duckdns_enabled || false;
                toggleDuckDNSFields();
            }
            const duckSub = document.getElementById('duckdns_subdomain');
            if (duckSub && data.duckdns_subdomain) duckSub.value = data.duckdns_subdomain;
            const duckInt = document.getElementById('duckdns_interval_min');
            if (duckInt && data.duckdns_interval_min) duckInt.value = data.duckdns_interval_min;
            // Don't populate token (security)

            // Store power settings globally for energy flow visualization
            window.maxGridPowerConfig = data.max_import_power_w || 4000;
            window.maxLoadPowerConfig = data.pwm_rated_load_w || 2000;
            window._lastGlobalRatedLoad = data.pwm_rated_load_w || 2000;  // track for per-channel sync

            // Restore sensor configuration
            if (data.sensors) {
                // Store sensor config to restore after scan populates dropdowns
                window.pendingSensorConfig = data.sensors;
                // Try to set values now (if dropdowns already populated)
                restoreSensorSelections(data.sensors);
                const oneWirePinEl = document.getElementById('onewire-pin');
                if (oneWirePinEl && data.sensors.one_wire_pin !== undefined) {
                    oneWirePinEl.value = String(data.sensors.one_wire_pin);
                }
            }

            // Restore min temp safety settings (AFTER sensor restore so checkbox disabled state is correct)
            const minTempEnabled = document.getElementById('min_temp_enabled');
            if (minTempEnabled) {
                const waterSet = (() => { const w = document.getElementById('sensor-water'); return w && w.value && w.value !== '' && w.value !== 'none'; })();
                if (waterSet) minTempEnabled.checked = data.min_temp_enabled || false;
                // else: keep disabled+unchecked (set by updateMinTempSectionVisibility)
            }
            const minTempWater = document.getElementById('min_temp_water');
            if (minTempWater && data.min_temp_water !== undefined) minTempWater.value = data.min_temp_water;
            const minTempHyst = document.getElementById('min_temp_hysteresis');
            if (minTempHyst && data.min_temp_hysteresis !== undefined) minTempHyst.value = data.min_temp_hysteresis;
            const minTempPwm = document.getElementById('min_temp_pwm');
            if (minTempPwm && data.min_temp_pwm !== undefined) {
                // Clamp to slider range 50-100
                const v = Math.max(50, Math.min(100, data.min_temp_pwm));
                minTempPwm.value = v;
                const valSpan = document.getElementById('min_temp_pwm_val');
                if (valSpan) valSpan.textContent = v;
            }
            // Restore thermostat detection settings
            const thDetEl = document.getElementById('thermostat_detect_enabled');
            if (thDetEl) thDetEl.checked = data.thermostat_detect_enabled || false;
            const thPwmEl = document.getElementById('thermostat_pwm_min_pct');
            if (thPwmEl && data.thermostat_pwm_min_pct !== undefined) thPwmEl.value = data.thermostat_pwm_min_pct;
            const thGridEl = document.getElementById('thermostat_grid_export_w');
            if (thGridEl && data.thermostat_grid_export_w !== undefined) thGridEl.value = data.thermostat_grid_export_w;
            const thSocEl = document.getElementById('thermostat_soc_max');
            if (thSocEl && data.thermostat_soc_max !== undefined) thSocEl.value = data.thermostat_soc_max;
            
            // Restore temperature band control settings
            const _waterSet = (() => { const w = document.getElementById('sensor-water'); return w && w.value && w.value !== '' && w.value !== 'none'; })();
            const autoTempBandEnabled = document.getElementById('auto_temp_band_enabled');
            if (autoTempBandEnabled && _waterSet) autoTempBandEnabled.checked = data.auto_temp_band_enabled || false;
            const autoTempMin = document.getElementById('auto_temp_min');
            if (autoTempMin && data.auto_temp_min !== undefined) autoTempMin.value = data.auto_temp_min;
            const autoTempMax = document.getElementById('auto_temp_max');
            if (autoTempMax && data.auto_temp_max !== undefined) autoTempMax.value = data.auto_temp_max;
            
            const manualTempBandEnabled = document.getElementById('manual_temp_band_enabled');
            if (manualTempBandEnabled && _waterSet) manualTempBandEnabled.checked = data.manual_temp_band_enabled || false;
            const manualTempMin = document.getElementById('manual_temp_min');
            if (manualTempMin && data.manual_temp_min !== undefined) manualTempMin.value = data.manual_temp_min;
            const manualTempMax = document.getElementById('manual_temp_max');
            if (manualTempMax && data.manual_temp_max !== undefined) manualTempMax.value = data.manual_temp_max;
            
            // Restore Shelly 3EM Phase Configuration
            const shelly3emPhaseMode = document.getElementById('shelly_3em_phase_mode');
            if (shelly3emPhaseMode && data.shelly_3em_phase_mode !== undefined) {
                shelly3emPhaseMode.value = data.shelly_3em_phase_mode;
            }
            const shelly3emPhaseProtection = document.getElementById('shelly_3em_phase_protection');
            if (shelly3emPhaseProtection) {
                shelly3emPhaseProtection.checked = data.shelly_3em_phase_protection || false;
                toggleShelly3EMPhaseProtection(); // Update visibility
            }
            const shelly3emDiverterPhase = document.getElementById('shelly_3em_diverter_phase');
            if (shelly3emDiverterPhase && data.shelly_3em_diverter_phase !== undefined) {
                shelly3emDiverterPhase.value = data.shelly_3em_diverter_phase;
            }
            const shelly3emDiverterPhaseMaxW = document.getElementById('shelly_3em_diverter_phase_max_w');
            if (shelly3emDiverterPhaseMaxW && data.shelly_3em_diverter_phase_max_w !== undefined) {
                shelly3emDiverterPhaseMaxW.value = data.shelly_3em_diverter_phase_max_w;
            }
            
            // Restore Shelly Pro 3EM Phase Configuration
            const shellyPro3emPhaseMode = document.getElementById('shelly_pro_3em_phase_mode');
            if (shellyPro3emPhaseMode && data.shelly_pro_3em_phase_mode !== undefined) {
                shellyPro3emPhaseMode.value = data.shelly_pro_3em_phase_mode;
            }
            const shellyPro3emPhaseProtection = document.getElementById('shelly_pro_3em_phase_protection');
            if (shellyPro3emPhaseProtection) {
                shellyPro3emPhaseProtection.checked = data.shelly_pro_3em_phase_protection || false;
                toggleShellyPro3EMPhaseProtection(); // Update visibility
            }
            const shellyPro3emDiverterPhase = document.getElementById('shelly_pro_3em_diverter_phase');
            if (shellyPro3emDiverterPhase && data.shelly_pro_3em_diverter_phase !== undefined) {
                shellyPro3emDiverterPhase.value = data.shelly_pro_3em_diverter_phase;
            }
            const shellyPro3emDiverterPhaseMaxW = document.getElementById('shelly_pro_3em_diverter_phase_max_w');
            if (shellyPro3emDiverterPhaseMaxW && data.shelly_pro_3em_diverter_phase_max_w !== undefined) {
                shellyPro3emDiverterPhaseMaxW.value = data.shelly_pro_3em_diverter_phase_max_w;
            }
            
            // Restore PWM Multi-Channel Configuration
            const pwmPhaseShift = document.getElementById('pwm_phase_shift');
            if (pwmPhaseShift) pwmPhaseShift.checked = data.pwm_phase_shift !== false;
            
            if (data.pwm_channels && Array.isArray(data.pwm_channels)) {
                loadPWMChannels(data.pwm_channels);
            }

            // Tariff Configuration (PRO)
            if (data.tariff) {
                const t = data.tariff;
                const tariffType = document.getElementById('tariff_type');
                if (tariffType) { tariffType.value = t.type || 0; onTariffTypeChange(); }
                const setVal = (id, v) => { const el = document.getElementById(id); if (el && v !== undefined) el.value = v; };
                const setChk = (id, v) => { const el = document.getElementById(id); if (el) el.checked = !!v; };
                setVal('tariff_vazio_start_h', t.vazio_start_h);
                setVal('tariff_vazio_start_m', t.vazio_start_m);
                setVal('tariff_vazio_end_h', t.vazio_end_h);
                setVal('tariff_vazio_end_m', t.vazio_end_m);
                setChk('tariff_force_vazio', t.force_heat_vazio);
                setVal('tariff_vazio_pwm', t.vazio_pwm_pct);
                setVal('tariff_vazio_temp_max', t.vazio_temp_max);
                setVal('tariff_svazio_start_h', t.super_vazio_start_h);
                setVal('tariff_svazio_start_m', t.super_vazio_start_m);
                setVal('tariff_svazio_end_h', t.super_vazio_end_h);
                setVal('tariff_svazio_end_m', t.super_vazio_end_m);
                setChk('tariff_force_svazio', t.force_heat_super_vazio);
                setVal('tariff_svazio_pwm', t.super_vazio_pwm_pct);
                setVal('tariff_svazio_temp_max', t.super_vazio_temp_max);
                setVal('tariff_ponta1_start_h', t.ponta1_start_h);
                setVal('tariff_ponta1_start_m', t.ponta1_start_m);
                setVal('tariff_ponta1_end_h', t.ponta1_end_h);
                setVal('tariff_ponta1_end_m', t.ponta1_end_m);
                setVal('tariff_ponta2_start_h', t.ponta2_start_h);
                setVal('tariff_ponta2_start_m', t.ponta2_start_m);
                setVal('tariff_ponta2_end_h', t.ponta2_end_h);
                setVal('tariff_ponta2_end_m', t.ponta2_end_m);
                setChk('tariff_limit_ponta', t.limit_ponta);
                setVal('tariff_ponta_max_pwm', t.ponta_max_pwm_pct);
            }
        })
        .catch(error => console.error('Error fetching config:', error));
}

// ============================================================
// PWM MULTI-CHANNEL CONFIGURATION
// ============================================================

// Show/hide per-channel mode-dependent fields
function updateChModeFields(channelDiv, mode) {
    // mode: 0=OFF 1=AUTO 2=MANUAL 3=BOOST
    const manualRow    = channelDiv.querySelector('.ch-mode-manual-row');
    const autoStartRow = channelDiv.querySelector('.ch-mode-auto-start-row');
    const boostRow     = channelDiv.querySelector('.ch-mode-boost-row');
    const autoRangeRow = channelDiv.querySelector('.ch-mode-auto-range-row');
    if (manualRow)    manualRow.style.display    = (mode == 2) ? '' : 'none';
    if (autoStartRow) autoStartRow.style.display = (mode == 1 || mode == 2) ? '' : 'none';
    if (boostRow)     boostRow.style.display     = (mode == 3) ? '' : 'none';
    if (autoRangeRow) autoRangeRow.style.display = (mode == 1) ? '' : 'none';

    // Sync sliders on show
    if (mode == 1) {
        const slider = channelDiv.querySelector('.ch-auto-max-duty-slider');
        const num    = channelDiv.querySelector('.ch-auto-max-duty');
        if (slider && num) slider.value = num.value;
    }
    if (mode == 2) {
        const slider = channelDiv.querySelector('.ch-manual-duty-slider');
        const num    = channelDiv.querySelector('.ch-manual-duty');
        if (slider && num) slider.value = num.value;
    }
    if (mode == 3) {
        const slider = channelDiv.querySelector('.ch-max-duty-slider');
        const num    = channelDiv.querySelector('.ch-max-duty');
        if (slider && num) slider.value = num.value;
    }
}

function loadPWMChannels(channels) {
    const container = document.getElementById('pwm-channels-container');
    if (!container) return;
    
    channels.forEach((ch, index) => {
        const channelDiv = container.querySelector(`[data-channel="${ch.channel || index}"]`);
        if (!channelDiv) return;
        
        const enabledCheckbox = channelDiv.querySelector('.ch-enabled');
        const nameInput = channelDiv.querySelector('.ch-name');
        const freqSelect = channelDiv.querySelector('.ch-frequency');
        const ratedLoadInput = channelDiv.querySelector('.ch-rated-load');
        const fieldsDiv = channelDiv.querySelector('.channel-fields');
        
        if (enabledCheckbox) {
            enabledCheckbox.checked = ch.enabled;
            // Update badge and visual state
            const badge = channelDiv.querySelector('.ch-status-badge');
            if (badge) {
                badge.textContent = ch.enabled ? 'ATIVO' : 'OFF';
                badge.style.background = ch.enabled ? '#28a745' : '#dc3545';
                badge.classList.toggle('active', ch.enabled);
            }
            if (ch.enabled) channelDiv.classList.add('enabled');
            else channelDiv.classList.remove('enabled');
        }
        if (nameInput && ch.name) nameInput.value = ch.name;
        if (freqSelect && ch.frequency) freqSelect.value = ch.frequency;
        if (ratedLoadInput && ch.rated_load_w !== undefined) ratedLoadInput.value = ch.rated_load_w;

        // v1.4.0: per-channel mode + auto_start_pct + auto_start_ch
        const chModeSelect  = channelDiv.querySelector('.ch-mode');
        const chManualDuty  = channelDiv.querySelector('.ch-manual-duty');
        const chAutoStart   = channelDiv.querySelector('.ch-auto-start-pct');
        const chAutoStartCh = channelDiv.querySelector('.ch-auto-start-ch');
        const chMode = (ch.ch_mode !== undefined) ? ch.ch_mode : (ch.mode !== undefined ? ch.mode : 1);
        if (chModeSelect) {
            chModeSelect.value = chMode;
            updateChModeFields(channelDiv, chMode);
        }
        if (chManualDuty && ch.ch_manual_duty !== undefined) {
            chManualDuty.value = Math.round(ch.ch_manual_duty * 100 / 255);
            const sliderM = channelDiv.querySelector('.ch-manual-duty-slider');
            if (sliderM) sliderM.value = chManualDuty.value;
        }
        const chMaxDuty    = channelDiv.querySelector('.ch-max-duty');
        const chAutoMinDuty = channelDiv.querySelector('.ch-auto-min-duty');
        const chAutoMaxDuty = channelDiv.querySelector('.ch-auto-max-duty');
        const chBoostDuration = channelDiv.querySelector('.ch-boost-duration');
        const chBoostRemaining = channelDiv.querySelector('.ch-boost-remaining');
        // BOOST duty (independent field, default 100%)
        if (chMaxDuty) {
            const pct = (ch.boost_duty !== undefined) ? Math.round(ch.boost_duty * 100 / 255) : 100;
            chMaxDuty.value = pct;
            const sliderB = channelDiv.querySelector('.ch-max-duty-slider');
            if (sliderB) sliderB.value = pct;
        }
        // AUTO max duty (independent from boost_duty)
        if (chAutoMaxDuty && ch.max_duty !== undefined) {
            const pct = Math.round(ch.max_duty * 100 / 255);
            chAutoMaxDuty.value = pct;
            const sliderA = channelDiv.querySelector('.ch-auto-max-duty-slider');
            if (sliderA) sliderA.value = pct;
        }
        if (chAutoMinDuty && ch.min_duty !== undefined) chAutoMinDuty.value = Math.round(ch.min_duty * 100 / 255);
        if (chBoostDuration && ch.boost_duration_min !== undefined) chBoostDuration.value = ch.boost_duration_min;
        if (chBoostRemaining) {
            const remSec = (ch.boost_remaining_sec !== undefined && ch.boost_remaining_sec >= 0) ? ch.boost_remaining_sec : -1;
            // Store for live countdown
            if (!window._boostState) window._boostState = {};
            window._boostState[index] = { remSec: remSec, loadedAt: Date.now(), mode: chMode, durationMin: ch.boost_duration_min || 0 };
            if (remSec >= 0) {
                const h = Math.floor(remSec / 3600), m = Math.floor((remSec % 3600) / 60), s = remSec % 60;
                chBoostRemaining.textContent = h > 0 ? `${h}h ${m}m restantes` : m > 0 ? `${m}m ${s}s restantes` : remSec > 0 ? `${s}s restantes` : '';
            } else { chBoostRemaining.textContent = ''; }
        }
        if (chAutoStart && ch.auto_start_pct !== undefined) chAutoStart.value = ch.auto_start_pct;
        if (chAutoStartCh && ch.auto_start_ch !== undefined) chAutoStartCh.value = ch.auto_start_ch;

        // v1.3.0: per-channel temperature control
        const tSensor   = channelDiv.querySelector('.ch-temp-sensor');
        const tMinEn    = channelDiv.querySelector('.ch-temp-min-enabled');
        const tMinC     = channelDiv.querySelector('.ch-temp-min-c');
        const tMinDuty  = channelDiv.querySelector('.ch-temp-min-duty');
        const tMaxEn    = channelDiv.querySelector('.ch-temp-max-enabled');
        const tMaxC     = channelDiv.querySelector('.ch-temp-max-c');
        const tHysC     = channelDiv.querySelector('.ch-temp-hys-c');
        const tAutoEn   = channelDiv.querySelector('.ch-temp-auto-enabled');
        const tAutoMin  = channelDiv.querySelector('.ch-temp-auto-min');
        const tAutoMax  = channelDiv.querySelector('.ch-temp-auto-max');
        const tManEn    = channelDiv.querySelector('.ch-temp-manual-enabled');
        const tManMin   = channelDiv.querySelector('.ch-temp-manual-min');
        const tManMax   = channelDiv.querySelector('.ch-temp-manual-max');
        if (tSensor)  tSensor.value  = ch.temp_sensor_role || '';
        if (tMinEn)   tMinEn.checked = !!ch.temp_min_enabled;
        if (tMinC && ch.temp_min_C !== undefined)         tMinC.value    = ch.temp_min_C;
        if (tMinDuty && ch.temp_min_duty !== undefined)   tMinDuty.value = Math.round(ch.temp_min_duty * 100 / 255);
        if (tMaxEn)   tMaxEn.checked = !!ch.temp_max_enabled;
        if (tMaxC && ch.temp_max_C !== undefined)         tMaxC.value    = ch.temp_max_C;
        if (tHysC && ch.temp_hysteresis_C !== undefined)  tHysC.value    = ch.temp_hysteresis_C;
        if (tAutoEn)  tAutoEn.checked = !!ch.auto_band_enabled;
        if (tAutoMin && ch.auto_band_min_C !== undefined) tAutoMin.value = ch.auto_band_min_C;
        if (tAutoMax && ch.auto_band_max_C !== undefined) tAutoMax.value = ch.auto_band_max_C;
        if (tManEn)   tManEn.checked  = !!ch.manual_band_enabled;
        if (tManMin && ch.manual_band_min_C !== undefined) tManMin.value = ch.manual_band_min_C;
        if (tManMax && ch.manual_band_max_C !== undefined) tManMax.value = ch.manual_band_max_C;
    });
    
    // Setup toggle listeners (registers sensor lock listeners)
    setupPWMChannelToggles();

    // Re-apply sensor lock after config restore for all channels
    // (setupPWMChannelToggles guard prevents double-registration but we need to re-trigger lock)
    document.querySelectorAll('.channel-config').forEach(channelDiv => {
        applyChannelTempSensorLock(channelDiv);
    });
}

// Global function called by onclick on channel h4 headers
function setupPWMChannelToggles() {
    const container = document.getElementById('pwm-channels-container');
    if (!container) return;
    
    container.querySelectorAll('.channel-config').forEach(channelDiv => {
        // Guard: only initialize once per channel div
        if (channelDiv.dataset.togglesInit === '1') return;
        channelDiv.dataset.togglesInit = '1';

        const enabledCheckbox = channelDiv.querySelector('.ch-enabled');

        if (enabledCheckbox) {
            // Inject status badge once
            let badge = channelDiv.querySelector('.ch-status-badge');
            if (!badge) {
                badge = document.createElement('span');
                badge.className = 'ch-status-badge';
                badge.style.cssText = 'font-size:0.72em; font-weight:bold; padding:2px 9px; border-radius:10px; background:#dc3545; color:#fff; flex-shrink:0; letter-spacing:0.5px; margin-left:6px;';
                enabledCheckbox.insertAdjacentElement('afterend', badge);
            }
            const updateBadge = (checked) => {
                badge.textContent = checked ? 'ATIVO' : 'OFF';
                badge.style.background = checked ? '#28a745' : '#dc3545';
                if (checked) channelDiv.classList.add('enabled');
                else channelDiv.classList.remove('enabled');
            };
            updateBadge(enabledCheckbox.checked);
            enabledCheckbox.addEventListener('change', function() { updateBadge(this.checked); });
        }
        
        // ch-mode change: show/hide conditional rows
        const chModeSelect = channelDiv.querySelector('.ch-mode');
        if (chModeSelect) {
            chModeSelect.addEventListener('change', function() {
                updateChModeFields(channelDiv, parseInt(this.value));
            });
        }
        // Slider ↔ number sync for MANUAL duty
        const manualSlider = channelDiv.querySelector('.ch-manual-duty-slider');
        const manualNum    = channelDiv.querySelector('.ch-manual-duty');
        if (manualSlider && manualNum) {
            manualSlider.addEventListener('input', () => { manualNum.value = manualSlider.value; });
            manualNum.addEventListener('input', () => { manualSlider.value = manualNum.value; });
        }
        // Slider ↔ number sync for BOOST max duty
        const boostSlider = channelDiv.querySelector('.ch-max-duty-slider');
        const boostNum    = channelDiv.querySelector('.ch-max-duty');
        if (boostSlider && boostNum) {
            boostSlider.addEventListener('input', () => { boostNum.value = boostSlider.value; });
            boostNum.addEventListener('input', () => { boostSlider.value = boostNum.value; });
        }
        // Slider ↔ number sync for AUTO max duty (independent from BOOST)
        const autoMaxSlider = channelDiv.querySelector('.ch-auto-max-duty-slider');
        const autoMaxNum    = channelDiv.querySelector('.ch-auto-max-duty');
        if (autoMaxSlider && autoMaxNum) {
            autoMaxSlider.addEventListener('input', () => { autoMaxNum.value = autoMaxSlider.value; });
            autoMaxNum.addEventListener('input', () => { autoMaxSlider.value = autoMaxNum.value; });
        }

        // Lock temp band checkboxes when no sensor selected
        const tSensorSel = channelDiv.querySelector('.ch-temp-sensor');
        if (tSensorSel) {
            applyChannelTempSensorLock(channelDiv); // Apply on init
            tSensorSel.addEventListener('change', () => applyChannelTempSensorLock(channelDiv));
        }
    });
}

// Lock/unlock temp band cards based on whether a sensor role is selected AND that sensor is assigned
function applyChannelTempSensorLock(channelDiv) {
    const tSensorSel = channelDiv.querySelector('.ch-temp-sensor');
    if (!tSensorSel) return;
    const role = tSensorSel.value; // e.g. '', 'water', 'triac', 'env', 'extra', 'extra2'...

    let locked = true;
    let hintText = '\u26a0 Selecione uma sonda para activar';

    if (role) {
        // Check if the sensor with this role is actually assigned in the Sensors tab
        const sensorEl = document.getElementById('sensor-' + role);
        const assigned = sensorEl && sensorEl.value && sensorEl.value !== '' && sensorEl.value !== 'none';
        if (assigned) {
            locked = false;
        } else {
            hintText = '\u26a0 Sonda \u201c' + (tSensorSel.options[tSensorSel.selectedIndex]?.text || role) + '\u201d n\u00e3o est\u00e1 atribu\u00edda nas Sondas';
        }
    }

    channelDiv.querySelectorAll('.ch-temp-card').forEach(card => {
        const cb = card.querySelector('input[type="checkbox"]');
        if (!cb) return;
        if (locked) {
            cb.checked = false;
            cb.disabled = true;
            card.style.opacity = '0.45';
            card.style.pointerEvents = 'none';
            let hint = card.querySelector('.ch-temp-lock-hint');
            if (!hint) {
                hint = document.createElement('p');
                hint.className = 'ch-temp-lock-hint';
                hint.style.cssText = 'font-size:0.82em; color:var(--danger); margin:4px 0 0 0; font-style:italic;';
                card.appendChild(hint);
            }
            hint.textContent = hintText;
        } else {
            cb.disabled = false;
            card.style.opacity = '';
            card.style.pointerEvents = '';
            const hint = card.querySelector('.ch-temp-lock-hint');
            if (hint) hint.remove();
        }
    });
}

function savePWMChannels() {
    const container = document.getElementById('pwm-channels-container');
    if (!container) return;
    
    const channels = [];
    container.querySelectorAll('.channel-config').forEach(channelDiv => {
        const channelIndex = parseInt(channelDiv.dataset.channel);
        const enabledCheckbox = channelDiv.querySelector('.ch-enabled');
        const nameInput = channelDiv.querySelector('.ch-name');
        const freqSelect = channelDiv.querySelector('.ch-frequency');
        const ratedLoadInput = channelDiv.querySelector('.ch-rated-load');
        
        // v1.3.0: per-channel temperature control
        const tSensor   = channelDiv.querySelector('.ch-temp-sensor');
        const tMinEn    = channelDiv.querySelector('.ch-temp-min-enabled');
        const tMinC     = channelDiv.querySelector('.ch-temp-min-c');
        const tMinDuty  = channelDiv.querySelector('.ch-temp-min-duty');
        const tMaxEn    = channelDiv.querySelector('.ch-temp-max-enabled');
        const tMaxC     = channelDiv.querySelector('.ch-temp-max-c');
        const tHysC     = channelDiv.querySelector('.ch-temp-hys-c');
        const tAutoEn   = channelDiv.querySelector('.ch-temp-auto-enabled');
        const tAutoMin  = channelDiv.querySelector('.ch-temp-auto-min');
        const tAutoMax  = channelDiv.querySelector('.ch-temp-auto-max');
        const tManEn    = channelDiv.querySelector('.ch-temp-manual-enabled');
        const tManMin   = channelDiv.querySelector('.ch-temp-manual-min');
        const tManMax   = channelDiv.querySelector('.ch-temp-manual-max');

        channels.push({
            channel: channelIndex,
            enabled: enabledCheckbox ? enabledCheckbox.checked : false,
            name: nameInput ? nameInput.value : '',
            frequency: freqSelect ? parseFloat(freqSelect.value) : 10,
            rated_load_w: ratedLoadInput ? parseFloat(ratedLoadInput.value) : 2000,
            ch_mode: channelDiv.querySelector('.ch-mode') ? parseInt(channelDiv.querySelector('.ch-mode').value) : 0,
            ch_manual_duty: channelDiv.querySelector('.ch-manual-duty') ? Math.round(parseInt(channelDiv.querySelector('.ch-manual-duty').value) * 255 / 100) : 0,
            boost_duty: channelDiv.querySelector('.ch-max-duty') ? Math.round(parseInt(channelDiv.querySelector('.ch-max-duty').value) * 255 / 100) : 255,
            max_duty: channelDiv.querySelector('.ch-auto-max-duty') ? Math.round(parseInt(channelDiv.querySelector('.ch-auto-max-duty').value) * 255 / 100) : 255,
            min_duty: channelDiv.querySelector('.ch-auto-min-duty') ? Math.round(parseInt(channelDiv.querySelector('.ch-auto-min-duty').value) * 255 / 100) : 0,
            temp_sensor_role: tSensor ? tSensor.value : '',
            temp_min_enabled: tMinEn ? tMinEn.checked : false,
            temp_min_C:       tMinC ? parseFloat(tMinC.value) : 40,
            temp_min_duty:    tMinDuty ? Math.round(parseFloat(tMinDuty.value) * 255 / 100) : 178,
            temp_max_enabled: tMaxEn ? tMaxEn.checked : false,
            temp_max_C:       tMaxC ? parseFloat(tMaxC.value) : 60,
            temp_hysteresis_C: tHysC ? parseFloat(tHysC.value) : 2,
            auto_band_enabled:   tAutoEn  ? tAutoEn.checked : false,
            auto_band_min_C:     tAutoMin ? parseFloat(tAutoMin.value) : 40,
            auto_band_max_C:     tAutoMax ? parseFloat(tAutoMax.value) : 65,
            manual_band_enabled: tManEn  ? tManEn.checked  : false,
            manual_band_min_C:   tManMin ? parseFloat(tManMin.value) : 40,
            manual_band_max_C:   tManMax ? parseFloat(tManMax.value) : 65
        });
    });
    
    const phaseShift = document.getElementById('pwm_phase_shift');
    // Incluir também rated_load_w global para garantir sync no servidor
    const globalRatedLoadEl = document.getElementById('rated_load');
    const globalRatedLoad = globalRatedLoadEl ? parseFloat(globalRatedLoadEl.value) || 2000 : 2000;
    const payload = {
        pwm_phase_shift: phaseShift ? phaseShift.checked : true,
        pwm_rated_load_w: globalRatedLoad,
        pwm_channels: channels
    };
    
    fetch('/config', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json', 'X-SolarDiverter': '1' },
        body: JSON.stringify(payload)
    })
    .then(res => res.json())
    .then(data => {
        if (data.status === 'ok') {
            showToast('Canais PWM guardados!', 'success');
        } else {
            showToast('Erro ao guardar canais PWM', 'error');
        }
    })
    .catch(err => {
        console.error('Error saving PWM channels:', err);
        showToast('Erro de comunicação', 'error');
    });
}

// Initialize PWM channel toggles on page load
document.addEventListener('DOMContentLoaded', function() {
    setupPWMChannelToggles();
});

// Helper to add a sensor option if it doesn't exist in dropdown
function addSensorOptionIfMissing(selectEl, address) {
    if (!selectEl || !address) return;
    const addrLower = address.toLowerCase();
    // Check if option already exists (case-insensitive)
    for (let i = 0; i < selectEl.options.length; i++) {
        if (selectEl.options[i].value.toLowerCase() === addrLower) return; // Already exists
    }
    // Add the saved address as an option
    const opt = document.createElement('option');
    opt.value = address;
    opt.textContent = address + ' (Configurado)';
    selectEl.appendChild(opt);
    console.log('[SensorRestore] Added option:', address, 'to', selectEl.id);
}

// Set mode via button click
function setMode(mode) {
    lastModeChangeTime = Date.now();
    // Update radio buttons in Power Settings
    const pwmModeRadios = document.getElementsByName('pwm_mode');
    pwmModeRadios.forEach(radio => {
        if (parseInt(radio.value) === mode) radio.checked = true;
    });
    updateModeUI(mode);
    updateModeButtons(mode);
    saveConfig({ pwm_mode: mode }, false, false);
}

// Update mode button states and show/hide sliders in Status section
function updateModeButtons(mode) {
    const btnOff = document.getElementById('mode-btn-off');
    const btnAuto = document.getElementById('mode-btn-auto');
    const btnManual = document.getElementById('mode-btn-manual');
    
    // Power Settings sliders (for syncing values)
    const pwmManualDuty = document.getElementById('pwm_manual_duty');
    const pwmMaxDuty = document.getElementById('pwm_max_duty');
    
    // Remove all active classes (support both horizontal and vertical button styles)
    if (btnOff) btnOff.className = btnOff.className.includes('mode-btn-v') ? 'mode-btn-v' : 'mode-btn';
    if (btnAuto) btnAuto.className = btnAuto.className.includes('mode-btn-v') ? 'mode-btn-v' : 'mode-btn';
    if (btnManual) btnManual.className = btnManual.className.includes('mode-btn-v') ? 'mode-btn-v' : 'mode-btn';
    
    // Set active class
    if (mode === 0) { // OFF
        if (btnOff) btnOff.className += ' active-off';
    } else if (mode === 1) { // AUTO
        if (btnAuto) btnAuto.className += ' active-auto';
    } else if (mode === 2) { // MANUAL
        if (btnManual) btnManual.className += ' active-manual';
    }
}

// Restore sensor dropdown selections from saved config
function restoreSensorSelections(sensors) {
    if (!sensors) {
        console.log('[SensorRestore] No sensors config to restore');
        return;
    }
    console.log('[SensorRestore] Restoring sensors:', JSON.stringify(sensors));
    
    const waterEl = document.getElementById('sensor-water');
    const triacEl = document.getElementById('sensor-triac');
    const envEl = document.getElementById('sensor-env');
    const extraEl = document.getElementById('sensor-extra');
    const extra2El = document.getElementById('sensor-extra2');
    const extra3El = document.getElementById('sensor-extra3');
    const extra4El = document.getElementById('sensor-extra4');
    const extra5El = document.getElementById('sensor-extra5');
    const extraNameEl = document.getElementById('sensor-extra-name');
    const extra2NameEl = document.getElementById('sensor-extra2-name');
    const extra3NameEl = document.getElementById('sensor-extra3-name');
    const extra4NameEl = document.getElementById('sensor-extra4-name');
    const extra5NameEl = document.getElementById('sensor-extra5-name');
    const envNameEl    = document.getElementById('sensor-env-name');
    const triacMaxEl = document.getElementById('triac-max-temp');
    
    // Add saved addresses as options if they don't exist (fixes disappearing sensors on reload)
    if (sensors.water_id) addSensorOptionIfMissing(waterEl, sensors.water_id);
    if (sensors.triac_id) addSensorOptionIfMissing(triacEl, sensors.triac_id);
    if (sensors.env_id) addSensorOptionIfMissing(envEl, sensors.env_id);
    if (sensors.extra_id) addSensorOptionIfMissing(extraEl, sensors.extra_id);
    if (sensors.extra2_id) addSensorOptionIfMissing(extra2El, sensors.extra2_id);
    if (sensors.extra3_id) addSensorOptionIfMissing(extra3El, sensors.extra3_id);
    if (sensors.extra4_id) addSensorOptionIfMissing(extra4El, sensors.extra4_id);
    if (sensors.extra5_id) addSensorOptionIfMissing(extra5El, sensors.extra5_id);
    
    // Now set the values
    if (waterEl && sensors.water_id) {
        waterEl.value = sensors.water_id;
        console.log('[SensorRestore] Set water sensor to:', sensors.water_id, '- actual:', waterEl.value);
    }
    if (triacEl && sensors.triac_id) {
        triacEl.value = sensors.triac_id;
        console.log('[SensorRestore] Set triac sensor to:', sensors.triac_id, '- actual:', triacEl.value);
    }
    if (envEl && sensors.env_id) {
        envEl.value = sensors.env_id;
        console.log('[SensorRestore] Set env sensor to:', sensors.env_id, '- actual:', envEl.value);
    }
    if (extraEl && sensors.extra_id) {
        extraEl.value = sensors.extra_id;
        console.log('[SensorRestore] Set extra sensor to:', sensors.extra_id, '- actual:', extraEl.value);
    }
    if (extra2El && sensors.extra2_id) {
        extra2El.value = sensors.extra2_id;
    }
    if (extra3El && sensors.extra3_id) {
        extra3El.value = sensors.extra3_id;
    }
    if (extra4El && sensors.extra4_id) {
        extra4El.value = sensors.extra4_id;
    }
    if (extra5El && sensors.extra5_id) {
        extra5El.value = sensors.extra5_id;
    }
    if (extraNameEl && sensors.extra_name) {
        extraNameEl.value = sensors.extra_name;
    }
    if (extra2NameEl && sensors.extra2_name) {
        extra2NameEl.value = sensors.extra2_name;
    }
    if (extra3NameEl && sensors.extra3_name) {
        extra3NameEl.value = sensors.extra3_name;
    }
    if (extra4NameEl && sensors.extra4_name) {
        extra4NameEl.value = sensors.extra4_name;
    }
    if (extra5NameEl && sensors.extra5_name) {
        extra5NameEl.value = sensors.extra5_name;
    }
    if (envNameEl && sensors.env_name) {
        envNameEl.value = sensors.env_name;
    }
    if (triacMaxEl && sensors.triac_max_temp !== undefined) {
        triacMaxEl.value = sensors.triac_max_temp;
    }

    // Auto-expand extra sensor configs based on which extras are populated
    // Find highest extra slot used (1..5) — show dropdowns up to that level
    let extraCount = 0;
    if (sensors.extra_id   && sensors.extra_id.length   > 0) extraCount = Math.max(extraCount, 1);
    if (sensors.extra2_id  && sensors.extra2_id.length  > 0) extraCount = Math.max(extraCount, 2);
    if (sensors.extra3_id  && sensors.extra3_id.length  > 0) extraCount = Math.max(extraCount, 3);
    if (sensors.extra4_id  && sensors.extra4_id.length  > 0) extraCount = Math.max(extraCount, 4);
    if (sensors.extra5_id  && sensors.extra5_id.length  > 0) extraCount = Math.max(extraCount, 5);
    const extraSelect = document.getElementById('sensor-extra-select');
    if (extraSelect) {
        extraSelect.value = String(extraCount);
        if (typeof showExtraSensorConfig === 'function') showExtraSensorConfig();
    }

    // Update channel sensor role dropdown labels with custom names
    if (typeof updateChannelSensorLabels === 'function') updateChannelSensorLabels();

    // Show/hide min temp safety section based on water sensor
    updateMinTempSectionVisibility();
}

// Always show min temp safety section; show/hide the "no sensor" warning inside it
function updateMinTempSectionVisibility() {
    const waterEl = document.getElementById('sensor-water');
    const hasWater = waterEl && waterEl.value && waterEl.value !== '' && waterEl.value !== 'none';

    // Min temp safety
    const section = document.getElementById('min-temp-safety-section');
    if (section) section.style.display = 'block';
    const warn = document.getElementById('min-temp-no-sensor-warn');
    if (warn) warn.style.display = hasWater ? 'none' : 'block';
    const checkbox = document.getElementById('min_temp_enabled');
    if (checkbox) {
        checkbox.disabled = !hasWater;
        if (!hasWater) checkbox.checked = false;
    }

    // Temperature band control
    const bandWarn = document.getElementById('temp-band-no-sensor-warn');
    if (bandWarn) bandWarn.style.display = hasWater ? 'none' : 'block';
    ['auto_temp_band_enabled', 'manual_temp_band_enabled'].forEach(id => {
        const cb = document.getElementById(id);
        if (cb) {
            cb.disabled = !hasWater;
            if (!hasWater) cb.checked = false;
        }
    });

    // Thermal protection (Triac sensor)
    const triacSensorEl = document.getElementById('sensor-triac');
    const hasTriac = triacSensorEl && triacSensorEl.value && triacSensorEl.value !== '' && triacSensorEl.value !== 'none';
    const thermalWarn = document.getElementById('thermal-no-sensor-warn');
    if (thermalWarn) thermalWarn.style.display = hasTriac ? 'none' : 'block';
    const triacTempInput = document.getElementById('triac-max-temp');
    if (triacTempInput) triacTempInput.disabled = !hasTriac;
}

// Update sensor role dropdowns in channels with custom sensor names
function updateChannelSensorLabels() {
    // Get custom sensor names
    const extraName = document.getElementById('sensor-extra-name')?.value || 'Extra';
    const extra2Name = document.getElementById('sensor-extra2-name')?.value || 'Extra 2';
    const extra3Name = document.getElementById('sensor-extra3-name')?.value || 'Extra 3';
    const extra4Name = document.getElementById('sensor-extra4-name')?.value || 'Extra 4';
    const extra5Name = document.getElementById('sensor-extra5-name')?.value || 'Extra 5';
    
    // Update all 4 channel sensor role dropdowns
    document.querySelectorAll('.ch-temp-sensor').forEach(select => {
        // Find options by value and update their text
        const optExtra = select.querySelector('option[value="extra"]');
        const optExtra2 = select.querySelector('option[value="extra2"]');
        const optExtra3 = select.querySelector('option[value="extra3"]');
        const optExtra4 = select.querySelector('option[value="extra4"]');
        const optExtra5 = select.querySelector('option[value="extra5"]');
        
        if (optExtra) optExtra.textContent = extraName;
        if (optExtra2) optExtra2.textContent = extra2Name;
        if (optExtra3) optExtra3.textContent = extra3Name;
        if (optExtra4) optExtra4.textContent = extra4Name;
        if (optExtra5) optExtra5.textContent = extra5Name;
    });
}

// Restore inverter brand/model selection from saved profile_id
function restoreInverterSelection(profileId) {
    if (!inverterProfiles || !profileId) return;
    
    isRestoringFromConfig = true;  // Set flag before restore
    
    // Find the brand and model that matches the profile_id
    for (const brand of inverterProfiles.brands) {
        for (const model of brand.models) {
            if (model.id === profileId) {
                // Set brand dropdown
                const brandSelect = document.getElementById('inverter_brand');
                brandSelect.value = brand.id;
                onBrandChange(); // Populate model dropdown
                
                // Set model dropdown
                const modelSelect = document.getElementById('inverter_model');
                modelSelect.value = model.id;
                onModelChange(true); // Apply presets but skip modbus_id default
                
                isRestoringFromConfig = false;  // Clear flag after restore
                return;
            }
        }
    }
    
    isRestoringFromConfig = false;  // Clear flag if not found
}

// ============================================================
// PV SECONDARY SOURCES (PRO) - up to 2 additional PV readers
// ============================================================
function populatePvBrandDropdown(slot) {
    const sel = document.getElementById(`pv${slot}_inverter_brand`);
    if (!sel || !inverterProfiles) return;
    sel.innerHTML = '<option value="">-- Selecionar --</option>';
    inverterProfiles.brands.forEach(b => {
        const opt = document.createElement('option');
        opt.value = b.id;
        opt.textContent = `${b.icon || ''} ${b.name}`;
        sel.appendChild(opt);
    });
}

function onPvBrandChange(slot) {
    const brandSel = document.getElementById(`pv${slot}_inverter_brand`);
    const modelSel = document.getElementById(`pv${slot}_inverter_model`);
    if (!brandSel || !modelSel) return;
    modelSel.innerHTML = '<option value="">-- Selecione a marca primeiro --</option>';
    const brand = inverterProfiles?.brands.find(b => b.id === brandSel.value);
    if (!brand) return;
    brand.models.forEach(m => {
        const opt = document.createElement('option');
        opt.value = m.id;
        let label = m.name;
        if (!m.tested) label = `⚠️ ${label}`;
        opt.textContent = label;
        modelSel.appendChild(opt);
    });
}

function onPvModelChange(slot) {
    const brandSel = document.getElementById(`pv${slot}_inverter_brand`);
    const modelSel = document.getElementById(`pv${slot}_inverter_model`);
    const brand = inverterProfiles?.brands.find(b => b.id === brandSel?.value);
    if (!brand) return;
    const model = brand.models.find(m => m.id === modelSel?.value);
    if (!model) return;

    document.getElementById(`pv${slot}_source_type`).value = model.type;
    document.getElementById(`pv${slot}_source_profile_id`).value = model.id;

    const isModbus = model.type && (model.type.indexOf('modbus') >= 0 || model.type === 'goodwe_tcp' || model.type === 'huawei_sun2000' || model.type === 'sungrow_tcp' || model.type === 'sigenergy_tcp');
    const isHttp = model.type && model.type.indexOf('http') >= 0;
    const needsAuth = AUTH_REQUIRED_TYPES.includes(model.type);
    const needsId = isModbus;
    const showAdv = (model.type === 'modbus_universal' || model.type === 'modbus_tcp_generic' || model.type === 'modbus_rtu_generic' || model.type === 'modbus_universal_tcp' || model.type === 'modbus_universal_rtu');

    const portGroup = document.getElementById(`pv${slot}-group-source-port`);
    if (portGroup) portGroup.style.display = (isModbus || model.show_port) ? 'block' : 'none';
    document.getElementById(`pv${slot}-group-source-id`).style.display = needsId ? 'block' : 'none';
    document.getElementById(`pv${slot}-group-source-auth`).style.display = needsAuth ? 'block' : 'none';
    document.getElementById(`pv${slot}-group-modbus-advanced`).style.display = showAdv ? 'block' : 'none';

    // Apply default port if model defines it
    if (model.default_port) {
        document.getElementById(`pv${slot}_source_port`).value = model.default_port;
    } else if (isHttp) {
        document.getElementById(`pv${slot}_source_port`).value = 80;
    } else if (isModbus) {
        document.getElementById(`pv${slot}_source_port`).value = 502;
    }
}

function restorePvInverterSelection(slot, profileId) {
    if (!inverterProfiles || !profileId) return;
    for (const brand of inverterProfiles.brands) {
        for (const model of brand.models) {
            if (model.id === profileId) {
                const brandSel = document.getElementById(`pv${slot}_inverter_brand`);
                const modelSel = document.getElementById(`pv${slot}_inverter_model`);
                if (brandSel) brandSel.value = brand.id;
                onPvBrandChange(slot);
                if (modelSel) modelSel.value = model.id;
                onPvModelChange(slot);
                return;
            }
        }
    }
}

function populatePvFormFields(slot, src) {
    if (!src) return;
    const setVal = (id, v) => { const el = document.getElementById(id); if (el && v !== undefined && v !== null) el.value = v; };
    const setChk = (id, v) => { const el = document.getElementById(id); if (el) el.checked = !!v; };
    
    // Basic fields
    if (src.type) setVal(`pv${slot}_source_type`, src.type);
    if (src.profile_id) setVal(`pv${slot}_source_profile_id`, src.profile_id);
    setVal(`pv${slot}_source_ip`, src.ip);
    setVal(`pv${slot}_source_port`, src.port);
    setVal(`pv${slot}_modbus_id`, src.modbus_id);
    
    // Auth fields
    setVal(`pv${slot}_source_username`, src.username);
    // Don't populate password (security)
    
    // Modbus register fields
    setVal(`pv${slot}_grid_reg`, src.grid_reg);
    setVal(`pv${slot}_pv_reg`, src.pv_reg);
    setVal(`pv${slot}_soc_reg`, src.soc_reg);
    setVal(`pv${slot}_batt_power_reg`, src.batt_power_reg);
    setVal(`pv${slot}_scale_factor`, src.scale_factor);
    
    // Phase config
    setVal(`pv${slot}_phase_count`, src.phase_count);
    setVal(`pv${slot}_grid_reg_l2`, src.grid_reg_l2);
    setVal(`pv${slot}_grid_reg_l3`, src.grid_reg_l3);
    setVal(`pv${slot}_load_reg`, src.load_reg);
    setVal(`pv${slot}_load_reg_l2`, src.load_reg_l2);
    setVal(`pv${slot}_load_reg_l3`, src.load_reg_l3);
    
    // RTU config
    setChk(`pv${slot}_is_rtu_over_tcp`, src.is_rtu_over_tcp);
    setVal(`pv${slot}_rx_pin`, src.rx_pin);
    setVal(`pv${slot}_tx_pin`, src.tx_pin);
    setVal(`pv${slot}_de_pin`, src.de_pin);
    
    // MQTT config
    setVal(`pv${slot}_mqtt_broker`, src.mqtt_broker);
    setVal(`pv${slot}_mqtt_port`, src.mqtt_port);
    setVal(`pv${slot}_mqtt_user`, src.mqtt_user);
    // Don't populate mqtt_pass (security)
    setVal(`pv${slot}_mqtt_topic_grid`, src.mqtt_topic_grid);
    setVal(`pv${slot}_mqtt_topic_solar`, src.mqtt_topic_solar);
    setVal(`pv${slot}_mqtt_topic_battery`, src.mqtt_topic_battery);
    setVal(`pv${slot}_mqtt_topic_soc`, src.mqtt_topic_soc);
    
    // Modbus options
    setChk(`pv${slot}_use_input_registers`, src.use_input_registers);
    setChk(`pv${slot}_use_32bit_registers`, src.use_32bit_registers !== false);
    setChk(`pv${slot}_swap_words`, src.swap_words);
    setChk(`pv${slot}_soc_scale_10`, src.soc_scale_10);
    setChk(`pv${slot}_invert_battery_sign`, src.invert_battery_sign);
}

function buildPvSourcePayload(slot) {
    const enabled = document.getElementById(`source_pv${slot}_enabled`)?.checked || false;
    const type = document.getElementById(`pv${slot}_source_type`)?.value || 'simulated';
    const profile_id = document.getElementById(`pv${slot}_source_profile_id`)?.value || '';
    const includeCreds = AUTH_REQUIRED_TYPES.includes(type);
    const pwField = document.getElementById(`pv${slot}_source_password`);
    const pw = pwField ? pwField.value : '';
    
    // Helper to get value from form field (returns undefined if field doesn't exist)
    const getVal = (id, parser = (v) => v) => {
        const el = document.getElementById(id);
        if (!el) return undefined;
        const val = el.value;
        if (val === '' || val === null || val === undefined) return undefined;
        return parser(val);
    };
    const getChk = (id) => {
        const el = document.getElementById(id);
        return el ? el.checked : undefined;
    };
    
    const payload = {};
    payload[`source_pv${slot}_enabled`] = enabled;
    payload[`source_pv${slot}`] = {
        // Basic fields
        type: type,
        profile_id: profile_id,
        ip: getVal(`pv${slot}_source_ip`) || '',
        port: getVal(`pv${slot}_source_port`, parseInt) || 502,
        modbus_id: getVal(`pv${slot}_modbus_id`, parseInt) || 1,
        
        // Auth fields
        username: includeCreds ? (getVal(`pv${slot}_source_username`) || '') : '',
        // Send password only if user typed something (non-empty), otherwise let backend keep current
        password: (includeCreds && pw && pw.length > 0) ? pw : '********',
        
        // Modbus register fields
        grid_reg: getVal(`pv${slot}_grid_reg`, parseInt) || 0,
        pv_reg: getVal(`pv${slot}_pv_reg`, parseInt) || 0,
        soc_reg: getVal(`pv${slot}_soc_reg`, parseInt) || 0,
        batt_power_reg: getVal(`pv${slot}_batt_power_reg`, parseInt) || 0,
        scale_factor: getVal(`pv${slot}_scale_factor`, parseFloat) || 1.0,
        
        // Phase config
        phase_count: getVal(`pv${slot}_phase_count`, parseInt) || 1,
        grid_reg_l2: getVal(`pv${slot}_grid_reg_l2`, parseInt) || 0,
        grid_reg_l3: getVal(`pv${slot}_grid_reg_l3`, parseInt) || 0,
        load_reg: getVal(`pv${slot}_load_reg`, parseInt) || 0,
        load_reg_l2: getVal(`pv${slot}_load_reg_l2`, parseInt) || 0,
        load_reg_l3: getVal(`pv${slot}_load_reg_l3`, parseInt) || 0,
        
        // RTU config
        is_rtu_over_tcp: getChk(`pv${slot}_is_rtu_over_tcp`) || false,
        rx_pin: getVal(`pv${slot}_rx_pin`, parseInt) || 16,
        tx_pin: getVal(`pv${slot}_tx_pin`, parseInt) || 17,
        de_pin: getVal(`pv${slot}_de_pin`, parseInt) || -1,
        
        // MQTT config
        mqtt_broker: getVal(`pv${slot}_mqtt_broker`) || '',
        mqtt_port: getVal(`pv${slot}_mqtt_port`, parseInt) || 1883,
        mqtt_user: getVal(`pv${slot}_mqtt_user`) || '',
        mqtt_pass: getVal(`pv${slot}_mqtt_pass`) || '',
        mqtt_topic_grid: getVal(`pv${slot}_mqtt_topic_grid`) || '',
        mqtt_topic_solar: getVal(`pv${slot}_mqtt_topic_solar`) || '',
        mqtt_topic_battery: getVal(`pv${slot}_mqtt_topic_battery`) || '',
        mqtt_topic_soc: getVal(`pv${slot}_mqtt_topic_soc`) || '',
        
        // Modbus options
        use_input_registers: getChk(`pv${slot}_use_input_registers`) || false,
        use_32bit_registers: getChk(`pv${slot}_use_32bit_registers`) !== false,
        swap_words: getChk(`pv${slot}_swap_words`) || false,
        soc_scale_10: getChk(`pv${slot}_soc_scale_10`) || false,
        invert_battery_sign: getChk(`pv${slot}_invert_battery_sign`) || false
    };
    return payload;
}

// --- AC Battery source helpers ---

// Presets por tipo (registos verificados em ViperRNMC/marstek_venus_modbus;
// Anker SOLIX conforme ffunes/Omnibattery — apenas referência de registos)
const BATTERY_AC_PRESETS = {
    marstek_venus_v3: {
        hint: 'Venus E v3: porta Ethernet integrada, ligação direta ao router. SOC 34002 (÷10) · Potência 30001 (int16).',
        soc: 34002, pwr: 30001, scale: 'div10', width: '16', fc4: false, swap: false, invert: false
    },
    marstek_venus_v2: {
        hint: 'Venus E v1/v2: requer conversor RS485→TCP (ex: Elfin-EW11). SOC 32104 (×1) · Potência 32102 (int32).',
        soc: 32104, pwr: 32102, scale: 'x1', width: '32', fc4: false, swap: false, invert: false
    },
    marstek_venus_a: {
        hint: 'Venus A: Ethernet nativa ou conversor RS485→TCP. SOC 34002 (÷10) · Potência 30001 (int16).',
        soc: 34002, pwr: 30001, scale: 'div10', width: '16', fc4: false, swap: false, invert: false
    },
    marstek_venus_d: {
        hint: 'Venus D: Ethernet nativa ou conversor RS485→TCP. SOC 34002 (÷10) · Potência 30001 (int16).',
        soc: 34002, pwr: 30001, scale: 'div10', width: '16', fc4: false, swap: false, invert: false
    },
    anker_solix: {
        hint: 'Anker SOLIX: ative "Third-Party Control" e Modbus TCP na app Anker. Só 1 cliente Modbus de cada vez. SOC 10014 (×1, FC4) · Potência 10008 (int32, FC4, sinal invertido).',
        soc: 10014, pwr: 10008, scale: 'x1', width: '32', fc4: true, swap: false, invert: true
    },
    zendure_http: {
        hint: 'Zendure SolarFlow: API HTTP local na rede WiFi (GET /properties/report). Mantenha o HEMS desativado na app Zendure. SOC electricLevel · potência packInput−outputPack (+ = carga).',
        port: 80, http: true
    }
};

function onBatteryAcTypeChange() {
    const type = document.getElementById('battery_ac_type')?.value || '';
    const preset = BATTERY_AC_PRESETS[type];
    if (!preset) return;
    const hint = document.getElementById('battery_ac_type_hint');
    if (hint) hint.textContent = preset.hint;
    // Porta por omissão do preset (Zendure HTTP = 80, Modbus = 502)
    if (preset.port) {
        const portEl = document.getElementById('battery_ac_port');
        if (portEl) portEl.value = preset.port;
    }
    // Campos Modbus visíveis apenas para baterias Modbus TCP
    const modbusFields = document.getElementById('battery-ac-modbus-fields');
    if (modbusFields) modbusFields.style.display = preset.http ? 'none' : '';
    if (preset.http) return;
    const socReg = document.getElementById('battery_ac_soc_reg');
    if (socReg) socReg.value = preset.soc;
    const pwrReg = document.getElementById('battery_ac_power_reg');
    if (pwrReg) pwrReg.value = preset.pwr;
    const scale = document.getElementById('battery_ac_soc_scale');
    if (scale) scale.value = preset.scale;
    const width = document.getElementById('battery_ac_power_width');
    if (width) width.value = preset.width;
    const fc4 = document.getElementById('battery_ac_use_input');
    if (fc4) fc4.checked = preset.fc4;
    const swap = document.getElementById('battery_ac_swap_words');
    if (swap) swap.checked = preset.swap;
    const inv = document.getElementById('battery_ac_invert_sign');
    if (inv) inv.checked = preset.invert;
}

function toggleBatteryAcFields() {
    const chk = document.getElementById('source_battery_enabled');
    const fields = document.getElementById('battery-ac-fields');
    if (fields) fields.style.display = (chk && chk.checked) ? '' : 'none';
}

function buildBatteryAcPayload() {
    const enabled  = document.getElementById('source_battery_enabled')?.checked || false;
    const type     = document.getElementById('battery_ac_type')?.value || 'marstek_venus_v3';
    const ip       = document.getElementById('battery_ac_ip')?.value || '';
    const port     = parseInt(document.getElementById('battery_ac_port')?.value) || 502;
    const slave_id = parseInt(document.getElementById('battery_ac_modbus_id')?.value) || 1;
    const soc_reg  = parseInt(document.getElementById('battery_ac_soc_reg')?.value) || 0;
    const pwr_reg  = parseInt(document.getElementById('battery_ac_power_reg')?.value) || 0;
    return {
        source_battery_enabled: enabled,
        source_battery: {
            type, ip, port,
            modbus_id: slave_id,
            profile_id: 'ac_battery_v2',
            soc_reg,
            batt_power_reg: pwr_reg,
            soc_scale_10: document.getElementById('battery_ac_soc_scale')?.value !== 'x1',
            use_32bit_registers: document.getElementById('battery_ac_power_width')?.value === '32',
            use_input_registers: document.getElementById('battery_ac_use_input')?.checked || false,
            swap_words: document.getElementById('battery_ac_swap_words')?.checked || false,
            invert_battery_sign: document.getElementById('battery_ac_invert_sign')?.checked || false
        }
    };
}

function populateBatteryAcForm(data) {
    const chk = document.getElementById('source_battery_enabled');
    if (chk) { chk.checked = !!data.source_battery_enabled; toggleBatteryAcFields(); }
    const b = data.source_battery;
    if (!b) return;
    const typeEl = document.getElementById('battery_ac_type');
    if (typeEl && b.type) typeEl.value = b.type;
    // Visibilidade dos campos Modbus conforme o tipo (HTTP esconde-os)
    const modbusFields = document.getElementById('battery-ac-modbus-fields');
    if (modbusFields) modbusFields.style.display = (b.type === 'zendure_http') ? 'none' : '';
    const ipEl = document.getElementById('battery_ac_ip');
    if (ipEl && b.ip) ipEl.value = b.ip;
    const portEl = document.getElementById('battery_ac_port');
    if (portEl && b.port) portEl.value = b.port;
    const slaveEl = document.getElementById('battery_ac_modbus_id');
    if (slaveEl && b.modbus_id) slaveEl.value = b.modbus_id;
    const socRegEl = document.getElementById('battery_ac_soc_reg');
    if (socRegEl && b.soc_reg) socRegEl.value = b.soc_reg;
    const pwrRegEl = document.getElementById('battery_ac_power_reg');
    if (pwrRegEl && b.batt_power_reg) pwrRegEl.value = b.batt_power_reg;
    // Campos avançados (ausentes em configs antigas → comportamento legado)
    const scaleEl = document.getElementById('battery_ac_soc_scale');
    if (scaleEl) scaleEl.value = (b.soc_scale_10 === false) ? 'x1' : 'div10';
    const widthEl = document.getElementById('battery_ac_power_width');
    if (widthEl) widthEl.value = (b.use_32bit_registers === true) ? '32' : '16';
    const fc4El = document.getElementById('battery_ac_use_input');
    if (fc4El) fc4El.checked = !!b.use_input_registers;
    const swapEl = document.getElementById('battery_ac_swap_words');
    if (swapEl) swapEl.checked = !!b.swap_words;
    const invEl = document.getElementById('battery_ac_invert_sign');
    if (invEl) invEl.checked = !!b.invert_battery_sign;
}

function updateBatteryAcStatus(data) {
    if (!data.source_battery_enabled) return;
    const statusDiv = document.getElementById('battery-ac-status');
    const batt = data.source_battery_status;
    if (!batt || !statusDiv) return;
    statusDiv.style.display = '';
    const socEl   = document.getElementById('battery-ac-soc');
    const pwrEl   = document.getElementById('battery-ac-power');
    const connEl  = document.getElementById('battery-ac-conn');
    if (socEl) socEl.textContent = batt.soc != null ? batt.soc.toFixed(1) : '--';
    if (pwrEl) pwrEl.textContent = batt.power_w != null ? Math.round(batt.power_w) : '--';
    if (connEl) {
        connEl.textContent = batt.error ? '⚠️ Sem ligação' : '✅ Online';
        connEl.style.color = batt.error ? 'var(--danger)' : 'var(--ok)';
    }
}

// ── Load Meter (PRO) ────────────────────────────────────────────────────────
function populateLoadMeterForm(data) {
    const chk = document.getElementById('load_meter_enabled');
    if (chk) {
        chk.checked = !!data.load_meter_enabled;
        const fields = document.getElementById('load-meter-fields');
        if (fields) fields.style.display = chk.checked ? '' : 'none';
    }
    const ipEl = document.getElementById('load_meter_ip');
    if (ipEl && data.load_meter_ip) ipEl.value = data.load_meter_ip;
    const userEl = document.getElementById('load_meter_username');
    if (userEl && data.load_meter_username) userEl.value = data.load_meter_username;
    const pwEl = document.getElementById('load_meter_password');
    if (pwEl && data.load_meter_password) pwEl.value = data.load_meter_password;
}

function updateLoadMeterStatus(data) {
    const liveDiv = document.getElementById('load-meter-live');
    if (!liveDiv) return;
    if (data.load_meter_enabled && data.load_power_from_meter) {
        liveDiv.style.display = '';
        const pwEl = document.getElementById('load-meter-power');
        if (pwEl && data.load_power != null) pwEl.textContent = Math.round(data.load_power);
    } else {
        liveDiv.style.display = 'none';
    }
}
// ────────────────────────────────────────────────────────────────────────────

function addOptionAndSelect(elementId, value) {
    const sel = document.getElementById(elementId);
    if (!sel) return;
    // Check if exists
    let exists = false;
    for(let i=0; i<sel.options.length; i++) {
        if(sel.options[i].value === value) {
            exists = true;
            break;
        }
    }
    if (!exists) {
        const opt = document.createElement('option');
        opt.value = value;
        opt.textContent = value + " (Saved)";
        sel.appendChild(opt);
    }
    sel.value = value;
}

function updateModeUI(mode) {
    const manualDiv = document.getElementById('manual-control');
    const autoDiv = document.getElementById('auto-limit');
    // Both sliders always visible; highlight the active one
    if (mode == 2) { // MANUAL
        manualDiv.classList.remove('slider-inactive');
        manualDiv.classList.add('slider-active');
        autoDiv.classList.remove('slider-active');
        autoDiv.classList.add('slider-inactive');
    } else if (mode == 1) { // AUTO
        manualDiv.classList.remove('slider-active');
        manualDiv.classList.add('slider-inactive');
        autoDiv.classList.remove('slider-inactive');
        autoDiv.classList.add('slider-active');
    } else { // OFF
        manualDiv.classList.remove('slider-active');
        manualDiv.classList.add('slider-inactive');
        autoDiv.classList.remove('slider-active');
        autoDiv.classList.add('slider-inactive');
    }
}

function saveConfig(formDataObject, restartAfterSave = false, showPopup = false) {
    // Inicializar objeto se não passado (chamada direta do botão)
    if (!formDataObject) formDataObject = {};
    if (restartAfterSave) {
        formDataObject.restart_after_save = true;
    }

    // Se passarmos um objeto vazio, precisamos de recolher os dados do formulário ativo ou do estado global
    // Para simplificar, garantimos que campos críticos como o modo de PWM são sempre incluídos
    // MAS só se não foram já passados explicitamente (ex: setMode passa pwm_mode diretamente)
    if (formDataObject.pwm_mode === undefined) {
        const mode = document.querySelector('input[name="pwm_mode"]:checked')?.value;
        if (mode !== undefined) formDataObject.pwm_mode = parseInt(mode);
    }
    
    // Bundling do 'source' modular se os campos estiverem presentes no formDataObject
    // Nota: os nomes dos inputs no index.html são 'type', 'ip', etc.
    if (formDataObject.type) {
        const includeCreds = AUTH_REQUIRED_TYPES.includes(formDataObject.type);
        const sourceUser = includeCreds ? (formDataObject.source_username || '') : '';
        const sourcePass = includeCreds ? (formDataObject.source_password || '') : '';
        formDataObject.source = {
            type: formDataObject.type,
            profile_id: formDataObject.profile_id || '',
            ip: formDataObject.ip,
            port: parseInt(formDataObject.port) || 502,
            modbus_id: parseInt(formDataObject.modbus_id) || 1,
            // Advanced Generic Modbus
            grid_reg: parseInt(formDataObject.grid_reg) || 0,
            pv_reg: parseInt(formDataObject.pv_reg) || 0,
            soc_reg: parseInt(formDataObject.soc_reg) || 0,
            batt_power_reg: parseInt(formDataObject.batt_power_reg) || 0,
            scale_factor: parseFloat(formDataObject.scale_factor) || 1.0,
            username: sourceUser,
            password: sourcePass,
            invert_battery_sign: document.getElementById('invert_battery_sign')?.checked || false,
            use_input_registers: document.getElementById('use_input_registers')?.checked || false,
            use_32bit_registers: document.getElementById('use_32bit_registers')?.checked !== false,
            swap_words: document.getElementById('swap_words')?.checked || false,
            soc_scale_10: document.getElementById('soc_scale_10')?.checked !== false,
            // Solarman V5 (logger WiFi, porta 8899)
            use_solarman_v5: document.getElementById('use_solarman_v5')?.checked || false,
            logger_sn: parseInt(document.getElementById('logger_sn')?.value) || 0,
            // GoodWe SEMS Cloud
            sems_plant_id: formDataObject.sems_plant_id || '',
            // Phase / load registers
            phase_count: parseInt(formDataObject.phase_count) || 1,
            load_reg: parseInt(formDataObject.load_reg) || 0,
            grid_reg_l2: 0,
            grid_reg_l3: 0,
            load_reg_l2: 0,
            load_reg_l3: 0
        };
        // MQTT source extras (only meaningful for type=mqtt_source, but always sent so backend can persist)
        const srcMqttPass = document.getElementById('src_mqtt_pass')?.value || '';
        formDataObject.source.mqtt_broker = document.getElementById('src_mqtt_broker')?.value || '';
        formDataObject.source.mqtt_port = parseInt(document.getElementById('src_mqtt_port')?.value) || 1883;
        formDataObject.source.mqtt_user = document.getElementById('src_mqtt_user')?.value || '';
        if (srcMqttPass) formDataObject.source.mqtt_pass = srcMqttPass; // só envia se preenchida (preserva existente)
        formDataObject.source.mqtt_topic_grid = document.getElementById('src_mqtt_topic_grid')?.value || '';
        formDataObject.source.mqtt_topic_solar = document.getElementById('src_mqtt_topic_solar')?.value || '';
        formDataObject.source.mqtt_topic_battery = document.getElementById('src_mqtt_topic_battery')?.value || '';
        formDataObject.source.mqtt_topic_soc = document.getElementById('src_mqtt_topic_soc')?.value || '';
        // Auto-fill L2/L3 regs from selected profile when 3-phase
        if (formDataObject.source.phase_count >= 3 && window._currentPhaseModel && window._currentPhaseModel.registers_3phase) {
            const r3 = window._currentPhaseModel.registers_3phase;
            formDataObject.source.grid_reg_l2 = r3.grid_l2 || 0;
            formDataObject.source.grid_reg_l3 = r3.grid_l3 || 0;
            formDataObject.source.load_reg_l2 = r3.load_l2 || 0;
            formDataObject.source.load_reg_l3 = r3.load_l3 || 0;
        }
        // Remove campos flat
        delete formDataObject.type;
        delete formDataObject.profile_id;
        delete formDataObject.ip;
        delete formDataObject.port;
        delete formDataObject.modbus_id;
        delete formDataObject.grid_reg;
        delete formDataObject.pv_reg;
        delete formDataObject.soc_reg;
        delete formDataObject.batt_power_reg;
        delete formDataObject.scale_factor;
        delete formDataObject.source_username;
        delete formDataObject.source_password;
        delete formDataObject.sems_plant_id;
        delete formDataObject.phase_count;
        delete formDataObject.load_reg;
    }

    // Bundle Schedules only when explicitly saving system config (not simple mode/duty changes)
    if (document.getElementById('sched_0_start_h') && formDataObject._includeSchedules) { 
        delete formDataObject._includeSchedules;
        // Only bundle if elements exist (e.g. system config call)
        // Or check if keys exist in formDataObject if passed from generic submit
        formDataObject.schedules = [];
        for(let i=0; i<4; i++) {
            // Checkbox handling: if from FormData, it's 'on' or undefined.
            // If we are reading directly from DOM, we use .checked.
            // But formDataObject usually comes from generic submit which uses FormData.
            // FormData only includes checkbox if checked.
            
            // To be safe, we read the DOM directly for the system config page as it is complex
            const enabledEl = document.getElementById(`sched_${i}_enabled`);
            const enabled = enabledEl ? enabledEl.checked : false;

            const startH = document.getElementById(`sched_${i}_start_h`)?.value || 0;
            const startM = document.getElementById(`sched_${i}_start_m`)?.value || 0;
            const endH = document.getElementById(`sched_${i}_end_h`)?.value || 0;
            const endM = document.getElementById(`sched_${i}_end_m`)?.value || 0;
            
            const pwmPct = document.getElementById(`sched_${i}_pwm`)?.value || 70;
            const tMin = document.getElementById(`sched_${i}_tmin`)?.value || 45.0;
            const tMax = document.getElementById(`sched_${i}_tmax`)?.value || 60.0;
            
            // use_temp_sensor checkbox
            const useTempEl = document.getElementById(`sched_${i}_use_temp`);
            const useTemp = useTempEl ? useTempEl.checked : true;

            // use_auto_on_tmax checkbox
            const useAutoTmaxEl = document.getElementById(`sched_${i}_use_auto_tmax`);
            const useAutoTmax = useAutoTmaxEl ? useAutoTmaxEl.checked : false;

            // channel_id selector
            const chSelEl = document.getElementById(`sched_${i}_channel`);
            const channelId = chSelEl ? parseInt(chSelEl.value) : 0;

            // Build days bitmask from checkboxes (bit0=Dom, bit1=Seg, ..., bit6=Sab)
            let days = 0;
            for (let d = 0; d < 7; d++) {
                const dayEl = document.getElementById(`sched_${i}_d${d}`);
                if (dayEl && dayEl.checked) {
                    days |= (1 << d);
                }
            }

            // Convert % to 0-255
            const pwmVal = Math.round((parseInt(pwmPct) * 255) / 100);

            formDataObject.schedules.push({
                enabled: enabled,
                start_hour: parseInt(startH),
                start_min: parseInt(startM),
                end_hour: parseInt(endH),
                end_min: parseInt(endM),
                pwm_duty: pwmVal,
                temp_min: parseFloat(tMin),
                temp_max: parseFloat(tMax),
                days: days,
                use_temp_sensor: useTemp,
                use_auto_on_tmax: useAutoTmax,
                channel_id: channelId
            });
            
            // Clean up flat keys if they exist
            delete formDataObject[`sched_${i}_enabled`];
            delete formDataObject[`sched_${i}_start_h`];
            // ... (optional, backend ignores extra keys usually)
        }
    }

    // Sliders
    const manual = document.getElementById('pwm_manual_duty')?.value;
    if (manual !== undefined) formDataObject.pwm_manual_duty = parseInt(manual);
    
    const max = document.getElementById('pwm_max_duty')?.value;
    if (max !== undefined) formDataObject.pwm_max_duty = parseInt(max);

    // Bundle Sensors - only if at least one sensor has a value (to avoid overwriting saved config with empty values)
    const s_water = document.getElementById('sensor-water')?.value;
    const s_triac = document.getElementById('sensor-triac')?.value;
    const s_env = document.getElementById('sensor-env')?.value;
    const s_extra = document.getElementById('sensor-extra')?.value;
    const s_onewire_pin = document.getElementById('onewire-pin')?.value;
    const s_extra_name = document.getElementById('sensor-extra-name')?.value;
    const s_extra2 = document.getElementById('sensor-extra2')?.value;
    const s_extra2_name = document.getElementById('sensor-extra2-name')?.value;
    const s_extra3 = document.getElementById('sensor-extra3')?.value;
    const s_extra3_name = document.getElementById('sensor-extra3-name')?.value;
    const s_extra4 = document.getElementById('sensor-extra4')?.value;
    const s_extra4_name = document.getElementById('sensor-extra4-name')?.value;
    const s_extra5 = document.getElementById('sensor-extra5')?.value;
    const s_extra5_name = document.getElementById('sensor-extra5-name')?.value;
    const s_env_name    = document.getElementById('sensor-env-name')?.value;
    const s_max_t = document.getElementById('triac-max-temp')?.value;

    // Only bundle sensors if at least one sensor ID is set (non-empty string)
    // This prevents overwriting saved sensor configs when saving from other tabs
    const hasSensorConfig = (s_water && s_water.length > 0) || 
                            (s_triac && s_triac.length > 0) || 
                            (s_env && s_env.length > 0) || 
                            (s_extra && s_extra.length > 0) ||
                            (s_extra2 && s_extra2.length > 0) ||
                            (s_extra3 && s_extra3.length > 0) ||
                            (s_extra4 && s_extra4.length > 0) ||
                            (s_extra5 && s_extra5.length > 0);
    // Always send one_wire_pin and triac_max_temp so pin selection is always persisted
    formDataObject.sensors = {
        one_wire_pin: parseInt(s_onewire_pin) || 2,
        triac_max_temp: parseFloat(s_max_t) || 65.0
    };
    // Only add sensor IDs when at least one is configured (guard against overwriting with empty values)
    if (hasSensorConfig) {
        Object.assign(formDataObject.sensors, {
            water_id: s_water || "",
            triac_id: s_triac || "",
            env_id: s_env || "",
            env_name: s_env_name || "",
            extra_id: s_extra || "",
            extra_name: s_extra_name || "",
            extra2_id: s_extra2 || "",
            extra2_name: s_extra2_name || "",
            extra3_id: s_extra3 || "",
            extra3_name: s_extra3_name || "",
            extra4_id: s_extra4 || "",
            extra4_name: s_extra4_name || "",
            extra5_id: s_extra5 || "",
            extra5_name: s_extra5_name || ""
        });
    }

    // Bundle min_temp safety settings (Temperature tab)
    const minTempEl = document.getElementById('min_temp_enabled');
    if (minTempEl !== null) {
        formDataObject.min_temp_enabled = minTempEl.checked;
        formDataObject.min_temp_water = parseFloat(document.getElementById('min_temp_water')?.value) || 45.0;
        formDataObject.min_temp_hysteresis = parseFloat(document.getElementById('min_temp_hysteresis')?.value) || 3.0;
        const pwmVal = parseInt(document.getElementById('min_temp_pwm')?.value);
        formDataObject.min_temp_pwm = !isNaN(pwmVal) ? pwmVal : 100;
    }

    // Log data being sent for debugging
    console.log('[SaveConfig] Sending data:', JSON.stringify(formDataObject, null, 2));

    fetch('/config', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json', 'X-SolarDiverter': '1' },
        body: JSON.stringify(formDataObject)
    })
    .then(response => {
        if (!response.ok) {
            // v2.0: propagar mensagem de erro do servidor (ex: validação de password)
            return response.json().then(d => {
                throw new Error(d.message || ('HTTP ' + response.status));
            }).catch(e => { throw e; });
        }
        return response.json();
    })
    .then(data => {
        console.log('[SaveConfig] Server response:', data);
        if (data.status === 'ok') {
            console.log('[SaveConfig] Config guardada com sucesso');
            // Update tracked global rated load so next save compares correctly
            if (formDataObject.pwm_rated_load_w !== undefined) {
                window._lastGlobalRatedLoad = formDataObject.pwm_rated_load_w;
                window.maxLoadPowerConfig = formDataObject.pwm_rated_load_w;
            }
            
            // Force immediate status update to refresh Energy Flow with new sensor assignments
            if (typeof updateStatus === 'function') {
                updateStatus();
            }
            
            // Apenas mostrar popup se showPopup=true (botões Save Settings)
            if (showPopup) {
                if (confirm('Configuração guardada!\n\nDeseja reiniciar o dispositivo para aplicar as alterações?')) {
                    fetch('/restart', { method: 'POST', headers: { 'X-SolarDiverter': '1' } })
                        .then(() => alert('A reiniciar...'))
                        .catch(() => alert('A reiniciar...'));
                }
            }
        } else {
            console.error('[SaveConfig] Server returned error status:', data);
            if (showPopup) alert('Erro ao guardar configuração!');
        }
    })
    .catch(error => {
        console.error('[SaveConfig] Error:', error);
        if (showPopup) alert('Erro ao guardar: ' + error.message);
    });
}

function togglePassword(inputId, btn) {
    const input = document.getElementById(inputId);
    if (!input) return;
    if (input.type === 'password') {
        input.type = 'text';
        btn.textContent = '🙈';
    } else {
        input.type = 'password';
        btn.textContent = '👁';
    }
}

function toggleAuthFields() {
    const enabled = document.getElementById('auth_enabled')?.checked;
    const fields = document.getElementById('auth-fields');
    if (fields) fields.style.display = enabled ? 'block' : 'none';
}

function toggleDuckDNSFields() {
    const enabled = document.getElementById('duckdns_enabled')?.checked;
    const fields = document.getElementById('duckdns-fields');
    if (fields) fields.style.display = enabled ? 'block' : 'none';
}

// Toggle Shelly 3EM phase protection config visibility
function toggleShelly3EMPhaseProtection() {
    const enabled = document.getElementById('shelly_3em_phase_protection')?.checked;
    const fields = document.getElementById('group-diverter-phase-config');
    if (fields) fields.style.display = enabled ? 'block' : 'none';
}

function toggleShellyPro3EMPhaseProtection() {
    const enabled = document.getElementById('shelly_pro_3em_phase_protection')?.checked;
    const fields = document.getElementById('group-pro-diverter-phase-config');
    if (fields) fields.style.display = enabled ? 'block' : 'none';
}

function exportConfig() {
    fetch('/config/export')
        .then(res => {
            if (!res.ok) throw new Error('HTTP ' + res.status);
            return res.blob();
        })
        .then(blob => {
            const url = URL.createObjectURL(blob);
            const a = document.createElement('a');
            a.href = url;
            const deviceName = document.getElementById('device_name')?.value || 'diverter';
            a.download = deviceName.replace(/\s+/g, '_') + '-config.json';
            document.body.appendChild(a);
            a.click();
            document.body.removeChild(a);
            URL.revokeObjectURL(url);
        })
        .catch(err => alert('Erro ao exportar: ' + err));
}

function importConfig(input) {
    const file = input.files[0];
    if (!file) return;
    const resultEl = document.getElementById('import-config-result');

    const reader = new FileReader();
    reader.onload = function(e) {
        let parsed;
        try {
            parsed = JSON.parse(e.target.result);
        } catch(ex) {
            resultEl.textContent = '❌ Ficheiro inválido: não é JSON válido.';
            resultEl.style.background = 'var(--danger-bg)';
            resultEl.style.display = '';
            return;
        }

        if (!confirm('Importar configuração irá substituir TODAS as definições actuais.\nO dispositivo vai reiniciar após a importação.\n\nDeseja continuar?')) {
            input.value = '';
            return;
        }

        fetch('/config/import', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json', 'X-SolarDiverter': '1' },
            body: JSON.stringify(parsed)
        })
        .then(res => res.json())
        .then(data => {
            if (data.status === 'ok') {
                resultEl.textContent = '✅ Configuração importada. A reiniciar...';
                resultEl.style.background = 'var(--bx-ok)';
            } else {
                resultEl.textContent = '❌ Erro: ' + (data.message || 'Falha desconhecida');
                resultEl.style.background = 'var(--danger-bg)';
            }
            resultEl.style.display = '';
            input.value = '';
        })
        .catch(err => {
            resultEl.textContent = '❌ Erro de comunicação: ' + err;
            resultEl.style.background = 'var(--danger-bg)';
            resultEl.style.display = '';
            input.value = '';
        });
    };
    reader.readAsText(file);
}

// ============================================================
// OTA UPDATE FUNCTIONS
// ============================================================

function initOTAHandlers() {
    // File selection handlers
    const firmwareFileInput = document.getElementById('ota-firmware-file');
    const spiffsFileInput = document.getElementById('ota-spiffs-file');
    
    if (firmwareFileInput) {
        firmwareFileInput.addEventListener('change', function(e) {
            const file = e.target.files[0];
            const infoEl = document.getElementById('ota-firmware-info');
            const uploadBtn = document.getElementById('ota-firmware-upload-btn');
            
            if (file) {
                const sizeMB = (file.size / 1024 / 1024).toFixed(2);
                infoEl.textContent = `${file.name} (${sizeMB} MB)`;
                infoEl.style.color = 'var(--ok)';
                uploadBtn.disabled = false;
            } else {
                infoEl.textContent = t('no_file_selected') || 'Nenhum ficheiro selecionado';
                infoEl.style.color = '#666';
                uploadBtn.disabled = true;
            }
        });
    }
    
    if (spiffsFileInput) {
        spiffsFileInput.addEventListener('change', function(e) {
            const file = e.target.files[0];
            const infoEl = document.getElementById('ota-spiffs-info');
            const uploadBtn = document.getElementById('ota-spiffs-upload-btn');
            
            if (file) {
                const sizeMB = (file.size / 1024 / 1024).toFixed(2);
                infoEl.textContent = `${file.name} (${sizeMB} MB)`;
                infoEl.style.color = 'var(--ok)';
                uploadBtn.disabled = false;
            } else {
                infoEl.textContent = t('no_file_selected') || 'Nenhum ficheiro selecionado';
                infoEl.style.color = '#666';
                uploadBtn.disabled = true;
            }
        });
    }
}

// ============================================================
// MD5 (v2.0) — checksum de integridade para OTA (verificado no firmware)
// Implementação compacta (Joseph Myers / referência RFC 1321)
// ============================================================
function md5cmn(q, a, b, x, s, t) { return md5add(md5rol(md5add(md5add(a, q), md5add(x, t)), s), b); }
function md5ff(a, b, c, d, x, s, t) { return md5cmn((b & c) | ((~b) & d), a, b, x, s, t); }
function md5gg(a, b, c, d, x, s, t) { return md5cmn((b & d) | (c & (~d)), a, b, x, s, t); }
function md5hh(a, b, c, d, x, s, t) { return md5cmn(b ^ c ^ d, a, b, x, s, t); }
function md5ii(a, b, c, d, x, s, t) { return md5cmn(c ^ (b | (~d)), a, b, x, s, t); }
function md5cycle(x, k) {
    let a = x[0], b = x[1], c = x[2], d = x[3];
    a = md5ff(a, b, c, d, k[0], 7, -680876936); d = md5ff(d, a, b, c, k[1], 12, -389564586);
    c = md5ff(c, d, a, b, k[2], 17, 606105819); b = md5ff(b, c, d, a, k[3], 22, -1044525330);
    a = md5ff(a, b, c, d, k[4], 7, -176418897); d = md5ff(d, a, b, c, k[5], 12, 1200080426);
    c = md5ff(c, d, a, b, k[6], 17, -1473231341); b = md5ff(b, c, d, a, k[7], 22, -45705983);
    a = md5ff(a, b, c, d, k[8], 7, 1770035416); d = md5ff(d, a, b, c, k[9], 12, -1958414417);
    c = md5ff(c, d, a, b, k[10], 17, -42063); b = md5ff(b, c, d, a, k[11], 22, -1990404162);
    a = md5ff(a, b, c, d, k[12], 7, 1804603682); d = md5ff(d, a, b, c, k[13], 12, -40341101);
    c = md5ff(c, d, a, b, k[14], 17, -1502002290); b = md5ff(b, c, d, a, k[15], 22, 1236535329);
    a = md5gg(a, b, c, d, k[1], 5, -165796510); d = md5gg(d, a, b, c, k[6], 9, -1069501632);
    c = md5gg(c, d, a, b, k[11], 14, 643717713); b = md5gg(b, c, d, a, k[0], 20, -373897302);
    a = md5gg(a, b, c, d, k[5], 5, -701558691); d = md5gg(d, a, b, c, k[10], 9, 38016083);
    c = md5gg(c, d, a, b, k[15], 14, -660478335); b = md5gg(b, c, d, a, k[4], 20, -405537848);
    a = md5gg(a, b, c, d, k[9], 5, 568446438); d = md5gg(d, a, b, c, k[14], 9, -1019803690);
    c = md5gg(c, d, a, b, k[3], 14, -187363961); b = md5gg(b, c, d, a, k[8], 20, 1163531501);
    a = md5gg(a, b, c, d, k[13], 5, -1444681467); d = md5gg(d, a, b, c, k[2], 9, -51403784);
    c = md5gg(c, d, a, b, k[7], 14, 1735328473); b = md5gg(b, c, d, a, k[12], 20, -1926607734);
    a = md5hh(a, b, c, d, k[5], 4, -378558); d = md5hh(d, a, b, c, k[8], 11, -2022574463);
    c = md5hh(c, d, a, b, k[11], 16, 1839030562); b = md5hh(b, c, d, a, k[14], 23, -35309556);
    a = md5hh(a, b, c, d, k[1], 4, -1530992060); d = md5hh(d, a, b, c, k[4], 11, 1272893353);
    c = md5hh(c, d, a, b, k[7], 16, -155497632); b = md5hh(b, c, d, a, k[10], 23, -1094730640);
    a = md5hh(a, b, c, d, k[13], 4, 681279174); d = md5hh(d, a, b, c, k[0], 11, -358537222);
    c = md5hh(c, d, a, b, k[3], 16, -722521979); b = md5hh(b, c, d, a, k[6], 23, 76029189);
    a = md5hh(a, b, c, d, k[9], 4, -640364487); d = md5hh(d, a, b, c, k[12], 11, -421815835);
    c = md5hh(c, d, a, b, k[15], 16, 530742520); b = md5hh(b, c, d, a, k[2], 23, -995338651);
    a = md5ii(a, b, c, d, k[0], 6, -198630844); d = md5ii(d, a, b, c, k[7], 10, 1126891415);
    c = md5ii(c, d, a, b, k[14], 15, -1416354905); b = md5ii(b, c, d, a, k[5], 21, -57434055);
    a = md5ii(a, b, c, d, k[12], 6, 1700485571); d = md5ii(d, a, b, c, k[3], 10, -1894986606);
    c = md5ii(c, d, a, b, k[10], 15, -1051523); b = md5ii(b, c, d, a, k[1], 21, -2054922799);
    a = md5ii(a, b, c, d, k[8], 6, 1873313359); d = md5ii(d, a, b, c, k[15], 10, -30611744);
    c = md5ii(c, d, a, b, k[6], 15, -1560198380); b = md5ii(b, c, d, a, k[13], 21, 1309151649);
    a = md5ii(a, b, c, d, k[4], 6, -145523070); d = md5ii(d, a, b, c, k[11], 10, -1120210379);
    c = md5ii(c, d, a, b, k[2], 15, 718787259); b = md5ii(b, c, d, a, k[9], 21, -343485551);
    x[0] = md5add(a, x[0]); x[1] = md5add(b, x[1]); x[2] = md5add(c, x[2]); x[3] = md5add(d, x[3]);
}
function md5blk(s) {
    const blk = new Array(16);
    for (let i = 0; i < 16; i++) blk[i] = 0;
    for (let i = 0; i < 64; i += 4) {
        blk[i >> 2] = s.charCodeAt(i) + (s.charCodeAt(i + 1) << 8) + (s.charCodeAt(i + 2) << 16) + (s.charCodeAt(i + 3) << 24);
    }
    return blk;
}
function md5str(s) {
    const n = s.length;
    const state = [1732584193, -271733879, -1732584194, 271733878];
    let i;
    for (i = 64; i <= n; i += 64) md5cycle(state, md5blk(s.substring(i - 64, i)));
    s = s.substring(i - 64);
    const tail = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];
    for (i = 0; i < s.length; i++) tail[i >> 2] |= s.charCodeAt(i) << ((i % 4) << 3);
    tail[i >> 2] |= 0x80 << ((i % 4) << 3);
    if (i > 55) { md5cycle(state, tail); for (i = 0; i < 16; i++) tail[i] = 0; }
    tail[14] = n * 8;
    md5cycle(state, tail);
    return state;
}
function md5hex(arr) {
    const hc = '0123456789abcdef';
    let s = '';
    for (let i = 0; i < arr.length; i++) {
        for (let j = 0; j < 4; j++) {
            s += hc.charAt((arr[i] >> (j * 8 + 4)) & 0xF) + hc.charAt((arr[i] >> (j * 8)) & 0xF);
        }
    }
    return s;
}
function md5add(a, b) { return (a + b) & 0xFFFFFFFF; }
function md5rol(num, cnt) { return (num << cnt) | (num >>> (32 - cnt)); }
function md5(s) { return md5hex(md5str(s)); }

function computeFileMD5(file) {
    return new Promise(function (resolve, reject) {
        try {
            const reader = new FileReader();
            reader.onload = function () { try { resolve(md5(reader.result)); } catch (e) { reject(e); } };
            reader.onerror = function (e) { reject(e); };
            reader.readAsBinaryString(file);
        } catch (e) { reject(e); }
    });
}

function uploadOTA(type) {
    const isFirmware = (type === 'firmware');
    const fileInputId = isFirmware ? 'ota-firmware-file' : 'ota-spiffs-file';
    const progressId = isFirmware ? 'ota-firmware-progress' : 'ota-spiffs-progress';
    const progressFillId = isFirmware ? 'ota-firmware-progress-fill' : 'ota-spiffs-progress-fill';
    const uploadBtnId = isFirmware ? 'ota-firmware-upload-btn' : 'ota-spiffs-upload-btn';
    const endpoint = isFirmware ? '/update' : '/update-spiffs';
    const typeName = isFirmware ? 'Firmware' : 'SPIFFS';
    
    const fileInput = document.getElementById(fileInputId);
    const progressDiv = document.getElementById(progressId);
    const progressFill = document.getElementById(progressFillId);
    const uploadBtn = document.getElementById(uploadBtnId);
    const statusEl = document.getElementById('ota-status');
    const firmwareUploadBtn = document.getElementById('ota-firmware-upload-btn');
    const spiffsUploadBtn = document.getElementById('ota-spiffs-upload-btn');
    
    if (!fileInput || !fileInput.files || fileInput.files.length === 0) {
        showOTAStatus('Nenhum ficheiro selecionado', 'error');
        return;
    }
    
    const file = fileInput.files[0];
    
    // Confirm
    const confirmMsg = isFirmware 
        ? 'Tem a certeza que deseja atualizar o firmware?\n\nO dispositivo irá reiniciar e ficará indisponível durante 30-60 segundos.\n\nNão desligue o dispositivo durante a atualização!'
        : 'Tem a certeza que deseja atualizar a interface web (SPIFFS)?\n\nO dispositivo irá reiniciar após a atualização.\n\nNão desligue o dispositivo durante a atualização!';
    
    if (!confirm(confirmMsg)) {
        return;
    }
    
    // Disable both buttons
    firmwareUploadBtn.disabled = true;
    spiffsUploadBtn.disabled = true;
    
    // Pause status polling during OTA so single-threaded WebServer isn't flooded
    if (statusIntervalId) { clearInterval(statusIntervalId); statusIntervalId = null; }
    
    // Show progress
    progressDiv.style.display = 'block';
    progressFill.style.width = '0%';
    progressFill.textContent = '0%';
    
    showOTAStatus(`A calcular checksum...`, 'info');

    // v2.0: calcular MD5 de integridade e enviar com header de segurança
    computeFileMD5(file).then(function (md5) {
        showOTAStatus(`Enviando ${typeName}...`, 'info');
        performOTA(type, file, md5, isFirmware, progressFillId, firmwareUploadBtn, spiffsUploadBtn, typeName);
    }).catch(function () {
        showOTAStatus(`Enviando ${typeName} (sem checksum)...`, 'info');
        performOTA(type, file, null, isFirmware, progressFillId, firmwareUploadBtn, spiffsUploadBtn, typeName);
    });
}

function performOTA(type, file, md5, isFirmware, progressFillId, firmwareUploadBtn, spiffsUploadBtn, typeName) {
    const endpoint = isFirmware ? '/update' : '/update-spiffs';
    const progressFill = document.getElementById(progressFillId);
    
    // Create FormData
    const formData = new FormData();
    formData.append('file', file);
    
    // XMLHttpRequest for progress tracking
    const xhr = new XMLHttpRequest();
    
    // Progress handler
    xhr.upload.addEventListener('progress', function(e) {
        if (e.lengthComputable) {
            const percent = Math.round((e.loaded / e.total) * 100);
            progressFill.style.width = percent + '%';
            progressFill.textContent = percent + '%';
        }
    });
    
    // Load handler (completion)
    xhr.addEventListener('load', function() {
        if (xhr.status === 200) {
            progressFill.style.width = '100%';
            progressFill.textContent = '100%';
            // Resume polling (device will restart, but let reconnect logic handle it)
            if (!statusIntervalId) statusIntervalId = setInterval(updateStatus, STATUS_UPDATE_INTERVAL_MS);
            showOTAStatus(`✅ ${typeName} atualizado com sucesso!\n\nDispositivo a reiniciar... Aguarde 30 segundos.`, 'success');
            
            // Reload page after 30 seconds
            setTimeout(function() {
                showOTAStatus('A recarregar página...', 'info');
                setTimeout(function() {
                    window.location.reload();
                }, 2000);
            }, 30000);
        } else {
            let errorMsg = `Erro ao atualizar ${typeName}`;
            try {
                const response = JSON.parse(xhr.responseText);
                if (response.message) {
                    errorMsg += ': ' + response.message;
                }
            } catch(e) {
                errorMsg += ' (HTTP ' + xhr.status + ')';
            }
            showOTAStatus('❌ ' + errorMsg, 'error');
            if (!statusIntervalId) statusIntervalId = setInterval(updateStatus, STATUS_UPDATE_INTERVAL_MS);
            firmwareUploadBtn.disabled = false;
            spiffsUploadBtn.disabled = false;
        }
    });
    
    // Error handler
    xhr.addEventListener('error', function() {
        showOTAStatus(`❌ Erro de conexão ao enviar ${typeName}`, 'error');
        if (!statusIntervalId) statusIntervalId = setInterval(updateStatus, STATUS_UPDATE_INTERVAL_MS);
        firmwareUploadBtn.disabled = false;
        spiffsUploadBtn.disabled = false;
    });
    
    // Abort handler
    xhr.addEventListener('abort', function() {
        showOTAStatus(`⚠️ Upload de ${typeName} cancelado`, 'error');
        if (!statusIntervalId) statusIntervalId = setInterval(updateStatus, STATUS_UPDATE_INTERVAL_MS);
        firmwareUploadBtn.disabled = false;
        spiffsUploadBtn.disabled = false;
    });
    
    // Send request (v2.0: header de segurança + MD5 de integridade)
    xhr.open('POST', endpoint);
    xhr.setRequestHeader('X-SolarDiverter', '1');
    if (md5) xhr.setRequestHeader('X-MD5', md5);
    xhr.send(formData);
}

function showOTAStatus(message, type) {
    const statusEl = document.getElementById('ota-status');
    if (!statusEl) return;
    
    statusEl.textContent = message;
    statusEl.style.display = 'block';
    
    // Style based on type
    if (type === 'success') {
        statusEl.style.background = 'var(--ok-bg)';
        statusEl.style.color = 'var(--ok)';
        statusEl.style.border = '1px solid var(--bx-ok-border)';
    } else if (type === 'error') {
        statusEl.style.background = 'var(--bx-danger)';
        statusEl.style.color = 'var(--danger)';
        statusEl.style.border = '1px solid var(--bx-danger-border)';
    } else { // info
        statusEl.style.background = 'var(--info-bg)';
        statusEl.style.color = 'var(--info)';
        statusEl.style.border = '1px solid var(--bx-info-border)';
    }
}

// ============================================================
// END OTA UPDATE FUNCTIONS
// ============================================================

function saveSystemConfig() {
    // Gather data from all forms in the System tab
    let data = {};
    
    // Helper to get values
    const getVal = (id) => document.getElementById(id)?.value;

    // Temperatura mínima de segurança do boiler
    data.min_temp_enabled = document.getElementById('min_temp_enabled')?.checked || false;
    data.min_temp_water = parseFloat(getVal('min_temp_water')) || 45.0;
    data.min_temp_hysteresis = parseFloat(getVal('min_temp_hysteresis')) || 3.0;
    let pwmVal = parseInt(getVal('min_temp_pwm'));
    if (!isNaN(pwmVal)) {
        // Send as percentage (0-100), backend converts to 0-255
        data.min_temp_pwm = pwmVal;
    } else {
        data.min_temp_pwm = 100;
    }
    data.min_temp_override_all = document.getElementById('min_temp_override_all')?.checked ?? true;
    // Detecção de termostato saturado
    data.thermostat_detect_enabled = document.getElementById('thermostat_detect_enabled')?.checked || false;
    data.thermostat_pwm_min_pct = parseFloat(getVal('thermostat_pwm_min_pct')) || 50.0;
    data.thermostat_grid_export_w = parseFloat(getVal('thermostat_grid_export_w')) || 200.0;
    data.thermostat_soc_max = parseFloat(getVal('thermostat_soc_max')) || 0.0;
    
    data.ntp_server = getVal('ntp_server');
    data.timezone = getVal('timezone');
    data.display_timeout_s = parseInt(getVal('display_timeout')) || 0;
    data.language = getVal('language');
    data.ui_theme = getVal('ui_theme');
    
    // Auth config (v2.0: validação client-side da password)
    data.auth_enabled = document.getElementById('auth_enabled')?.checked || false;
    data.auth_username = getVal('auth_username') || 'admin';
    const authPass = getVal('auth_password');
    if (authPass && authPass.length > 0) {
        if (authPass.length < 8) {
            alert('A password de autenticação deve ter pelo menos 8 caracteres.');
            return;
        }
        data.auth_password = authPass;
    }

    // DuckDNS config
    data.duckdns_enabled = document.getElementById('duckdns_enabled')?.checked || false;
    data.duckdns_subdomain = (getVal('duckdns_subdomain') || '').trim();
    const duckToken = (getVal('duckdns_token') || '').trim();
    if (duckToken.length > 0) {
        data.duckdns_token = duckToken;
    }
    data.duckdns_interval_min = parseInt(getVal('duckdns_interval_min')) || 5;

    // Schedules are handled by saveConfig reading from DOM directly based on bundle logic added above
    // We just need to trigger it.
    // However, saveConfig looks for 'source' or 'pwm_mode' to decide what to do? 
    // No, it sends whatever is in formDataObject.
    
    // We pass a dummy 'schedules' flag if needed, but the check I added was "if (document.getElementById('sched_0_start_h'))".
    // Mark that this save should include schedules
    data._includeSchedules = true;
    saveConfig(data, false, true); // showPopup=true para System Config
}

function saveMinTempConfig() {
    // Guardar apenas configurações de temperatura mínima
    let data = {};
    const getVal = (id) => document.getElementById(id)?.value;
    
    data.min_temp_enabled = document.getElementById('min_temp_enabled')?.checked || false;
    data.min_temp_water = parseFloat(getVal('min_temp_water')) || 45.0;
    data.min_temp_hysteresis = parseFloat(getVal('min_temp_hysteresis')) || 3.0;
    let pwmVal = parseInt(getVal('min_temp_pwm'));
    data.min_temp_pwm = !isNaN(pwmVal) ? pwmVal : 100;
    data.min_temp_override_all = document.getElementById('min_temp_override_all')?.checked ?? true;
    
    saveConfig(data, false, true); // showPopup=true para confirmar
}

function saveTempBandConfig() {
    // Guardar configurações de banda de temperatura para AUTO e MANUAL
    let data = {};
    const getVal = (id) => document.getElementById(id)?.value;
    
    // AUTO mode temperature band
    data.auto_temp_band_enabled = document.getElementById('auto_temp_band_enabled')?.checked || false;
    data.auto_temp_min = parseFloat(getVal('auto_temp_min')) || 40.0;
    data.auto_temp_max = parseFloat(getVal('auto_temp_max')) || 65.0;
    
    // MANUAL mode temperature band
    data.manual_temp_band_enabled = document.getElementById('manual_temp_band_enabled')?.checked || false;
    data.manual_temp_min = parseFloat(getVal('manual_temp_min')) || 40.0;
    data.manual_temp_max = parseFloat(getVal('manual_temp_max')) || 65.0;
    
    // Validate min < max
    if (data.auto_temp_band_enabled && data.auto_temp_min >= data.auto_temp_max) {
        alert('Erro: Temperatura mínima AUTO deve ser menor que a máxima!');
        return;
    }
    if (data.manual_temp_band_enabled && data.manual_temp_min >= data.manual_temp_max) {
        alert('Erro: Temperatura mínima MANUAL deve ser menor que a máxima!');
        return;
    }
    
    saveConfig(data, false, true); // showPopup=true para confirmar
}

// ============================================================
// UNIFIED TAB SAVE FUNCTIONS
// ============================================================

// Guardar TODA a aba de Temperatura (sensores + bandas + min temp + protecção)
function saveTempTab() {
    let data = {};
    const getVal = (id) => document.getElementById(id)?.value;
    
    // Sensors (collected by saveConfig internally via sensor-* elements)
    // Sensors are bundled automatically in saveConfig
    
    // Temperature Band AUTO
    data.auto_temp_band_enabled = document.getElementById('auto_temp_band_enabled')?.checked || false;
    data.auto_temp_min = parseFloat(getVal('auto_temp_min')) || 40.0;
    data.auto_temp_max = parseFloat(getVal('auto_temp_max')) || 65.0;
    
    // Temperature Band MANUAL
    data.manual_temp_band_enabled = document.getElementById('manual_temp_band_enabled')?.checked || false;
    data.manual_temp_min = parseFloat(getVal('manual_temp_min')) || 40.0;
    data.manual_temp_max = parseFloat(getVal('manual_temp_max')) || 65.0;
    
    // Validate min < max
    if (data.auto_temp_band_enabled && data.auto_temp_min >= data.auto_temp_max) {
        alert('Erro: Temperatura mínima AUTO deve ser menor que a máxima!');
        return;
    }
    if (data.manual_temp_band_enabled && data.manual_temp_min >= data.manual_temp_max) {
        alert('Erro: Temperatura mínima MANUAL deve ser menor que a máxima!');
        return;
    }
    
    // Min Temp Safety
    data.min_temp_enabled = document.getElementById('min_temp_enabled')?.checked || false;
    data.min_temp_water = parseFloat(getVal('min_temp_water')) || 45.0;
    data.min_temp_hysteresis = parseFloat(getVal('min_temp_hysteresis')) || 3.0;
    let pwmVal = parseInt(getVal('min_temp_pwm'));
    data.min_temp_pwm = !isNaN(pwmVal) ? pwmVal : 100;
    
    saveConfig(data, false, true);
}

// Show/hide extra sensor configurations based on dropdown selection (PRO version supports 5 extra sensors)
function showExtraSensorConfig() {
    const count = parseInt(document.getElementById('sensor-extra-select')?.value) || 0;
    const configs = document.querySelectorAll('.extra-sensor-config');
    
    // Hide all first
    configs.forEach(c => c.style.display = 'none');
    
    // Show based on count
    if (count >= 1) document.getElementById('sensor-extra1-config').style.display = 'block';
    if (count >= 2) document.getElementById('sensor-extra2-config').style.display = 'block';
    if (count >= 3) document.getElementById('sensor-extra3-config').style.display = 'block';
    if (count >= 4) document.getElementById('sensor-extra4-config').style.display = 'block';
    if (count >= 5) document.getElementById('sensor-extra5-config').style.display = 'block';
}

// Guardar TODA a aba de Energia (parâmetros + canais PWM + bateria + agendamentos)
function savePowerTab() {
    let data = {};
    const getVal = (id) => document.getElementById(id)?.value;
    
    // Control Parameters
    data.excess_power_threshold_w = parseFloat(getVal('threshold')) || 50.0;
    data.hysteresis_w = parseFloat(getVal('hysteresis')) || 30.0;
    const globalRatedLoad = parseFloat(getVal('rated_load')) || 2000.0;
    data.pwm_rated_load_w = globalRatedLoad;
    data.max_import_power_w = parseFloat(getVal('max_import')) || 4000.0;
    data.pwm_frequency = parseFloat(getVal('pwm_frequency')) || 10.0;
    
    // Battery settings
    data.min_battery_soc = parseFloat(getVal('min_soc')) || 0.0;
    data.battery_priority_mode = document.getElementById('battery_priority')?.checked || false;
    data.battery_discharge_threshold_w = parseFloat(getVal('battery_discharge_threshold')) || 50.0;
    
    // PWM Phase shift
    data.pwm_phase_shift = document.getElementById('pwm_phase_shift')?.checked !== false;
    
    // PWM Channels - collect all 4 channels
    data.pwm_channels = [];
    const prevGlobalRatedLoad = window._lastGlobalRatedLoad || 2000;
    document.querySelectorAll('.channel-config').forEach((ch, idx) => {
        const enabled = ch.querySelector('.ch-enabled')?.checked || false;
        const name = ch.querySelector('.ch-name')?.value || `Resistencia ${idx+1}`;
        const freq = parseFloat(ch.querySelector('.ch-frequency')?.value) || 10;
        // If this channel's rated load matches the previous global (not individually set), sync to new global
        const chRatedRaw = parseFloat(ch.querySelector('.ch-rated-load')?.value) || 2000;
        const ratedLoad = (chRatedRaw === prevGlobalRatedLoad) ? globalRatedLoad : chRatedRaw;
        const chMode = parseInt(ch.querySelector('.ch-mode')?.value ?? '1');
        const chManualDutyPct = parseInt(ch.querySelector('.ch-manual-duty')?.value ?? '70');
        const chMaxDutyPct    = parseInt(ch.querySelector('.ch-max-duty')?.value ?? '100');
        const chAutoMinDutyPct = parseInt(ch.querySelector('.ch-auto-min-duty')?.value ?? '0');
        const chAutoMaxDutyPct = parseInt(ch.querySelector('.ch-auto-max-duty')?.value ?? '100');
        const chAutoStartPct  = parseInt(ch.querySelector('.ch-auto-start-pct')?.value ?? '0');
        const chAutoStartCh   = parseInt(ch.querySelector('.ch-auto-start-ch')?.value ?? '0');
        const chBoostDurationMin = parseInt(ch.querySelector('.ch-boost-duration')?.value ?? '0');
        
        // Temperature control fields
        const tempSensor = ch.querySelector('.ch-temp-sensor')?.value || '';
        const tempMinEnabled = ch.querySelector('.ch-temp-min-enabled')?.checked || false;
        const tempMinC = parseFloat(ch.querySelector('.ch-temp-min-c')?.value) || 40;
        const tempMinDutyPct = parseInt(ch.querySelector('.ch-temp-min-duty')?.value) || 70;
        const tempMaxEnabled = ch.querySelector('.ch-temp-max-enabled')?.checked || false;
        const tempMaxC = parseFloat(ch.querySelector('.ch-temp-max-c')?.value) || 60;
        const tempHysC = parseFloat(ch.querySelector('.ch-temp-hys-c')?.value) || 2;
        const autoBandEnabled = ch.querySelector('.ch-temp-auto-enabled')?.checked || false;
        const autoBandMinC = parseFloat(ch.querySelector('.ch-temp-auto-min')?.value) || 40;
        const autoBandMaxC = parseFloat(ch.querySelector('.ch-temp-auto-max')?.value) || 65;
        const manualBandEnabled = ch.querySelector('.ch-temp-manual-enabled')?.checked || false;
        const manualBandMinC = parseFloat(ch.querySelector('.ch-temp-manual-min')?.value) || 40;
        const manualBandMaxC = parseFloat(ch.querySelector('.ch-temp-manual-max')?.value) || 65;
        
        data.pwm_channels.push({
            channel: idx,
            enabled: enabled,
            name: name,
            frequency: freq,
            rated_load_w: ratedLoad,
            ch_mode: chMode,
            ch_manual_duty: Math.round(chManualDutyPct * 255 / 100),
            boost_duty: Math.round(chMaxDutyPct * 255 / 100),      // BOOST level (ch-max-duty)
            max_duty: Math.round(chAutoMaxDutyPct * 255 / 100),    // AUTO max (ch-auto-max-duty)
            min_duty: Math.round(chAutoMinDutyPct * 255 / 100),
            auto_start_ch: chAutoStartCh,
            auto_start_pct: chAutoStartPct,
            boost_duration_min: chBoostDurationMin,
            // Temperature control
            temp_sensor_role: tempSensor,
            temp_min_enabled: tempMinEnabled,
            temp_min_C: tempMinC,
            temp_min_duty: Math.round(tempMinDutyPct * 255 / 100),
            temp_max_enabled: tempMaxEnabled,
            temp_max_C: tempMaxC,
            temp_hysteresis_C: tempHysC,
            auto_band_enabled: autoBandEnabled,
            auto_band_min_C: autoBandMinC,
            auto_band_max_C: autoBandMaxC,
            manual_band_enabled: manualBandEnabled,
            manual_band_min_C: manualBandMinC,
            manual_band_max_C: manualBandMaxC
        });
    });
    
    // Schedules
    data._includeSchedules = true;

    // Tariff Configuration (PRO)
    const gv = (id) => parseInt(document.getElementById(id)?.value) || 0;
    const gvf = (id) => parseFloat(document.getElementById(id)?.value) || 0;
    const gc = (id) => document.getElementById(id)?.checked || false;
    data.tariff = {
        type: gv('tariff_type'),
        vazio_start_h: gv('tariff_vazio_start_h'), vazio_start_m: gv('tariff_vazio_start_m'),
        vazio_end_h: gv('tariff_vazio_end_h'), vazio_end_m: gv('tariff_vazio_end_m'),
        force_heat_vazio: gc('tariff_force_vazio'),
        vazio_pwm_pct: gv('tariff_vazio_pwm'), vazio_temp_max: gvf('tariff_vazio_temp_max'),
        super_vazio_start_h: gv('tariff_svazio_start_h'), super_vazio_start_m: gv('tariff_svazio_start_m'),
        super_vazio_end_h: gv('tariff_svazio_end_h'), super_vazio_end_m: gv('tariff_svazio_end_m'),
        force_heat_super_vazio: gc('tariff_force_svazio'),
        super_vazio_pwm_pct: gv('tariff_svazio_pwm'), super_vazio_temp_max: gvf('tariff_svazio_temp_max'),
        ponta1_start_h: gv('tariff_ponta1_start_h'), ponta1_start_m: gv('tariff_ponta1_start_m'),
        ponta1_end_h: gv('tariff_ponta1_end_h'), ponta1_end_m: gv('tariff_ponta1_end_m'),
        ponta2_start_h: gv('tariff_ponta2_start_h'), ponta2_start_m: gv('tariff_ponta2_start_m'),
        ponta2_end_h: gv('tariff_ponta2_end_h'), ponta2_end_m: gv('tariff_ponta2_end_m'),
        limit_ponta: gc('tariff_limit_ponta'),
        ponta_max_pwm_pct: gv('tariff_ponta_max_pwm')
    };
    
    saveConfig(data, false, true);
}

// Guardar TODA a aba de Rede (WiFi + IP estático)
function saveNetworkTab() {
    let data = {};
    const getVal = (id) => document.getElementById(id)?.value;
    
    // WiFi
    data.wifi_ssid = getVal('ssid') || '';
    const pass = getVal('password');
    if (pass) data.wifi_pass = pass;
    
    data.wifi_ssid_backup = getVal('ssid_backup') || '';
    const passBackup = getVal('pass_backup');
    if (passBackup) data.wifi_pass_backup = passBackup;
    
    // DHCP / Static IP
    data.wifi_dhcp = document.getElementById('wifi-dhcp')?.checked !== false;
    data.wifi_static_ip = getVal('static_ip') || '192.168.1.1';
    data.wifi_gateway = getVal('gateway') || '192.168.1.1';
    data.wifi_subnet = getVal('subnet') || '255.255.255.0';
    data.wifi_dns1 = getVal('dns1') || '192.168.1.1';
    data.wifi_dns2 = getVal('dns2') || '8.8.8.8';
    
    // Trigger restart after network save
    data.restart_after_save = true;
    
    saveConfig(data, true, true);
}

function rebootDevice() {
    if (confirm('Deseja reiniciar o dispositivo?')) {
        fetch('/restart', { method: 'POST', headers: { 'X-SolarDiverter': '1' } })
            .then(() => alert('A reiniciar...'))
            .catch(() => alert('A reiniciar...'));
    }
}

function doScan() {
    const select = document.getElementById('wifi-scan-select');
    const backupSelect = document.getElementById('wifi-backup-scan-select');
    if (select) select.innerHTML = '<option value="">' + t('scanning') + '</option>';
    if (backupSelect) backupSelect.innerHTML = '<option value="">' + t('scanning') + '</option>';
    pollScanResults();
}

function pollScanResults() {
    const select = document.getElementById('wifi-scan-select');
    const backupSelect = document.getElementById('wifi-backup-scan-select');

    fetch('/scan')
        .then(r => {
            if (!r.ok) throw new Error("Server error scanning networks");
            return r.json();
        })
        .then(data => {
            // Suporte ao formato assíncrono: {"status":"scanning|done|error","networks":[...]}
            if (data.status === 'scanning') {
                setTimeout(pollScanResults, 1500);
                return;
            }
            if (data.status === 'error') {
                throw new Error('Scan failed');
            }
            // Extrair array de redes (formato novo ou legado)
            const networks = data.networks || (Array.isArray(data) ? data : []);

            function populateSelect(sel, label) {
                if (!sel) return;
                if (networks.length === 0) {
                    sel.innerHTML = '<option value="">' + t('no_networks_found') + '</option>';
                } else {
                    sel.innerHTML = '<option value="">' + t('select_network_ellipsis') + '</option>';
                    networks.forEach(net => {
                        if (net.ssid === "") return;
                        const opt = document.createElement('option');
                        opt.value = net.ssid;
                        opt.text = `${net.ssid} (${net.rssi}dBm)`;
                        sel.appendChild(opt);
                    });
                }
            }
            populateSelect(select);
            populateSelect(backupSelect);
        })
        .catch(err => {
            console.error(err);
            if (select) {
                select.innerHTML = '<option value="">' + t('scan_failed_retry') + '</option>';
                select.onclick = () => { select.onclick = null; doScan(); };
            }
            if (backupSelect) {
                backupSelect.innerHTML = '<option value="">' + t('scan_failed_retry') + '</option>';
                backupSelect.onclick = () => { backupSelect.onclick = null; doScan(); };
            }
        });
}

let globalTzData = null;

function loadTimezoneData() {
    console.log("Fetching /tz.json...");
    const regionSelect = document.getElementById('tz-region');
    if (regionSelect) {
        regionSelect.innerHTML = '<option value="">' + t('loading_timezones') + '</option>';
    }
    
    // Add timeout to fetch
    const controller = new AbortController();
    const timeoutId = setTimeout(() => controller.abort(), 10000); // 10s timeout
    
    fetch('/tz.json', { signal: controller.signal })
        .then(res => {
            clearTimeout(timeoutId);
            if (!res.ok) {
                throw new Error(`HTTP ${res.status}`);
            }
            return res.json();
        })
        .then(data => {
            globalTzData = data;
            if (regionSelect) {
                regionSelect.innerHTML = '<option value="">' + t('select_region') + '</option>';
                
                data.regions.forEach((region, index) => {
                    const opt = document.createElement('option');
                    opt.value = index;
                    opt.text = region.name;
                    regionSelect.appendChild(opt);
                });
            }
            
            // Try to match current timezone string to set dropdowns
            matchCurrentTimezone();
        })
        .catch(err => {
            clearTimeout(timeoutId);
            console.error("TZ Load Error:", err);
            if (regionSelect) {
                const msg = err.name === 'AbortError' ? 'Timeout' : err.message;
                regionSelect.innerHTML = `<option value="">${t('error_prefix')}: ${msg}</option>`;
            }
        });
}

function updateCityDropdown() {
    if (!globalTzData) return;
    
    const regionIdx = document.getElementById('tz-region').value;
    const citySelect = document.getElementById('tz-city');
    citySelect.innerHTML = '<option value="">' + t('select_city') + '</option>';
    
    if (regionIdx === "") return;
    
    const zones = globalTzData.regions[regionIdx].zones;
    zones.forEach(zone => {
        const opt = document.createElement('option');
        opt.value = zone.tz; // Store the raw POSIX string as value
        opt.text = zone.name.replace(/_/g, " ");
        citySelect.appendChild(opt);
    });
}

function updateTimezoneString() {
    const rawTz = document.getElementById('tz-city').value;
    const dstEnabled = document.getElementById('tz-dst-enable').checked;
    const finalTzInput = document.getElementById('timezone');
    
    if (!rawTz) return;
    
    if (dstEnabled) {
        // Use the full string which typically includes DST rules
        finalTzInput.value = rawTz;
    } else {
        // Attempt to strip DST rule.
        // Format: StdOffset[Dst[Offset],start[/time],end[/time]]
        // Usually, just taking the first part works for disabling DST if the format is standard.
        // e.g. WET0WEST,M3.5.0/1,M10.5.0 -> 'WET0' means effectively no DST switch? 
        // Or should we use 'WET0'?
        // Actually, if we remove the daylight name and rule, we stay in standard.
        // The first comma separates the basic def from the rule.
        // e.g. "CET-1CEST,M3.5.0,M10.5.0/3"
        // If we want permanent standard, we usually just need "CET-1".
        // But some strings might be complex. simplest heuristic: take everything before the second timezone name?
        // Or simpler: everything before the first comma, AND remove the DST name?
        // E.g. WET0WEST -> WET0.
        // Regex: /^([A-Z]+[+0-9:-]+)/
        
        let simpleTz = rawTz.split(',')[0]; // Remove rule part
        // Now remove the daylight name (approximate: letters at end)
        // e.g. EST5EDT -> EST5
        // e.g. WET0WEST -> WET0
        // e.g. CET-1CEST -> CET-1
        
        // This regex looks for Name+Offset, ignores the rest
        const match = simpleTz.match(/^([A-Za-z]+[-+0-9:.]+)/);
        if (match) {
            finalTzInput.value = match[1];
        } else {
            // Fallback
            finalTzInput.value = simpleTz;
        }
    }
}

function matchCurrentTimezone() {
    const currentTz = document.getElementById('timezone').value;
    if (!currentTz || !globalTzData) return;
    
    // Check if DST is active in the current string (contains comma usually)
    const dstActive = currentTz.includes(',');
    document.getElementById('tz-dst-enable').checked = dstActive;
    
    // Try to find the string in data to select dropdowns
    // We look for "starts with" because logic above might have stripped DST
    let found = false;
    
    // 1. Try exact match (fast)
    // 2. Try partial match (if DST disabled)
    
    for (let r = 0; r < globalTzData.regions.length; r++) {
        const region = globalTzData.regions[r];
        for (let z = 0; z < region.zones.length; z++) {
            const zone = region.zones[z];
            
            // Check exact or prefix
            if (zone.tz === currentTz || (dstActive && zone.tz === currentTz) || (!dstActive && zone.tz.startsWith(currentTz))) {
                 document.getElementById('tz-region').value = r;
                 updateCityDropdown();
                 document.getElementById('tz-city').value = zone.tz;
                 found = true;
                 break;
            }
        }
        if (found) break;
    }
    
    // If not found, default to Portugal (Region: Europe idx?, City: Lisbon) if string is empty
    if (!found && currentTz === "WET0WEST,M3.5.0/1,M10.5.0") {
         // Manual fallback for default
         // Find Europe
         const euIdx = globalTzData.regions.findIndex(r => r.name === "Europe");
         if(euIdx >= 0) {
             document.getElementById('tz-region').value = euIdx;
             updateCityDropdown();
             // Find Lisbon
             // It's in the list
              document.getElementById('tz-city').value = "WET0WEST,M3.5.0/1,M10.5.0";
         }
    }
}

// ============================================================
// LOGS
// ============================================================
function fetchLogs() {
    const logContent = document.getElementById('log-content');
    const logContainer = logContent ? logContent.parentElement : null;
    if (!logContent || !logContainer) return;

    // Check if user has scrolled up. If so, don't auto-scroll.
    const isScrolledToBottom = logContainer.scrollHeight - logContainer.clientHeight <= logContainer.scrollTop + 1;

    fetch('/api/logs')
        .then(response => {
            if (!response.ok) {
                throw new Error('Network response was not ok');
            }
            return response.text();
        })
        .then(text => {
            if (logContent.innerText !== text) {
                logContent.innerText = text;
                if (isScrolledToBottom) {
                    logContainer.scrollTop = logContainer.scrollHeight;
                }
            }
        })
        .catch(error => {
            logContent.innerText = 'Error loading logs: ' + error.message;
        });
}


// ============================================================
// FIRMWARE UPDATE (OTA)
// ============================================================
function uploadFirmware() {
    const fileInput = document.getElementById('firmware-file');
    const progressDiv = document.getElementById('upload-progress');
    const progressBar = document.getElementById('progress-bar');
    const statusText = document.getElementById('upload-status');
    
    if (!fileInput.files || fileInput.files.length === 0) {
        alert('Por favor selecione um ficheiro de firmware (.bin)');
        return;
    }
    
    const file = fileInput.files[0];
    
    // Validate file extension
    if (!file.name.toLowerCase().endsWith('.bin')) {
        alert('Tipo de ficheiro inválido. Selecione um ficheiro .bin.');
        return;
    }
    
    // Validate file size (max 1.5MB for ESP32)
    if (file.size > MAX_FIRMWARE_SIZE_BYTES) {
        alert('Ficheiro muito grande. Tamanho máximo: 1.5MB.');
        return;
    }
    
    if (!confirm(`⚠️ ATENÇÃO: OTA só funciona com versão LITE!\n\nFicheiro: "${file.name}" (${(file.size / 1024).toFixed(1)} KB)\n\nConfirma que está a usar um ficheiro LITE?\nUsar ficheiro PRO pode bloquear o dispositivo!\n\nO dispositivo reiniciará após a actualização.`)) {
        return;
    }
    
    // Show progress
    progressDiv.style.display = 'block';
    progressBar.style.width = '0%';
    progressBar.textContent = '0%';
    statusText.textContent = t('preparing_upload');
    
    const formData = new FormData();
    formData.append('firmware', file);
    
    const xhr = new XMLHttpRequest();
    
    xhr.upload.addEventListener('progress', (e) => {
        if (e.lengthComputable) {
            const percent = Math.round((e.loaded / e.total) * 100);
            progressBar.style.width = percent + '%';
            progressBar.textContent = percent + '%';
            statusText.textContent = `Uploading... ${(e.loaded / 1024).toFixed(0)} / ${(e.total / 1024).toFixed(0)} KB`;
        }
    });
    
    xhr.addEventListener('load', () => {
        if (xhr.status === 200) {
            progressBar.style.width = '100%';
            progressBar.textContent = '100%';
            progressBar.style.background = 'linear-gradient(90deg, #4CAF50, #8BC34A)';
            statusText.textContent = t('upload_complete_restarting_device');
            
            // Wait a bit then refresh page
            setTimeout(() => {
                statusText.textContent = t('waiting_device_restart');
                // Try to reconnect after restart
                let attempts = 0;
                const checkConnection = setInterval(() => {
                    attempts++;
                    fetch('/status', { method: 'GET', cache: 'no-store' })
                        .then(res => {
                            if (res.ok) {
                                clearInterval(checkConnection);
                                statusText.textContent = t('device_restarted_successfully');
                                setTimeout(() => location.reload(), 1000);
                            }
                        })
                        .catch(() => {
                            statusText.textContent = `Waiting for device... (${attempts}/30)`;
                        });
                    
                    if (attempts > 30) {
                        clearInterval(checkConnection);
                        statusText.textContent = t('device_may_have_restarted_refresh');
                    }
                }, 2000);
            }, 3000);
        } else {
            progressBar.style.background = '#f44336';
            statusText.textContent = t('upload_failed') + ': ' + (xhr.responseText || t('unknown_error'));
        }
    });
    
    xhr.addEventListener('error', () => {
        progressBar.style.background = '#f44336';
        statusText.textContent = t('connection_error_try_again');
    });
    
    xhr.addEventListener('abort', () => {
        statusText.textContent = t('upload_cancelled');
    });
    
    xhr.open('POST', '/update');
    xhr.setRequestHeader('X-SolarDiverter', '1');
    xhr.send(formData);
}

// ============================================================
// SPIFFS UPDATE (OTA)
// ============================================================
function uploadSPIFFS() {
    const fileInput = document.getElementById('spiffs-file');
    const progressDiv = document.getElementById('spiffs-upload-progress');
    const progressBar = document.getElementById('spiffs-progress-bar');
    const statusText = document.getElementById('spiffs-upload-status');
    
    if (!fileInput.files || fileInput.files.length === 0) {
        alert(t('select_spiffs_file'));
        return;
    }
    
    const file = fileInput.files[0];
    
    if (!file.name.toLowerCase().endsWith('.bin')) {
        alert(t('invalid_bin_file'));
        return;
    }
    
    // SPIFFS can be up to 1.4MB
    if (file.size > MAX_SPIFFS_SIZE_BYTES) {
        alert(t('file_too_large_1_5mb'));
        return;
    }
    
    if (!confirm(t('spiffs_confirm_upload') + `\n\n${file.name} (${(file.size / 1024).toFixed(1)} KB)`)) {
        return;
    }
    
    progressDiv.style.display = 'block';
    progressBar.style.width = '0%';
    progressBar.textContent = '0%';
    statusText.textContent = t('preparing_upload');
    
    const formData = new FormData();
    formData.append('spiffs', file);
    
    const xhr = new XMLHttpRequest();
    
    xhr.upload.addEventListener('progress', (e) => {
        if (e.lengthComputable) {
            const percent = Math.round((e.loaded / e.total) * 100);
            progressBar.style.width = percent + '%';
            progressBar.textContent = percent + '%';
            statusText.textContent = `${t('uploading')} ${(e.loaded / 1024).toFixed(0)} / ${(e.total / 1024).toFixed(0)} KB`;
        }
    });
    
    xhr.addEventListener('load', () => {
        if (xhr.status === 200) {
            progressBar.style.width = '100%';
            progressBar.textContent = '100%';
            progressBar.style.background = 'linear-gradient(90deg, #4CAF50, #8BC34A)';
            statusText.textContent = t('spiffs_upload_complete');
            
            setTimeout(() => {
                statusText.textContent = t('waiting_restart');
                let attempts = 0;
                const checkConnection = setInterval(() => {
                    attempts++;
                    fetch('/status', { method: 'GET', cache: 'no-store' })
                        .then(res => {
                            if (res.ok) {
                                clearInterval(checkConnection);
                                statusText.textContent = t('device_restarted_successfully');
                                setTimeout(() => location.reload(), 1000);
                            }
                        })
                        .catch(() => {
                            statusText.textContent = `A aguardar... (${attempts}/30)`;
                        });
                    
                    if (attempts > 30) {
                        clearInterval(checkConnection);
                        statusText.textContent = t('device_may_have_restarted_refresh');
                    }
                }, 2000);
            }, 3000);
        } else {
            progressBar.style.background = '#f44336';
            statusText.textContent = t('upload_failed') + ': ' + (xhr.responseText || t('unknown_error'));
        }
    });
    
    xhr.addEventListener('error', () => {
        progressBar.style.background = '#f44336';
        statusText.textContent = t('connection_error_try_again');
    });
    
    xhr.addEventListener('abort', () => {
        statusText.textContent = t('upload_cancelled');
    });
    
    xhr.open('POST', '/update-spiffs');
    xhr.setRequestHeader('X-SolarDiverter', '1');
    xhr.send(formData);
}


// ==== MODBUS SCANNER FUNCTIONS (PRO) - Async with polling ====

let scannerInProgress = false;
let scannerPollTimer = null;

function clearScannerResults(type) {
    if (type === 'slaves' || type === 'all') {
        const sr = document.getElementById('scanner-slaves-result');
        const sl = document.getElementById('scanner-slaves-list');
        if (sr) sr.style.display = 'none';
        if (sl) sl.innerHTML = '';
    }
    if (type === 'registers' || type === 'all') {
        const rr = document.getElementById('scanner-regs-result');
        const rl = document.getElementById('scanner-regs-list');
        if (rr) rr.style.display = 'none';
        if (rl) rl.innerHTML = '';
    }
}

function setScanButtonState(btnId, scanning) {
    const btn = document.getElementById(btnId);
    if (!btn) return;
    if (scanning) {
        btn.disabled = true;
        btn.dataset.origText = btn.textContent;
        btn.textContent = 'A procurar...';
        btn.style.opacity = '0.6';
    } else {
        btn.disabled = false;
        btn.textContent = btn.dataset.origText || btn.textContent;
        btn.style.opacity = '1';
    }
}

function stopScannerPolling() {
    if (scannerPollTimer) {
        clearInterval(scannerPollTimer);
        scannerPollTimer = null;
    }
}

async function pollScanProgress(scanType, btnId) {
    try {
        const resp = await fetch('/api/modbus_scanner/progress');
        if (!resp.ok) return;
        const progress = await resp.json();
        console.log('[Scanner] Progress:', progress);
        
        const pct = progress.percent || 0;
        const msg = progress.message || '';
        const state = progress.state;
        
        // States: 0=IDLE, 1=SCANNING_SLAVES, 2=SCANNING_REGISTERS, 3=ANALYZING, 4=COMPLETED, 5=CANCELLED, 6=ERROR
        if (state >= 4) {
            // Scan finished
            stopScannerPolling();
            
            if (state === 5) {
                showScannerProgress('Cancelado.');
                await new Promise(r => setTimeout(r, 1000));
            } else if (state === 6) {
                showScannerProgress('Erro: ' + msg);
                await new Promise(r => setTimeout(r, 2000));
            } else {
                // COMPLETED - fetch results
                showScannerProgress('Concluído (' + pct + '%)! A obter resultados...');
                try {
                    const resResp = await fetch('/api/modbus_scanner/results');
                    if (resResp.ok) {
                        const data = await resResp.json();
                        console.log('[Scanner] Results:', data);
                        if (scanType === 'slaves') {
                            displaySlaveResults(data);
                        } else {
                            displayRegisterResults(data);
                        }
                    }
                } catch (e) {
                    console.error('[Scanner] Failed to fetch results:', e);
                }
            }
            
            scannerInProgress = false;
            setScanButtonState(btnId, false);
            hideScannerProgress();
        } else {
            // Still scanning - update progress bar
            showScannerProgress(msg + ' (' + pct + '%)');
        }
    } catch (e) {
        console.error('[Scanner] Poll error:', e);
    }
}

async function scanModbusSlaves() {
    console.log('[Scanner] scanModbusSlaves() called');
    if (scannerInProgress) {
        alert('Scan já em progresso');
        return;
    }
    
    const ip = document.getElementById('scanner_ip').value.trim();
    const port = parseInt(document.getElementById('scanner_port').value) || 502;
    const slaveStart = parseInt(document.getElementById('scanner_slave_start').value) || 1;
    const slaveEnd = parseInt(document.getElementById('scanner_slave_end').value) || 10;
    
    if (!ip) {
        alert('Introduza o IP do dispositivo');
        return;
    }
    
    clearScannerResults('slaves');
    scannerInProgress = true;
    setScanButtonState('btn-scan-slaves', true);
    showScannerProgress('A iniciar scan de slaves ' + slaveStart + ' a ' + slaveEnd + '...');
    
    try {
        const response = await fetch('/api/modbus_scanner/slaves', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json', 'X-SolarDiverter': '1' },
            body: JSON.stringify({
                ip: ip,
                port: port,
                slave_start: slaveStart,
                slave_end: slaveEnd,
                timeout_ms: 2000,
                delay_ms: 100
            })
        });
        
        const data = await response.json();
        console.log('[Scanner] Start response:', data);
        
        if (!response.ok || data.error) {
            throw new Error(data.error || 'Failed to start scan');
        }
        
        // Start polling progress
        showScannerProgress('Scan iniciado! A procurar slaves...');
        scannerPollTimer = setInterval(() => pollScanProgress('slaves', 'btn-scan-slaves'), 800);
        
    } catch (err) {
        console.error('[Scanner] Error:', err);
        showScannerProgress('Erro: ' + err.message);
        await new Promise(r => setTimeout(r, 2000));
        scannerInProgress = false;
        setScanButtonState('btn-scan-slaves', false);
        hideScannerProgress();
    }
}

async function scanModbusRegisters() {
    console.log('[Scanner] scanModbusRegisters() called');
    if (scannerInProgress) {
        alert('Scan já em progresso');
        return;
    }
    
    const ip = document.getElementById('scanner_ip').value.trim();
    const port = parseInt(document.getElementById('scanner_port').value) || 502;
    const slaveId = parseInt(document.getElementById('scanner_slave_id').value) || 1;
    const regStart = parseInt(document.getElementById('scanner_reg_start').value) || 0;
    const regEnd = parseInt(document.getElementById('scanner_reg_end').value) || 100;
    const regType = document.getElementById('scanner_reg_type').value;
    const bitMode = document.getElementById('scanner_bit_mode').value;
    const detect32 = (bitMode === '32');
    
    if (!ip) {
        alert('Introduza o IP do dispositivo');
        return;
    }
    
    if (regEnd - regStart > 500) {
        if (!confirm('Range grande (' + (regEnd - regStart) + ' registos). Pode demorar. Continuar?')) {
            return;
        }
    }
    
    clearScannerResults('registers');
    scannerInProgress = true;
    setScanButtonState('btn-scan-registers', true);
    showScannerProgress('A iniciar scan de registos ' + regStart + ' a ' + regEnd + '...');
    
    try {
        const response = await fetch('/api/modbus_scanner/registers', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json', 'X-SolarDiverter': '1' },
            body: JSON.stringify({
                ip: ip,
                port: port,
                slave_id: slaveId,
                reg_start: regStart,
                reg_end: regEnd,
                reg_type: regType,
                scan_holding: regType === 'holding',
                scan_input: regType === 'input',
                detect_32bit: detect32,
                timeout_ms: 1000
            })
        });
        
        const data = await response.json();
        console.log('[Scanner] Start response:', data);
        
        if (!response.ok || data.error) {
            throw new Error(data.error || 'Failed to start scan');
        }
        
        // Start polling progress
        showScannerProgress('Scan iniciado! A ler registos...');
        scannerPollTimer = setInterval(() => pollScanProgress('registers', 'btn-scan-registers'), 800);
        
    } catch (err) {
        console.error('[Scanner] Error:', err);
        showScannerProgress('Erro: ' + err.message);
        await new Promise(r => setTimeout(r, 2000));
        scannerInProgress = false;
        setScanButtonState('btn-scan-registers', false);
        hideScannerProgress();
    }
}

async function cancelModbusScan() {
    try {
        const resp = await fetch('/api/modbus_scanner/cancel', { method: 'POST', headers: { 'X-SolarDiverter': '1' } });
        console.log('[Scanner] Cancel sent');
        showScannerProgress('A cancelar...');
        // Polling will detect CANCELLED state and clean up
    } catch (err) {
        console.error('Cancel failed:', err);
        stopScannerPolling();
        scannerInProgress = false;
        setScanButtonState('btn-scan-slaves', false);
        setScanButtonState('btn-scan-registers', false);
        hideScannerProgress();
    }
}

function showScannerProgress(text) {
    console.log('[Scanner] showScannerProgress:', text);
    const el = document.getElementById('scanner-progress');
    const textEl = document.getElementById('scanner-progress-text');
    if (el) {
        el.style.display = 'block';
        el.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
    }
    if (textEl) textEl.textContent = text;
}

function hideScannerProgress() {
    const el = document.getElementById('scanner-progress');
    if (el) el.style.display = 'none';
}

function displaySlaveResults(data) {
    const container = document.getElementById('scanner-slaves-result');
    const list = document.getElementById('scanner-slaves-list');
    
    if (!container || !list) return;
    
    container.style.display = 'block';
    
    // data is a flat array from slaveResultsToJson
    const slaves = Array.isArray(data) ? data : (data.slaves || []);
    const activeSlaves = slaves.filter(s => s.responds);
    if (activeSlaves.length === 0) {
        list.innerHTML = '<span style="color: #999;">Nenhum slave encontrado</span>';
        return;
    }
    
    let html = '<table style="width: 100%; border-collapse: collapse;">';
    html += '<tr style="background: var(--bx-neutral-2);"><th style="padding: 5px; text-align: left;">Slave ID</th><th style="padding: 5px; text-align: right;">Tempo Resposta</th></tr>';
    
    activeSlaves.forEach(slave => {
        html += '<tr>';
        html += '<td style="padding: 5px; border-bottom: 1px solid #eee;"><strong>' + slave.slave_id + '</strong></td>';
        html += '<td style="padding: 5px; text-align: right; border-bottom: 1px solid #eee;">' + slave.response_time_ms + ' ms</td>';
        html += '</tr>';
    });
    
    html += '</table>';
    html += '<p style="margin: 10px 0 0 0; font-size: 0.85em; color: #666;">Found ' + activeSlaves.length + ' active slave(s)</p>';
    
    list.innerHTML = html;
}

function displayRegisterResults(data) {
    const container = document.getElementById('scanner-regs-result');
    const list = document.getElementById('scanner-regs-list');
    
    if (!container || !list) return;
    
    container.style.display = 'block';
    
    const registers = data.registers || [];
    if (registers.length === 0) {
        list.innerHTML = '<span style="color: #999;">No registers found with valid data</span>';
        return;
    }
    
    const bitMode = document.getElementById('scanner_bit_mode') ? document.getElementById('scanner_bit_mode').value : '32';
    const is32 = (bitMode === '32');
    
    let html = '<table style="width: 100%; border-collapse: collapse; font-size: 0.9em;">';
    if (is32) {
        html += '<tr style="background: var(--bx-neutral-2);"><th style="padding: 5px; text-align: left;">Addr</th><th style="padding: 5px;">Tipo</th><th style="padding: 5px;">Raw 16</th><th style="padding: 5px;">Int16</th><th style="padding: 5px;">Raw 32</th><th style="padding: 5px;">Int32</th><th style="padding: 5px;">Float32</th><th style="padding: 5px;">Role</th></tr>';
    } else {
        html += '<tr style="background: var(--bx-neutral-2);"><th style="padding: 5px; text-align: left;">Addr</th><th style="padding: 5px;">Tipo</th><th style="padding: 5px;">Raw</th><th style="padding: 5px;">UInt16</th><th style="padding: 5px;">Int16</th><th style="padding: 5px;">Role</th></tr>';
    }
    
    registers.forEach(reg => {
        if (!reg.valid) return;
        const roleColor = reg.suggested_role && reg.suggested_role !== 'UNKNOWN' ? 'var(--ok)' : 'var(--text-faint)';
        const rawHex16 = reg.raw_value !== undefined ? '0x' + reg.raw_value.toString(16).toUpperCase().padStart(4, '0') : '-';
        html += '<tr style="border-bottom: 1px solid #eee;">';
        html += '<td style="padding: 5px;"><strong>' + reg.address + '</strong></td>';
        html += '<td style="padding: 5px; font-size: 0.85em;">' + (reg.reg_type || 'H') + '</td>';
        
        if (is32) {
            const rawHex32 = reg.raw32 !== undefined && reg.raw32 !== 0 ? '0x' + reg.raw32.toString(16).toUpperCase().padStart(8, '0') : '-';
            const int32Val = reg.as_int32 !== undefined ? reg.as_int32 : '-';
            const floatVal = reg.as_float32 !== undefined && reg.as_float32 !== 0 ? reg.as_float32.toFixed(2) : '-';
            html += '<td style="padding: 5px; font-family: monospace; font-size: 0.85em;">' + rawHex16 + '</td>';
            html += '<td style="padding: 5px;">' + (reg.as_int16 !== undefined ? reg.as_int16 : '-') + '</td>';
            html += '<td style="padding: 5px; font-family: monospace; font-size: 0.85em;">' + rawHex32 + '</td>';
            html += '<td style="padding: 5px;">' + int32Val + '</td>';
            html += '<td style="padding: 5px;">' + floatVal + '</td>';
        } else {
            html += '<td style="padding: 5px; font-family: monospace; font-size: 0.85em;">' + rawHex16 + '</td>';
            html += '<td style="padding: 5px;">' + (reg.as_uint16 !== undefined ? reg.as_uint16 : '-') + '</td>';
            html += '<td style="padding: 5px;">' + (reg.as_int16 !== undefined ? reg.as_int16 : '-') + '</td>';
        }
        
        html += '<td style="padding: 5px; color: ' + roleColor + '; font-size: 0.85em;">' + (reg.suggested_role || '-') + '</td>';
        html += '</tr>';
    });
    
    html += '</table>';
    html += '<p style="margin: 10px 0 0 0; font-size: 0.85em; color: #666;">' + registers.filter(r => r.valid).length + ' registo(s) com dados válidos</p>';
    
    list.innerHTML = html;
}


// ============================================================
// INITIALIZATION
// ============================================================
document.addEventListener('DOMContentLoaded', () => {
    // Initial calls
    loadI18n(); // Load translations first
    updateStatus();
    loadInverterProfiles();
    loadConfig();
    doScan();
    loadTimezoneData();
    fetchLogs(); // Initial log fetch
    initOTAHandlers(); // Initialize OTA upload handlers

    // Set intervals
    statusIntervalId = setInterval(updateStatus, STATUS_UPDATE_INTERVAL_MS); // store ID so OTA can pause polling
    // Log polling only when logs tab is visible
    setInterval(() => {
        const logTab = document.getElementById('log-content');
        if (logTab && logTab.offsetParent !== null) {
            fetchLogs();
        }
    }, 5000);

    // Form Handlers
    document.getElementById('control-form')?.addEventListener('submit', (e) => {
        if (e.target.tagName === 'FORM') {
            e.preventDefault();
            const formData = new FormData(e.target);
            let data = {};
            formData.forEach((value, key) => data[key] = value);

            e.target.querySelectorAll('input[type="checkbox"]').forEach(cb => {
                data[cb.name] = cb.checked;
            });

            // Determine if this form requested a restart after save
            const restartFlag = e.target.dataset.restart === '1' || e.target.dataset.restart === 'true';

            // saveConfig trata do bundling do 'source' se vir os campos type/ip/port
            saveConfig(data, restartFlag, true); // showPopup=true para formulários Save
        }
    });

    // Battery form handler
    document.getElementById('battery-form')?.addEventListener('submit', (e) => {
        e.preventDefault();
        const formData = new FormData(e.target);
        let data = {};
        formData.forEach((value, key) => data[key] = value);

        e.target.querySelectorAll('input[type="checkbox"]').forEach(cb => {
            data[cb.name] = cb.checked;
        });

        saveConfig(data, false, true);
    });
    
    // Update channel sensor dropdowns when sensor names change
    const sensorNameInputs = [
        'sensor-extra-name',
        'sensor-extra2-name',
        'sensor-extra3-name',
        'sensor-extra4-name',
        'sensor-extra5-name'
    ];
    sensorNameInputs.forEach(inputId => {
        const input = document.getElementById(inputId);
        if (input) {
            input.addEventListener('input', updateChannelSensorLabels);
        }
    });

    // Update visibility when sensor assignments change
    ['sensor-water', 'sensor-triac'].forEach(id => {
        const el = document.getElementById(id);
        if (el) el.addEventListener('change', updateMinTempSectionVisibility);
    });

    // Re-apply channel temp band lock when any sensor assignment changes
    ['sensor-water', 'sensor-triac', 'sensor-env', 'sensor-extra', 'sensor-extra2', 'sensor-extra3', 'sensor-extra4', 'sensor-extra5'].forEach(id => {
        const el = document.getElementById(id);
        if (el) el.addEventListener('change', () => {
            document.querySelectorAll('.channel-config').forEach(channelDiv => applyChannelTempSensorLock(channelDiv));
        });
    });

    // Source form handler (Meters tab)
    document.getElementById('source-form')?.addEventListener('submit', (e) => {
        e.preventDefault();
        const formData = new FormData(e.target);
        let data = {};
        formData.forEach((value, key) => data[key] = value);

        e.target.querySelectorAll('input[type="checkbox"]').forEach(cb => {
            data[cb.name] = cb.checked;
        });

        // Determine if this form requested a restart after save
        const restartFlag = e.target.dataset.restart === '1' || e.target.dataset.restart === 'true';

        // saveConfig trata do bundling do 'source' se vir os campos type/ip/port
        saveConfig(data, restartFlag, true); // showPopup=true para formulários Save
    });

    // PV secondary source form handlers (PRO)
    [1, 2].forEach(slot => {
        document.getElementById(`source-pv${slot}-form`)?.addEventListener('submit', (e) => {
            e.preventDefault();
            const payload = buildPvSourcePayload(slot);
            saveConfig(payload, true, true); // restart after save
        });
    });

    // AC Battery form handler (PRO)
    document.getElementById('battery-ac-form')?.addEventListener('submit', (e) => {
        e.preventDefault();
        const payload = buildBatteryAcPayload();
        saveConfig(payload, true, true);
    });
    document.getElementById('source_battery_enabled')?.addEventListener('change', toggleBatteryAcFields);

    // Load Meter form handler (PRO)
    document.getElementById('load-meter-form')?.addEventListener('submit', (e) => {
        e.preventDefault();
        const payload = {
            load_meter_enabled:  document.getElementById('load_meter_enabled')?.checked || false,
            load_meter_ip:       document.getElementById('load_meter_ip')?.value.trim() || '',
            load_meter_username: document.getElementById('load_meter_username')?.value.trim() || '',
            load_meter_password: document.getElementById('load_meter_password')?.value || '',
        };
        saveConfig(payload, false, true);
    });


    // WiFi form handler
    document.getElementById('wifi-form')?.addEventListener('submit', (e) => {
        e.preventDefault();
        const formData = new FormData(e.target);
        let data = {};
        formData.forEach((value, key) => data[key] = value);

        saveConfig(data, true, true); // restart=true, showPopup=true
    });

    // MQTT form handler
    document.getElementById('mqtt-form')?.addEventListener('submit', (e) => {
        e.preventDefault();
        const formData = new FormData(e.target);
        let data = {};
        formData.forEach((value, key) => data[key] = value);
        // Checkbox para mqtt_enabled
        data['mqtt_enabled'] = document.getElementById('mqtt-enable')?.checked || false;
        saveConfig(data, true, true); // restart=true, showPopup=true
    });

    // Network/IP settings form handler
    document.getElementById('network-form')?.addEventListener('submit', (e) => {
        e.preventDefault();
        const formData = new FormData(e.target);
        let data = {};
        formData.forEach((value, key) => data[key] = value);

        // Handle checkbox for wifi_dhcp
        data['wifi_dhcp'] = document.getElementById('wifi-dhcp')?.checked || false;

        saveConfig(data, true, true); // restart=true, showPopup=true
    });

    // Immediate save for PWM Mode radios
    document.getElementsByName('pwm_mode').forEach(radio => {
        radio.addEventListener('change', (e) => {
            const newMode = parseInt(e.target.value);
            lastModeChangeTime = Date.now(); // Set timestamp to block updates
            updateModeUI(newMode);
            updateModeButtons(newMode); // Sync Status buttons
            // Save silently without popup
            saveConfig({ pwm_mode: newMode }, false, false);
        });
    });

    // Immediate save for Manual PWM Slider (on release)
    const manualSlider = document.getElementById('pwm_manual_duty');
    if (manualSlider) {
        manualSlider.addEventListener('change', (e) => {
            saveConfig({ pwm_manual_duty: parseInt(e.target.value) }, false, false);
            // Sync status slider
            const statusSlider = document.getElementById('status-pwm-manual');
            if (statusSlider) statusSlider.value = e.target.value;
            const statusLabel = document.getElementById('status-manual-val');
            if (statusLabel) statusLabel.textContent = Math.round(parseInt(e.target.value) * 100 / 255);
        });
        // Update label while dragging
        manualSlider.addEventListener('input', (e) => {
            const val = parseInt(e.target.value);
            const label = document.getElementById('manual-val');
            if(label) label.textContent = Math.round(val * 100 / 255);
            // Sync status slider
            const statusSlider = document.getElementById('status-pwm-manual');
            if (statusSlider) statusSlider.value = val;
            const statusLabel = document.getElementById('status-manual-val');
            if (statusLabel) statusLabel.textContent = Math.round(val * 100 / 255);
        });
    }

    // Immediate save for Auto Limit Slider (on release)
    const autoSlider = document.getElementById('pwm_max_duty');
    if (autoSlider) {
        autoSlider.addEventListener('change', (e) => {
            saveConfig({ pwm_max_duty: parseInt(e.target.value) }, false, false);
            // Sync status slider
            const statusSlider = document.getElementById('status-pwm-max');
            if (statusSlider) statusSlider.value = e.target.value;
            const statusLabel = document.getElementById('status-auto-val');
            if (statusLabel) statusLabel.textContent = Math.round(parseInt(e.target.value) * 100 / 255);
        });
        // Update label while dragging
        autoSlider.addEventListener('input', (e) => {
            const val = parseInt(e.target.value);
            const label = document.getElementById('auto-limit-val');
            if(label) label.textContent = Math.round(val * 100 / 255);
            // Sync status slider
            const statusSlider = document.getElementById('status-pwm-max');
            if (statusSlider) statusSlider.value = val;
            const statusLabel = document.getElementById('status-auto-val');
            if (statusLabel) statusLabel.textContent = Math.round(val * 100 / 255);
        });
    }

    // Status Manual PWM Slider (syncs with Power Settings)
    const statusManualSlider = document.getElementById('status-pwm-manual');
    if (statusManualSlider) {
        statusManualSlider.addEventListener('change', (e) => {
            const val = parseInt(e.target.value);
            // Sync to Power Settings slider
            const mainSlider = document.getElementById('pwm_manual_duty');
            if (mainSlider) mainSlider.value = val;
            const mainLabel = document.getElementById('manual-val');
            if (mainLabel) mainLabel.textContent = Math.round(val * 100 / 255);
            saveConfig({ pwm_manual_duty: val }, false, false);
        });
        statusManualSlider.addEventListener('input', (e) => {
            const val = parseInt(e.target.value);
            const label = document.getElementById('status-manual-val');
            if (label) label.textContent = Math.round(val * 100 / 255);
            // Sync to Power Settings
            const mainSlider = document.getElementById('pwm_manual_duty');
            if (mainSlider) mainSlider.value = val;
            const mainLabel = document.getElementById('manual-val');
            if (mainLabel) mainLabel.textContent = Math.round(val * 100 / 255);
        });
    }

    // Status Auto Max PWM Slider (syncs with Power Settings)
    const statusAutoSlider = document.getElementById('status-pwm-max');
    if (statusAutoSlider) {
        statusAutoSlider.addEventListener('change', (e) => {
            const val = parseInt(e.target.value);
            // Sync to Power Settings slider
            const mainSlider = document.getElementById('pwm_max_duty');
            if (mainSlider) mainSlider.value = val;
            const mainLabel = document.getElementById('auto-limit-val');
            if (mainLabel) mainLabel.textContent = Math.round(val * 100 / 255);
            saveConfig({ pwm_max_duty: val }, false, false);
        });
        statusAutoSlider.addEventListener('input', (e) => {
            const val = parseInt(e.target.value);
            const label = document.getElementById('status-auto-val');
            if (label) label.textContent = Math.round(val * 100 / 255);
            // Sync to Power Settings
            const mainSlider = document.getElementById('pwm_max_duty');
            if (mainSlider) mainSlider.value = val;
            const mainLabel = document.getElementById('auto-limit-val');
            if (mainLabel) mainLabel.textContent = Math.round(val * 100 / 255);
        });
    }
});

// ============================================================
// PRO ACTIVATION GATING
// ============================================================

let _lastProState = null;

function updateProGating(proEnabled) {
    // Only update DOM if state changed
    if (_lastProState === proEnabled) return;
    _lastProState = proEnabled;

    // Modbus scanner stays hidden when not activated (it's a PRO tool)
    const scanner = document.getElementById('modbus-scanner-section');
    if (scanner) {
        scanner.style.display = proEnabled ? '' : 'none';
    }

    // Show/hide PRO banner in status tab
    const banner = document.getElementById('pro-banner');
    if (banner) {
        banner.style.display = proEnabled ? 'none' : '';
    }

    // Schedule cards 2-4 only available with PRO (card 1 always visible)
    for (let i = 1; i <= 3; i++) {
        const card = document.getElementById('sched-card-' + i);
        if (card) card.style.display = proEnabled ? '' : 'none';
    }

    // Sensor env + extra only available with PRO (water + triac always visible)
    const sensorEnv = document.getElementById('sensor-env-group');
    const sensorExtraName = document.getElementById('sensor-extra-name-group');
    const sensorExtra = document.getElementById('sensor-extra-group');
    if (sensorEnv) sensorEnv.style.display = proEnabled ? '' : 'none';
    if (sensorExtraName) sensorExtraName.style.display = proEnabled ? '' : 'none';
    if (sensorExtra) sensorExtra.style.display = proEnabled ? '' : 'none';

    // PRO: PWM manual and auto limited to 60% when not activated (same as LITE)
    const maxDuty255 = proEnabled ? 255 : 153; // 153 = 60% of 255
    const manualSlider = document.getElementById('pwm_manual_duty');
    const autoSlider = document.getElementById('pwm_max_duty');
    if (manualSlider) {
        manualSlider.max = maxDuty255;
        if (parseInt(manualSlider.value) > maxDuty255) manualSlider.value = maxDuty255;
        manualSlider.dispatchEvent(new Event('input'));
    }
    if (autoSlider) {
        autoSlider.max = maxDuty255;
        if (parseInt(autoSlider.value) > maxDuty255) autoSlider.value = maxDuty255;
        autoSlider.dispatchEvent(new Event('input'));
    }

    // PRO: Time-of-Use Tariff section locked when not activated
    const tariffSection = document.getElementById('tariff-section');
    if (tariffSection) {
        tariffSection.style.display = proEnabled ? '' : 'none';
    }

    // PRO activation card
    const statusBox = document.getElementById('pro-status-box');
    const statusText = document.getElementById('pro-status-text');
    const activateForm = document.getElementById('pro-activate-form');
    if (statusBox && statusText) {
        if (proEnabled) {
            statusBox.style.background = 'var(--bx-ok)';
            statusBox.style.border = '2px solid var(--ok)';
            statusText.innerHTML = '✅ <strong>PRO ATIVADO</strong> — Todas as funcionalidades desbloqueadas.';
            statusText.style.color = 'var(--ok)';
            if (activateForm) activateForm.style.display = 'none';
        } else {
            statusBox.style.background = 'var(--bx-amber)';
            statusBox.style.border = '2px solid var(--bx-amber-border)';
            statusText.innerHTML = '🔒 <strong>PRO NÃO ATIVADO</strong> — Funcionalidades limitadas. Apenas 1 agendamento e sensores básicos disponíveis.';
            statusText.style.color = 'var(--amber-text)';
            if (activateForm) activateForm.style.display = '';
        }
    }

    // Lock PWM Channels 2, 3, 4 when PRO not activated
    const container = document.getElementById('pwm-channels-container');
    if (container) {
        // Channels 2, 3, 4 = data-channel 1, 2, 3 (0-indexed)
        [1, 2, 3].forEach(chIdx => {
            const channelDiv = container.querySelector(`[data-channel="${chIdx}"]`);
            if (!channelDiv) return;

            if (!proEnabled) {
                // Lock channel
                channelDiv.classList.add('channel-locked');
                // Disable all inputs
                channelDiv.querySelectorAll('input, select, button').forEach(el => {
                    el.disabled = true;
                    el.style.opacity = '0.5';
                    el.style.cursor = 'not-allowed';
                });
                // Add lock overlay if not exists
                let lockOverlay = channelDiv.querySelector('.channel-lock-overlay');
                if (!lockOverlay) {
                    lockOverlay = document.createElement('div');
                    lockOverlay.className = 'channel-lock-overlay';
                    lockOverlay.innerHTML = `
                        <div class="lock-icon">🔒</div>
                        <div class="lock-title" data-i18n="channel_locked_title">🔒 Canal bloqueado</div>
                        <div class="lock-text" data-i18n="channel_locked_text">Este canal requer ativação PRO. Dirija-se à aba Sistema para ativar.</div>
                    `;
                    lockOverlay.style.cssText = 'position:absolute; top:0; left:0; right:0; bottom:0; background:rgba(255,255,255,0.95); display:flex; flex-direction:column; align-items:center; justify-content:center; gap:10px; border-radius:8px; z-index:10; padding:20px; text-align:center;';
                    const lockIcon = lockOverlay.querySelector('.lock-icon');
                    if (lockIcon) lockIcon.style.cssText = 'font-size:3em; opacity:0.3;';
                    const lockTitle = lockOverlay.querySelector('.lock-title');
                    if (lockTitle) lockTitle.style.cssText = 'font-size:1.1em; font-weight:bold; color:var(--amber-text);';
                    const lockText = lockOverlay.querySelector('.lock-text');
                    if (lockText) lockText.style.cssText = 'font-size:0.9em; color:#666; max-width:80%;';
                    
                    // Position channel relative for overlay
                    channelDiv.style.position = 'relative';
                    channelDiv.appendChild(lockOverlay);
                    // Apply i18n to new overlay
                    if (typeof applyI18n === 'function') applyI18n();
                }
            } else {
                // Unlock channel
                channelDiv.classList.remove('channel-locked');
                // Enable all inputs
                channelDiv.querySelectorAll('input, select, button').forEach(el => {
                    el.disabled = false;
                    el.style.opacity = '';
                    el.style.cursor = '';
                });
                // Remove lock overlay
                const lockOverlay = channelDiv.querySelector('.channel-lock-overlay');
                if (lockOverlay) lockOverlay.remove();
            }
        });
    }
}

function copyChipId() {
    const chipId = document.getElementById('pro-chip-id');
    if (!chipId || chipId.textContent === '--') return;
    const text = chipId.textContent;
    const ta = document.createElement('textarea');
    ta.value = text;
    ta.style.position = 'fixed';
    ta.style.opacity = '0';
    document.body.appendChild(ta);
    ta.focus();
    ta.select();
    try { document.execCommand('copy'); } catch(e) {}
    document.body.removeChild(ta);
    const btn = chipId.nextElementSibling;
    if (btn) { const orig = btn.textContent; btn.textContent = '✅ Copiado!'; setTimeout(() => btn.textContent = orig, 2000); }
}

function activatePro() {
    const keyInput = document.getElementById('pro-key-input');
    const resultDiv = document.getElementById('pro-activate-result');
    if (!keyInput || !keyInput.value.trim()) {
        if (resultDiv) {
            resultDiv.style.display = '';
            resultDiv.style.background = 'var(--danger-bg)';
            resultDiv.style.color = 'var(--danger)';
            resultDiv.textContent = 'Introduza a chave de ativação.';
        }
        return;
    }

    const key = keyInput.value.trim();
    fetch('/activate', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json', 'X-SolarDiverter': '1' },
        body: JSON.stringify({ key: key })
    })
    .then(res => res.json())
    .then(data => {
        if (resultDiv) {
            resultDiv.style.display = '';
            if (data.status === 'ok') {
                resultDiv.style.background = 'var(--bx-ok)';
                resultDiv.style.color = 'var(--ok)';
                resultDiv.textContent = '✅ ' + (data.message || 'PRO ativado com sucesso!');
                _lastProState = null; // Force UI refresh
                updateStatus(); // Refresh all
            } else {
                resultDiv.style.background = 'var(--danger-bg)';
                resultDiv.style.color = 'var(--danger)';
                resultDiv.textContent = '❌ ' + (data.message || 'Chave inválida.');
            }
        }
    })
    .catch(err => {
        if (resultDiv) {
            resultDiv.style.display = '';
            resultDiv.style.background = 'var(--danger-bg)';
            resultDiv.style.color = 'var(--danger)';
            resultDiv.textContent = '❌ Erro de comunicação: ' + err.message;
        }
    });
}

// ============================================================
// TARIFF UI HELPERS
// ============================================================
function onTariffTypeChange() {
    const type = parseInt(document.getElementById('tariff_type')?.value) || 0;
    const opts = document.getElementById('tariff-options');
    const svazio = document.getElementById('tariff-super-vazio');
    if (opts) opts.style.display = type > 0 ? 'block' : 'none';
    if (svazio) svazio.style.display = type === 2 ? 'block' : 'none';
}

// ============================================================
// BOOST CONTROL
// ============================================================
function toggleBoostPanel() {
    const panel = document.getElementById('boost-inline-panel');
    if (panel) panel.style.display = panel.style.display === 'none' ? 'block' : 'none';
}

// Persistir potência/duração globais do Boost quando o utilizador altera os
// sliders — sem isto o valor só era guardado ao ativar o Boost e voltava ao
// default (80%) no reboot.
function saveBoostDefaults() {
    const durEl = document.getElementById('boost-duration');
    const dutyEl = document.getElementById('boost-duty');
    const body = {};
    if (durEl) body.boost_duration_min = parseInt(durEl.value) || 0;
    if (dutyEl) body.boost_duty_pct = parseInt(dutyEl.value) || 0;
    fetch('/config', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json', 'X-SolarDiverter': '1' },
        body: JSON.stringify(body)
    }).catch(() => { /* silencioso — o valor é persistido pelo firmware */ });
}

function sendBoost() {
    const dur = parseInt(document.getElementById('boost-duration')?.value) || 120;
    const duty = parseInt(document.getElementById('boost-duty')?.value) || 100;
    fetch('/api/boost', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json', 'X-SolarDiverter': '1' },
        body: JSON.stringify({ duration_min: dur, duty_pct: duty })
    }).then(r => r.json()).then(d => {
        const inlineStatus = document.getElementById('boost-inline-status');
        if (inlineStatus) inlineStatus.textContent = d.status === 'ok' ? 'Boost activado: ' + dur + ' min a ' + duty + '%' : 'Erro';
    }).catch(e => {
        const inlineStatus = document.getElementById('boost-inline-status');
        if (inlineStatus) inlineStatus.textContent = 'Erro: ' + e.message;
    });
}

function cancelBoost() {
    fetch('/api/boost', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json', 'X-SolarDiverter': '1' },
        body: JSON.stringify({ duration_min: 0 })
    }).then(r => r.json()).then(d => {
        const inlineStatus = document.getElementById('boost-inline-status');
        if (inlineStatus) inlineStatus.textContent = d.status === 'ok' ? 'Boost cancelado.' : 'Erro';
    }).catch(e => {
        const inlineStatus = document.getElementById('boost-inline-status');
        if (inlineStatus) inlineStatus.textContent = 'Erro: ' + e.message;
    });
}

// ============================================================
// ENERGY HISTORY CHARTS
// ============================================================
let energyChartTimer = null;

// --- Tema escuro/claro ---
function themeChartColor(name, fallback) {
    try {
        const v = getComputedStyle(document.documentElement).getPropertyValue('--' + name).trim();
        return v || fallback;
    } catch (e) { return fallback; }
}

function applyTheme(theme) {
    const isLight = (theme === 'light');
    document.documentElement.setAttribute('data-theme', isLight ? 'light' : 'dark');
    const btn = document.getElementById('theme-toggle');
    if (btn) btn.textContent = isLight ? '🌙' : '☀️';
    const sel = document.getElementById('ui_theme');
    if (sel) sel.value = isLight ? 'light' : 'dark';
    try { localStorage.setItem('sd-theme', isLight ? 'light' : 'dark'); } catch (e) {}
    // Redesenhar gráficos com as cores do novo tema
    if (typeof fetchEnergyHistory === 'function') fetchEnergyHistory();
}

// Guarda o tema no firmware (config.json) para aplicar em qualquer navegador/dispositivo
function persistTheme(theme) {
    try {
        fetch('/config', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json', 'X-SolarDiverter': '1' },
            body: JSON.stringify({ ui_theme: theme })
        }).catch(() => {});
    } catch (e) {}
}

function toggleTheme() {
    const cur = document.documentElement.getAttribute('data-theme');
    const next = (cur === 'light') ? 'dark' : 'light';
    applyTheme(next);
    persistTheme(next);
}

// Chamado pelo selector de tema na aba Sistema
function onThemeChange(value) {
    const theme = (value === 'light') ? 'light' : 'dark';
    applyTheme(theme);
    persistTheme(theme);
}

(function initTheme() {
    let saved = 'dark';
    try { saved = localStorage.getItem('sd-theme') || 'dark'; } catch (e) {}
    applyTheme(saved);
})();

function fetchEnergyHistory() {
    fetch('/api/energy_history')
        .then(r => r.json())
        .then(data => {
            const hourly = data.hourly || [];
            const daily  = data.daily  || [];
            // Bar charts
            if (hourly.length) {
                document.getElementById('chart-hourly').style.display = '';
                document.getElementById('chart-hourly-empty').style.display = 'none';
                let hourlyLabels = null;
                if (data.hourly_ts) {
                    hourlyLabels = hourly.map((_, i) => {
                        const t = new Date((data.hourly_ts + i * 3600) * 1000);
                        const h = t.getHours();
                        return h === 0
                            ? t.getDate().toString().padStart(2,'0') + '/' + (t.getMonth()+1).toString().padStart(2,'0')
                            : h + 'h';
                    });
                }
                drawBarChart('chart-hourly', hourly, 'Wh', '#c9a86b', hourlyLabels);
            } else {
                document.getElementById('chart-hourly').style.display = 'none';
                document.getElementById('chart-hourly-empty').style.display = '';
            }
            if (daily.length) {
                document.getElementById('chart-daily').style.display = '';
                document.getElementById('chart-daily-empty').style.display = 'none';
                drawBarChart('chart-daily', daily, 'Wh', '#5fc98f', data.daily_dates || []);
            } else {
                document.getElementById('chart-daily').style.display = 'none';
                document.getElementById('chart-daily-empty').style.display = '';
            }
            // SOC line chart
            if (data.soc && data.soc.length) {
                document.getElementById('soc-chart-section').style.display = '';
                drawLineChart('chart-soc', data.soc, '%', '#3fb3d1', 0, 100);
            } else {
                document.getElementById('soc-chart-section').style.display = 'none';
            }
            // Combined power chart (PV + Grid + Resistência + Temperatura)
            const hasPowerData = (data.load_power && data.load_power.length) ||
                                  (data.pv_power   && data.pv_power.length)   ||
                                  (data.grid_power  && data.grid_power.length);
            if (hasPowerData) {
                document.getElementById('power-chart-section').style.display = '';
                const powerSeries = [
                    { values: data.pv_power   || [], color: '#d3b46b', label: 'PV' },
                    { values: data.grid_power  || [], color: '#3fb3d1', label: t('flow_grid') }
                ];
                // Per-channel series (only for enabled channels) — v1.3.0
                const chColors = ['#8f86c9', '#5ba8cf', '#cf9f7f', '#5fc9a8'];
                if (Array.isArray(data.channels_meta)) {
                    data.channels_meta.forEach(meta => {
                        const arr = data['ch' + meta.index + '_power'];
                        if (Array.isArray(arr) && arr.length) {
                            const lbl = (meta.name && meta.name.length) ? meta.name : ((t('channel') || 'Canal') + ' ' + (meta.index + 1));
                            powerSeries.push({
                                values: arr,
                                color:  chColors[meta.index % chColors.length],
                                label:  lbl,
                                dashed: true
                            });
                        }
                    });
                }
                if (data.temp_water_history && data.temp_water_history.length) {
                    powerSeries.push({ values: data.temp_water_history, color: '#5fc98f', label: t('chart_water_temp'), yAxis: 'right' });
                }
                drawMultiLineChart('chart-power', powerSeries, 15, data.power_ts || null);
            } else {
                document.getElementById('power-chart-section').style.display = 'none';
            }
        })
        .catch(() => {});
}

function drawBarChart(canvasId, values, unit, color, labels) {
    const canvas = document.getElementById(canvasId);
    if (!canvas) return;
    const ctx = canvas.getContext('2d');
    const W = canvas.width, H = canvas.height;
    const hasLabels = labels && labels.length === values.length;
    const PAD_L = 48, PAD_T = 6, PAD_B = hasLabels ? 20 : 6;
    const plotH = H - PAD_T - PAD_B;
    ctx.clearRect(0, 0, W, H);
    if (!values.length) return;
    const max = Math.max(...values, 1);
    // Nice round max for Y scale
    const mag = Math.pow(10, Math.floor(Math.log10(max)));
    const niceMax = Math.ceil(max / mag) * mag;
    const barW = Math.max(2, (W - PAD_L - 4) / values.length - 1);
    // Horizontal grid lines at 0%, 50%, 100%
    ctx.font = 'bold 10px sans-serif'; ctx.textAlign = 'right'; ctx.fillStyle = themeChartColor('chart-text-strong', '#cbd5e1');
    [0, 0.5, 1].forEach(pct => {
        const y = PAD_T + plotH - pct * plotH;
        const lbl = pct === 0 ? '0' : pct === 1 ? (niceMax >= 1000 ? (niceMax/1000).toFixed(1)+'k' : niceMax.toFixed(0)) + unit
                                                 : (niceMax/2 >= 1000 ? (niceMax/2000).toFixed(1)+'k' : (niceMax/2).toFixed(0)) + unit;
        ctx.fillText(lbl, PAD_L - 4, y + (pct === 0 ? -2 : 4));
        ctx.strokeStyle = pct === 0 ? themeChartColor('chart-grid-strong', '#3b4d6e') : themeChartColor('chart-grid', '#22304c'); ctx.lineWidth = 1;
        ctx.beginPath(); ctx.moveTo(PAD_L, y); ctx.lineTo(W, y); ctx.stroke();
    });
    // Bars + X labels
    const labelStep = hasLabels ? Math.max(1, Math.ceil(values.length / 10)) : 0;
    ctx.font = 'bold 9px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = themeChartColor('chart-text', '#94a3b8');
    for (let i = 0; i < values.length; i++) {
        const bH = (values[i] / niceMax) * plotH;
        const x = PAD_L + i * (barW + 1);
        ctx.fillStyle = color;
        ctx.fillRect(x, PAD_T + plotH - bH, barW, bH);
        // X axis date label (every labelStep bars)
        if (hasLabels && i % labelStep === 0) {
            ctx.fillStyle = themeChartColor('chart-text', '#94a3b8');
            ctx.fillText(labels[i], x + barW / 2, H - 4);
        }
    }
}

function drawLineChart(canvasId, values, unit, color, yMin, yMax) {
    const canvas = document.getElementById(canvasId);
    if (!canvas) return;
    const ctx = canvas.getContext('2d');
    const W = canvas.width, H = canvas.height;
    const PAD_L = 36, PAD_R = 8, PAD_T = 14, PAD_B = 18;
    const plotW = W - PAD_L - PAD_R;
    const plotH = H - PAD_T - PAD_B;
    ctx.clearRect(0, 0, W, H);

    const valid = values.filter(v => v !== null && v !== undefined);
    if (!valid.length) return;

    const lo = yMin !== undefined ? yMin : Math.min(...valid);
    const hi = yMax !== undefined ? yMax : Math.max(...valid, lo + 1);
    const range = hi - lo || 1;

    const toY = v => PAD_T + plotH - ((v - lo) / range) * plotH;
    const toX = i => PAD_L + (i / (values.length - 1 || 1)) * plotW;

    // Grid lines at nice intervals
    ctx.lineWidth = 1;
    ctx.font = 'bold 10px sans-serif'; ctx.textAlign = 'right';
    const gridStep = Math.ceil((hi - lo) / 4 / 10) * 10 || 25;
    for (let v = lo; v <= hi; v += gridStep) {
        const y = toY(v);
        ctx.strokeStyle = v === 0 ? themeChartColor('chart-grid-strong', '#3b4d6e') : themeChartColor('chart-grid', '#22304c');
        ctx.beginPath(); ctx.moveTo(PAD_L, y); ctx.lineTo(W - PAD_R, y); ctx.stroke();
        ctx.fillStyle = themeChartColor('chart-text-strong', '#cbd5e1');
        ctx.fillText(v + unit, PAD_L - 3, y + 4);
    }

    // X axis label (hour markers)
    ctx.fillStyle = themeChartColor('chart-text', '#94a3b8'); ctx.font = 'bold 9px sans-serif'; ctx.textAlign = 'center';
    const step = Math.ceil(values.length / 6);
    for (let i = 0; i < values.length; i += step) {
        const ago = Math.round((values.length - 1 - i) * 0.5);
        ctx.fillText(ago > 0 ? '-' + ago + 'h' : t('chart_now'), toX(i), H - 3);
    }

    // Line
    ctx.strokeStyle = color; ctx.lineWidth = 2; ctx.lineJoin = 'round';
    ctx.beginPath();
    let started = false;
    for (let i = 0; i < values.length; i++) {
        if (values[i] === null || values[i] === undefined) { started = false; continue; }
        const x = toX(i), y = toY(values[i]);
        if (!started) { ctx.moveTo(x, y); started = true; }
        else ctx.lineTo(x, y);
    }
    ctx.stroke();

    // Fill area below line
    ctx.globalAlpha = 0.12;
    ctx.fillStyle = color;
    ctx.beginPath();
    started = false;
    let lastX = PAD_L;
    for (let i = 0; i < values.length; i++) {
        if (values[i] === null || values[i] === undefined) { started = false; continue; }
        const x = toX(i), y = toY(values[i]);
        if (!started) { ctx.moveTo(x, PAD_T + plotH); ctx.lineTo(x, y); started = true; }
        else ctx.lineTo(x, y);
        lastX = x;
    }
    if (started) { ctx.lineTo(lastX, PAD_T + plotH); ctx.closePath(); ctx.fill(); }
    ctx.globalAlpha = 1.0;
}

function drawMultiLineChart(canvasId, series, intervalMin, startTs) {
    const canvas = document.getElementById(canvasId);
    if (!canvas) return;
    const ctx = canvas.getContext('2d');
    const W = canvas.width, H = canvas.height;

    // Separate series by Y axis
    const leftSeries  = series.filter(s => s.yAxis !== 'right');
    const rightSeries = series.filter(s => s.yAxis === 'right');
    const hasRight = rightSeries.some(s => s.values && s.values.some(v => v !== null && v !== undefined));

    const PAD_L = 50, PAD_R = hasRight ? 46 : 10, PAD_T = 26, PAD_B = 22;
    const plotW = W - PAD_L - PAD_R;
    const plotH = H - PAD_T - PAD_B;
    ctx.clearRect(0, 0, W, H);

    // Helper: compute nice axis range
    function niceRange(vals) {
        const clean = vals.filter(v => v !== null && v !== undefined);
        if (!clean.length) return null;
        let lo = Math.min(...clean), hi = Math.max(...clean);
        if (hi === lo) { lo -= 1; hi += 1; }
        const range = hi - lo;
        const mag = Math.pow(10, Math.floor(Math.log10(range || 100)));
        const step = Math.max(mag, Math.ceil(range / (mag * 4)) * mag);
        return { lo: Math.floor(lo / step) * step, hi: Math.ceil(hi / step) * step, step };
    }

    // Left axis (power W)
    const leftVals = [];
    let maxLen = 0;
    leftSeries.forEach(s => {
        if (s.values.length > maxLen) maxLen = s.values.length;
        s.values.forEach(v => { if (v !== null && v !== undefined) leftVals.push(v); });
    });
    if (!leftVals.length || maxLen < 2) return;
    const L = niceRange(leftVals) || { lo: 0, hi: 1000, step: 200 };
    const toYL = v => PAD_T + plotH - ((v - L.lo) / (L.hi - L.lo || 1)) * plotH;

    // Right axis (temperature °C)
    let toYR = null, R = null;
    if (hasRight) {
        const rightVals = [];
        rightSeries.forEach(s => {
            if (s.values.length > maxLen) maxLen = s.values.length;
            s.values.forEach(v => { if (v !== null && v !== undefined) rightVals.push(v); });
        });
        R = niceRange(rightVals) || { lo: 0, hi: 100, step: 20 };
        // Floor to 0 if close
        if (R.lo > 0 && R.lo < R.step) R.lo = 0;
        toYR = v => PAD_T + plotH - ((v - R.lo) / (R.hi - R.lo || 1)) * plotH;
    }

    const toX = i => PAD_L + (i / (maxLen - 1 || 1)) * plotW;

    // Vertical grid lines every 3h
    const xGridStep = Math.max(1, Math.round(180 / intervalMin));
    ctx.lineWidth = 1; ctx.setLineDash([2, 3]); ctx.strokeStyle = themeChartColor('chart-grid', '#22304c');
    for (let i = xGridStep; i < maxLen; i += xGridStep) {
        const x = toX(i);
        ctx.beginPath(); ctx.moveTo(x, PAD_T); ctx.lineTo(x, PAD_T + plotH); ctx.stroke();
    }
    ctx.setLineDash([]);

    // Left horizontal grid lines + labels
    ctx.font = '10px sans-serif'; ctx.textAlign = 'right';
    for (let v = L.lo; v <= L.hi; v += L.step) {
        const y = toYL(v);
        const isZero = v === 0;
        ctx.strokeStyle = isZero ? themeChartColor('chart-grid-strong', '#3b4d6e') : themeChartColor('chart-grid', '#22304c');
        ctx.lineWidth = isZero ? 1.5 : 1;
        ctx.beginPath(); ctx.moveTo(PAD_L, y); ctx.lineTo(W - PAD_R, y); ctx.stroke();
        ctx.fillStyle = themeChartColor('chart-text-strong', '#cbd5e1');
        const lbl = Math.abs(v) >= 1000 ? (v / 1000).toFixed(1) + 'kW' : v + 'W';
        ctx.fillText(lbl, PAD_L - 3, y + 3);
    }

    // Right axis labels (°C)
    if (hasRight && R) {
        ctx.textAlign = 'left'; ctx.fillStyle = '#16a34a';
        for (let v = R.lo; v <= R.hi; v += R.step) {
            const y = toYR(v);
            ctx.fillText(v + '°', W - PAD_R + 3, y + 3);
        }
    }

    // X axis labels
    ctx.fillStyle = themeChartColor('chart-text', '#94a3b8'); ctx.font = '9px sans-serif'; ctx.textAlign = 'center';
    const xLabelStep = Math.max(1, Math.ceil(maxLen / 8));
    for (let i = 0; i < maxLen; i += xLabelStep) {
        let lbl;
        if (startTs) {
            const t = new Date((startTs + i * intervalMin * 60) * 1000);
            const h = t.getHours(), m = t.getMinutes();
            if (h === 0 && m < intervalMin) lbl = t.getDate().toString().padStart(2,'0') + '/' + (t.getMonth()+1).toString().padStart(2,'0');
            else lbl = h.toString().padStart(2,'0') + 'h';
        } else {
            const minAgo = (maxLen - 1 - i) * intervalMin;
            lbl = minAgo === 0 ? t('chart_now') : minAgo >= 60 ? '-' + Math.round(minAgo / 60) + 'h' : '-' + minAgo + 'm';
        }
        ctx.fillText(lbl, toX(i), H - 5);
    }

    // Draw all series
    const allSeries = [...leftSeries, ...rightSeries];
    allSeries.forEach(s => {
        if (!s.values || !s.values.length) return;
        const toY = s.yAxis === 'right' ? toYR : toYL;
        if (!toY) return;
        const zeroY = toY(s.yAxis === 'right' ? Math.max(R.lo, Math.min(0, R.hi)) : Math.max(L.lo, Math.min(0, L.hi)));

        ctx.globalAlpha = 0.10;
        ctx.fillStyle = s.color;
        ctx.beginPath();
        let started = false, lastX = PAD_L;
        for (let i = 0; i < s.values.length; i++) {
            const v = s.values[i];
            if (v === null || v === undefined) { started = false; continue; }
            const x = toX(i), y = toY(v);
            if (!started) { ctx.moveTo(x, zeroY); ctx.lineTo(x, y); started = true; }
            else ctx.lineTo(x, y);
            lastX = x;
        }
        if (started) { ctx.lineTo(lastX, zeroY); ctx.closePath(); ctx.fill(); }
        ctx.globalAlpha = 1.0;

        ctx.strokeStyle = s.color; ctx.lineWidth = 2; ctx.lineJoin = 'round';
        if (s.dashed) ctx.setLineDash([5, 3]);
        ctx.beginPath();
        started = false;
        for (let i = 0; i < s.values.length; i++) {
            const v = s.values[i];
            if (v === null || v === undefined) { started = false; continue; }
            const x = toX(i), y = toY(v);
            if (!started) { ctx.moveTo(x, y); started = true; } else ctx.lineTo(x, y);
        }
        ctx.stroke();
        if (s.dashed) ctx.setLineDash([]);
    });

    // Legend (top)
    ctx.font = 'bold 10px sans-serif'; ctx.textAlign = 'left';
    let lx = PAD_L;
    allSeries.forEach(s => {
        if (!s.values || !s.values.length) return;
        ctx.fillStyle = s.color;
        ctx.fillRect(lx, 7, 14, 8);
        ctx.fillStyle = '#222';
        ctx.fillText(s.label, lx + 17, 15);
        lx += ctx.measureText(s.label).width + 32;
    });
}

// Start energy chart polling (every 60s)
document.addEventListener('DOMContentLoaded', () => {
    fetchEnergyHistory();
    energyChartTimer = setInterval(fetchEnergyHistory, 60000);
});

