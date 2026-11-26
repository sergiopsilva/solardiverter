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
        } else if (text.includes('<')) {
            el.innerHTML = text;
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
const AUTH_REQUIRED_TYPES = ['freeds_http', 'solax_http', 'sma_webconnect_http'];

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
            if (pendingProfileId) {
                restoreInverterSelection(pendingProfileId);
                pendingProfileId = null;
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

    if (!model) {
        badgeContainer.style.display = 'none';
        return;
    }

    badgeContainer.style.display = 'block';
    
    if (model.tested) {
        testedBadge.style.display = 'inline-block';
        testingBadge.style.display = 'none';
    } else {
        testedBadge.style.display = 'none';
        testingBadge.style.display = 'inline-block';
    }
    
    batteryBadge.style.display = model.supports_battery ? 'inline-block' : 'none';
}

function applyModelPresets(model, brand, isRestoring = false) {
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

    // Protocol-based visibility
    const protocol = (model && model.protocol) ? model.protocol : brand.protocol;
    if (protocol === 'http' || protocol === 'sse' || protocol === 'none') {
        portGroup.style.display = 'none';
        idGroup.style.display = 'none';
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
    
    // Sigenergy hint visibility
    const sigenergyHint = document.getElementById('sigenergy-id-hint');
    if (sigenergyHint) {
        const isSigenergy = model && (model.type === 'sigenergy_tcp' || model.type === 'sigenergy');
        sigenergyHint.style.display = isSigenergy ? 'block' : 'none';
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

function updateLoadMeterStatus(data) {
    const liveDiv = document.getElementById('load-meter-live');
    const powerSpan = document.getElementById('load-meter-power');
    if (!liveDiv || !powerSpan) return;
    if (data.load_meter_enabled && data.load_power_from_meter) {
        powerSpan.textContent = Math.round(data.load_power || 0);
        liveDiv.style.display = 'flex';
    } else {
        liveDiv.style.display = 'none';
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
                if (data.source_ip && data.source_ip !== '') {
                    sourceName += ' (' + data.source_ip + ')';
                }
                sourceElement.textContent = sourceName;
                // Show red (offline) if data timeout or source error
                if (data.data_timeout === true) {
                    sourceElement.className = 'value offline';
                    sourceElement.textContent = sourceName + ' - TIMEOUT';
                } else if (data.source_error === true) {
                    sourceElement.className = 'value offline';
                    sourceElement.textContent = sourceName + ' - ERRO';
                } else {
                    sourceElement.className = 'value online';
                }
            }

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

            // Load Meter live reading
            updateLoadMeterStatus(data);
            
            // Potências por Fase (sistemas trifásicos)
            const phaseSection = document.getElementById('phase-power-section');
            if (phaseSection) {
                if (data.has_phase_data) {
                    phaseSection.style.display = 'block';
                    
                    const p1 = Math.round(data.phase1_power || 0);
                    const p2 = Math.round(data.phase2_power || 0);
                    const p3 = Math.round(data.phase3_power || 0);
                    const margin = data.phase_margin !== undefined ? Math.round(data.phase_margin) : null;
                    
                    document.getElementById('phase1-power').textContent = p1 + ' W';
                    document.getElementById('phase2-power').textContent = p2 + ' W';
                    document.getElementById('phase3-power').textContent = p3 + ' W';
                    document.getElementById('phase-margin').textContent = margin !== null ? margin + ' W' : '-- W';
                    
                    // Colorir fases conforme importação/exportação
                    document.getElementById('phase1-power').style.color = p1 > 10 ? '#e53935' : p1 < -10 ? '#43a047' : '#666';
                    document.getElementById('phase2-power').style.color = p2 > 10 ? '#e53935' : p2 < -10 ? '#43a047' : '#666';
                    document.getElementById('phase3-power').style.color = p3 > 10 ? '#e53935' : p3 < -10 ? '#43a047' : '#666';
                    
                    // Calcular desequilíbrio de fases (%)
                    const avg = (Math.abs(p1) + Math.abs(p2) + Math.abs(p3)) / 3;
                    const maxDev = Math.max(Math.abs(p1 - avg), Math.abs(p2 - avg), Math.abs(p3 - avg));
                    const imbalance = avg > 50 ? Math.min(100, Math.round((maxDev / avg) * 100)) : 0;
                    
                    document.getElementById('phase-imbalance-pct').textContent = imbalance + '%';
                    document.getElementById('phase-imbalance-bar').style.width = imbalance + '%';
                } else {
                    phaseSection.style.display = 'none';
                }
            }

            // Temps (with error indication)
            if (document.getElementById('temp-water-val') && data.temp_water !== undefined) {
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
            if (minTempAlertEl) {
                if (data.min_temp_safety_active === true) {
                    minTempAlertEl.style.display = 'block';
                } else {
                    minTempAlertEl.style.display = 'none';
                }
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
            
            // Update About tab version info
            if (data.firmware_version) {
                const versionEl = document.getElementById('about-version');
                if (versionEl) versionEl.textContent = 'V' + data.firmware_version;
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
                const chipEl = document.getElementById('about-chip-id');
                if (chipEl) chipEl.textContent = data.chip_id;
                // Also update PRO activation card
                const proChipEl = document.getElementById('pro-chip-id');
                if (proChipEl) proChipEl.textContent = data.chip_id;
            }
            
            // LITE activation gating
            updateProGating(data.lite_enabled);
            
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

    // PV (Solar) - vertical line from PV to Inverter
    const linePv = document.getElementById('line-pv');
    const valPv = document.getElementById('val-pv');
    const gaugePvVal = document.getElementById('gauge-pv-val');
    const solarP = Math.round(data.solar_power || 0);
    if (valPv) valPv.textContent = solarP + ' W';
    if (gaugePvVal) gaugePvVal.textContent = solarP + ' W';
    updateGauge('gauge-pv', (solarP / maxPvPower) * 100);
    if (linePv) {
        setFlowClass(linePv, solarP > 10 ? 'flow-green-vertical' : 'flow-inactive');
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

    // Casa <-> Inversor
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
        if (solarP > 10) { // Inversor -> Casa (GREEN, animação ←)
            setFlowClass(lineInv, 'flow-green-left');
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

    // Casa -> Diverter (PWM)
    const lineDiverter = document.getElementById('line-diverter');
    const valPwm = document.getElementById('val-pwm');
    const gaugeDivVal = document.getElementById('gauge-div-val');
    const pwmPercent = data.pwm_duty !== undefined ? Math.round((data.pwm_duty / 255) * 100) : 0;
    if (valPwm) valPwm.textContent = pwmPercent + '%';
    if (gaugeDivVal) gaugeDivVal.textContent = pwmPercent + '%';
    updateGauge('gauge-diverter', pwmPercent);
    if (lineDiverter) {
        setFlowClass(lineDiverter, pwmPercent > 0 ? 'flow-green' : 'flow-inactive');
    }

    // Diverter -> Resistência
    const lineRes = document.getElementById('line-res');
    const valRes = document.getElementById('val-res');
    const gaugeResVal = document.getElementById('gauge-res-val');
    const resPower = Math.round(data.load_power || 0);
    const usingRealMeter = !!(data.load_meter_enabled && data.load_power_from_meter);
    if (valRes) valRes.textContent = resPower + ' W';
    if (gaugeResVal) gaugeResVal.textContent = resPower + ' W';
    updateGauge('gauge-res', (resPower / maxResPower) * 100);
    if (lineRes) {
        setFlowClass(lineRes, resPower > 10 ? 'flow-green' : 'flow-inactive');
    }
    const realBadge = document.getElementById('flow-res-real-badge');
    if (realBadge) realBadge.style.display = usingRealMeter ? 'inline-block' : 'none';

    // Temperature in resistance box (water)
    const flowTempWater = document.getElementById('flow-temp-water');
    const flowTempValue = document.getElementById('flow-temp-value');
    if (flowTempWater && flowTempValue) {
        if (data.temp_water !== undefined && !data.water_sensor_error) {
            const tw = data.temp_water;
            flowTempValue.textContent = tw.toFixed(1) + '°C';
            flowTempWater.style.display = '';
            // Color by temperature — darker, more visible colors
            let tempColor;
            if (tw >= 53) tempColor = '#b71c1c';        // DARK RED — hot (>=53°C)
            else if (tw >= 45) tempColor = '#e65100';    // DARK ORANGE — warm
            else if (tw >= 30) tempColor = '#ef6c00';    // MEDIUM ORANGE — moderate
            else tempColor = '#0d47a1';                  // DARK BLUE — cool
            flowTempValue.style.color = tempColor;
        } else if (data.water_sensor_error) {
            flowTempValue.textContent = 'ERR!';
            flowTempWater.style.display = '';
            flowTempValue.style.color = '#b71c1c';
        } else {
            flowTempWater.style.display = 'none';
        }
    }

    // Temperature in diverter box (triac)
    const flowTempTriac = document.getElementById('flow-temp-triac');
    const flowTempTriacValue = document.getElementById('flow-temp-triac-value');
    if (flowTempTriac && flowTempTriacValue) {
        if (data.temp_triac !== undefined && !data.triac_sensor_error) {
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

    // Environment sensor
    if (flowTempEnvBox && flowTempEnvValue) {
        if (data.temp_env !== undefined && data.temp_env !== 0 && !data.env_sensor_error) {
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
        } else if (data.env_sensor_error) {
            flowTempEnvValue.textContent = 'ERR!';
            flowTempEnvBox.style.display = '';
            flowTempEnvValue.style.color = '#b71c1c';
            anyTempVisible = true;
        } else {
            flowTempEnvBox.style.display = 'none';
        }
    }

    // Extra sensor (custom name)
    if (flowTempExtraBox && flowTempExtraValue) {
        if (data.temp_extra !== undefined && data.temp_extra !== 0 && !data.extra_sensor_error) {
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
        } else if (data.extra_sensor_error) {
            flowTempExtraValue.textContent = 'ERR!';
            flowTempExtraBox.style.display = '';
            flowTempExtraValue.style.color = '#b71c1c';
            if (flowTempExtraLabel && data.extra_sensor_name) {
                flowTempExtraLabel.textContent = data.extra_sensor_name;
            }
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
        if (data.temp_extra2 !== undefined && data.temp_extra2 !== 0 && !data.extra2_sensor_error) {
            const tx2 = data.temp_extra2;
            flowTempExtra2Value.textContent = tx2.toFixed(1) + '°C';
            flowTempExtra2Box.style.display = '';
            if (flowTempExtra2Label && data.extra2_sensor_name) flowTempExtra2Label.textContent = data.extra2_sensor_name;
            let c = tx2 >= 50 ? '#b71c1c' : tx2 >= 35 ? '#e65100' : tx2 >= 20 ? '#2e7d32' : '#0d47a1';
            flowTempExtra2Value.style.color = c;
            anyTempVisible = true;
        } else if (data.extra2_sensor_error) {
            flowTempExtra2Value.textContent = 'ERR!';
            flowTempExtra2Box.style.display = '';
            flowTempExtra2Value.style.color = '#b71c1c';
            if (flowTempExtra2Label && data.extra2_sensor_name) flowTempExtra2Label.textContent = data.extra2_sensor_name;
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
        if (data.temp_extra3 !== undefined && data.temp_extra3 !== 0 && !data.extra3_sensor_error) {
            const tx3 = data.temp_extra3;
            flowTempExtra3Value.textContent = tx3.toFixed(1) + '°C';
            flowTempExtra3Box.style.display = '';
            if (flowTempExtra3Label && data.extra3_sensor_name) flowTempExtra3Label.textContent = data.extra3_sensor_name;
            let c = tx3 >= 50 ? '#b71c1c' : tx3 >= 35 ? '#e65100' : tx3 >= 20 ? '#2e7d32' : '#0d47a1';
            flowTempExtra3Value.style.color = c;
            anyTempVisible = true;
        } else if (data.extra3_sensor_error) {
            flowTempExtra3Value.textContent = 'ERR!';
            flowTempExtra3Box.style.display = '';
            flowTempExtra3Value.style.color = '#b71c1c';
            if (flowTempExtra3Label && data.extra3_sensor_name) flowTempExtra3Label.textContent = data.extra3_sensor_name;
            anyTempVisible = true;
        } else {
            flowTempExtra3Box.style.display = 'none';
        }
    }

    // Show/hide the entire temps row
    if (tempsRow) {
        tempsRow.style.display = anyTempVisible ? '' : 'none';
    }
}

function scanSensors() {
    fetch('/api/sensors/scan')
        .then(res => res.json())
        .then(sensors => {
             // sensors is array of {address: "...", temp: 25.0, role: "..."}
             const selects = ['sensor-water', 'sensor-triac', 'sensor-env', 'sensor-extra', 'sensor-extra2', 'sensor-extra3'];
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
    setValue('source_port', source.port);
    setValue('modbus_id', source.modbus_id);
    setValue('grid_reg', source.grid_reg);
    setValue('pv_reg', source.pv_reg);
    setValue('soc_reg', source.soc_reg);
    setValue('batt_power_reg', source.batt_power_reg);
    setValue('load_reg', source.load_reg);
    setValue('phase_count', source.phase_count || 1);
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

    const typeField = document.getElementById('source_type');
    if (typeField && source.type) {
        typeField.value = source.type;
    }
}

function loadConfig() {
    fetch('/config')
        .then(response => {
            if (!response.ok) throw new Error(`HTTP ${response.status}`);
            return response.json();
        })
        .then(data => {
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
                    
                    toggleSchedTempBand(i);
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
            
            // Auth config
            const authEnabled = document.getElementById('auth_enabled');
            if (authEnabled) {
                authEnabled.checked = data.auth_enabled || false;
                toggleAuthFields();
            }
            const authUser = document.getElementById('auth_username');
            if (authUser && data.auth_username) authUser.value = data.auth_username;
            // Don't populate password field (security)

            // Store power settings globally for energy flow visualization
            window.maxGridPowerConfig = data.max_import_power_w || 4000;
            window.maxLoadPowerConfig = data.pwm_rated_load_w || 2000;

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

            // Restore min temp safety settings
            const minTempEnabled = document.getElementById('min_temp_enabled');
            if (minTempEnabled) minTempEnabled.checked = data.min_temp_enabled || false;
            const minTempWater = document.getElementById('min_temp_water');
            if (minTempWater && data.min_temp_water !== undefined) minTempWater.value = data.min_temp_water;
            const minTempHyst = document.getElementById('min_temp_hysteresis');
            if (minTempHyst && data.min_temp_hysteresis !== undefined) minTempHyst.value = data.min_temp_hysteresis;
            const minTempPwm = document.getElementById('min_temp_pwm');
            if (minTempPwm && data.min_temp_pwm !== undefined) minTempPwm.value = data.min_temp_pwm;
            
            // Restore temperature band control settings
            const autoTempBandEnabled = document.getElementById('auto_temp_band_enabled');
            if (autoTempBandEnabled) autoTempBandEnabled.checked = data.auto_temp_band_enabled || false;
            const autoTempMin = document.getElementById('auto_temp_min');
            if (autoTempMin && data.auto_temp_min !== undefined) autoTempMin.value = data.auto_temp_min;
            const autoTempMax = document.getElementById('auto_temp_max');
            if (autoTempMax && data.auto_temp_max !== undefined) autoTempMax.value = data.auto_temp_max;
            
            const manualTempBandEnabled = document.getElementById('manual_temp_band_enabled');
            if (manualTempBandEnabled) manualTempBandEnabled.checked = data.manual_temp_band_enabled || false;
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
            
            // Restore PWM Multi-Channel Configuration
            const pwmPhaseShift = document.getElementById('pwm_phase_shift');
            if (pwmPhaseShift) pwmPhaseShift.checked = data.pwm_phase_shift !== false;
            const pwmCascade = document.getElementById('pwm_cascade_enabled');
            if (pwmCascade) pwmCascade.checked = !!data.pwm_cascade_enabled;
            
            if (data.pwm_channels && Array.isArray(data.pwm_channels)) {
                loadPWMChannels(data.pwm_channels);
            }

            // Load Meter
            const lmEnabled = document.getElementById('load_meter_enabled');
            if (lmEnabled) {
                lmEnabled.checked = data.load_meter_enabled || false;
                const lmFields = document.getElementById('load-meter-fields');
                if (lmFields) lmFields.style.display = data.load_meter_enabled ? '' : 'none';
            }
            const lmIp = document.getElementById('load_meter_ip');
            if (lmIp && data.load_meter_ip) lmIp.value = data.load_meter_ip;
            const lmUser = document.getElementById('load_meter_username');
            if (lmUser && data.load_meter_username) lmUser.value = data.load_meter_username;
            // Don't populate password for security
        })
        .catch(error => console.error('Error fetching config:', error));
}

// ============================================================
// PWM MULTI-CHANNEL CONFIGURATION
// ============================================================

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
            // Update visual state
            if (ch.enabled) {
                channelDiv.classList.add('enabled');
                if (fieldsDiv) fieldsDiv.style.display = 'block';
            } else {
                channelDiv.classList.remove('enabled');
                if (fieldsDiv) fieldsDiv.style.display = 'none';
            }
        }
        if (nameInput && ch.name) nameInput.value = ch.name;
        if (freqSelect && ch.frequency) freqSelect.value = ch.frequency;
        if (ratedLoadInput && ch.rated_load_w !== undefined) ratedLoadInput.value = ch.rated_load_w;
        const orderInput = channelDiv.querySelector('.ch-order');
        const spillOnInput = channelDiv.querySelector('.ch-spillover-on');
        const spillOffInput = channelDiv.querySelector('.ch-spillover-off');
        if (orderInput && ch.order !== undefined) orderInput.value = ch.order;
        if (spillOnInput && ch.spillover_on_pct !== undefined) spillOnInput.value = ch.spillover_on_pct;
        if (spillOffInput && ch.spillover_off_pct !== undefined) spillOffInput.value = ch.spillover_off_pct;
    });
    
    // Setup toggle listeners
    setupPWMChannelToggles();
}

function setupPWMChannelToggles() {
    const container = document.getElementById('pwm-channels-container');
    if (!container) return;
    
    container.querySelectorAll('.channel-config').forEach(channelDiv => {
        const enabledCheckbox = channelDiv.querySelector('.ch-enabled');
        const fieldsDiv = channelDiv.querySelector('.channel-fields');
        const header = channelDiv.querySelector('h4');
        
        if (enabledCheckbox) {
            enabledCheckbox.addEventListener('change', function() {
                if (this.checked) {
                    channelDiv.classList.add('enabled');
                    if (fieldsDiv) fieldsDiv.style.display = 'block';
                } else {
                    channelDiv.classList.remove('enabled');
                    if (fieldsDiv) fieldsDiv.style.display = 'none';
                }
            });
        }
        
        // Click on header toggles checkbox (except clicking the checkbox itself)
        if (header) {
            header.addEventListener('click', function(e) {
                if (e.target !== enabledCheckbox) {
                    enabledCheckbox.checked = !enabledCheckbox.checked;
                    enabledCheckbox.dispatchEvent(new Event('change'));
                }
            });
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
        
        channels.push({
            channel: channelIndex,
            enabled: enabledCheckbox ? enabledCheckbox.checked : false,
            name: nameInput ? nameInput.value : '',
            frequency: freqSelect ? parseFloat(freqSelect.value) : 10,
            rated_load_w: ratedLoadInput ? parseFloat(ratedLoadInput.value) : 2000,
            order: parseInt(channelDiv.querySelector('.ch-order')?.value) || (channelIndex + 1),
            spillover_on_pct: parseInt(channelDiv.querySelector('.ch-spillover-on')?.value) || 90,
            spillover_off_pct: parseInt(channelDiv.querySelector('.ch-spillover-off')?.value) || 80
        });
    });
    
    const phaseShift = document.getElementById('pwm_phase_shift');
    const cascadeChk = document.getElementById('pwm_cascade_enabled');
    const payload = {
        pwm_phase_shift: phaseShift ? phaseShift.checked : true,
        pwm_cascade_enabled: cascadeChk ? cascadeChk.checked : false,
        pwm_channels: channels
    };
    
    fetch('/config', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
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
    const extraNameEl = document.getElementById('sensor-extra-name');
    const extra2NameEl = document.getElementById('sensor-extra2-name');
    const extra3NameEl = document.getElementById('sensor-extra3-name');
    const triacMaxEl = document.getElementById('triac-max-temp');
    
    // Add saved addresses as options if they don't exist (fixes disappearing sensors on reload)
    if (sensors.water_id) addSensorOptionIfMissing(waterEl, sensors.water_id);
    if (sensors.triac_id) addSensorOptionIfMissing(triacEl, sensors.triac_id);
    if (sensors.env_id) addSensorOptionIfMissing(envEl, sensors.env_id);
    if (sensors.extra_id) addSensorOptionIfMissing(extraEl, sensors.extra_id);
    if (sensors.extra2_id) addSensorOptionIfMissing(extra2El, sensors.extra2_id);
    if (sensors.extra3_id) addSensorOptionIfMissing(extra3El, sensors.extra3_id);
    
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
    if (extraNameEl && sensors.extra_name) {
        extraNameEl.value = sensors.extra_name;
    }
    if (extra2NameEl && sensors.extra2_name) {
        extra2NameEl.value = sensors.extra2_name;
    }
    if (extra3NameEl && sensors.extra3_name) {
        extra3NameEl.value = sensors.extra3_name;
    }
    if (triacMaxEl && sensors.triac_max_temp !== undefined) {
        triacMaxEl.value = sensors.triac_max_temp;
    }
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
            phase_count: parseInt(formDataObject.phase_count) || 1,
            load_reg: parseInt(formDataObject.load_reg) || 0,
            grid_reg_l2: 0,
            grid_reg_l3: 0,
            load_reg_l2: 0,
            load_reg_l3: 0,
            scale_factor: parseFloat(formDataObject.scale_factor) || 1.0,
            username: sourceUser,
            password: sourcePass,
            invert_battery_sign: document.getElementById('invert_battery_sign')?.checked || false,
            use_input_registers: document.getElementById('use_input_registers')?.checked || false,
            use_32bit_registers: document.getElementById('use_32bit_registers')?.checked !== false,
            swap_words: document.getElementById('swap_words')?.checked || false,
            soc_scale_10: document.getElementById('soc_scale_10')?.checked !== false
        };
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
        delete formDataObject.phase_count;
        delete formDataObject.load_reg;
        delete formDataObject.scale_factor;
        delete formDataObject.source_username;
        delete formDataObject.source_password;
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
    const s_max_t = document.getElementById('triac-max-temp')?.value;

    // Only bundle sensors if at least one sensor ID is set (non-empty string)
    // This prevents overwriting saved sensor configs when saving from other tabs
    const hasSensorConfig = (s_water && s_water.length > 0) || 
                            (s_triac && s_triac.length > 0) || 
                            (s_env && s_env.length > 0) || 
                            (s_extra && s_extra.length > 0) ||
                            (s_extra2 && s_extra2.length > 0) ||
                            (s_extra3 && s_extra3.length > 0);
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
            extra_id: s_extra || "",
            extra_name: s_extra_name || "",
            extra2_id: s_extra2 || "",
            extra2_name: s_extra2_name || "",
            extra3_id: s_extra3 || "",
            extra3_name: s_extra3_name || ""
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
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(formDataObject)
    })
    .then(response => {
        if (!response.ok) throw new Error(`HTTP ${response.status}`);
        return response.json();
    })
    .then(data => {
        console.log('[SaveConfig] Server response:', data);
        if (data.status === 'ok') {
            console.log('[SaveConfig] Config guardada com sucesso');
            // Apenas mostrar popup se showPopup=true (botões Save Settings)
            if (showPopup) {
                if (confirm('Configuração guardada!\n\nDeseja reiniciar o dispositivo para aplicar as alterações?')) {
                    fetch('/restart', { method: 'POST' })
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

// Toggle Shelly 3EM phase protection config visibility
function toggleShelly3EMPhaseProtection() {
    const enabled = document.getElementById('shelly_3em_phase_protection')?.checked;
    const fields = document.getElementById('group-diverter-phase-config');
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
            resultEl.style.background = '#ffebee';
            resultEl.style.display = '';
            return;
        }

        if (!confirm('Importar configuração irá substituir TODAS as definições actuais.\nO dispositivo vai reiniciar após a importação.\n\nDeseja continuar?')) {
            input.value = '';
            return;
        }

        fetch('/config/import', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(parsed)
        })
        .then(res => res.json())
        .then(data => {
            if (data.status === 'ok') {
                resultEl.textContent = '✅ Configuração importada. A reiniciar...';
                resultEl.style.background = '#e8f5e9';
            } else {
                resultEl.textContent = '❌ Erro: ' + (data.message || 'Falha desconhecida');
                resultEl.style.background = '#ffebee';
            }
            resultEl.style.display = '';
            input.value = '';
        })
        .catch(err => {
            resultEl.textContent = '❌ Erro de comunicação: ' + err;
            resultEl.style.background = '#ffebee';
            resultEl.style.display = '';
            input.value = '';
        });
    };
    reader.readAsText(file);
}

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
    
    data.ntp_server = getVal('ntp_server');
    data.timezone = getVal('timezone');
    data.display_timeout_s = parseInt(getVal('display_timeout')) || 0;
    data.language = getVal('language');
    
    // Auth config
    data.auth_enabled = document.getElementById('auth_enabled')?.checked || false;
    data.auth_username = getVal('auth_username') || 'admin';
    const authPass = getVal('auth_password');
    if (authPass && authPass.length > 0) {
        data.auth_password = authPass;
    }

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

// Show/hide extra sensor configurations based on dropdown selection
function showExtraSensorConfig() {
    const count = parseInt(document.getElementById('sensor-extra-select')?.value) || 0;
    const configs = document.querySelectorAll('.extra-sensor-config');
    
    // Hide all first
    configs.forEach(c => c.style.display = 'none');
    
    // Show based on count
    if (count >= 1) document.getElementById('sensor-extra1-config').style.display = 'block';
    if (count >= 2) document.getElementById('sensor-extra2-config').style.display = 'block';
    if (count >= 3) document.getElementById('sensor-extra3-config').style.display = 'block';
}

// Guardar TODA a aba de Energia (parâmetros + canais PWM + bateria + agendamentos)
function savePowerTab() {
    let data = {};
    const getVal = (id) => document.getElementById(id)?.value;
    
    // Control Parameters
    data.excess_power_threshold_w = parseFloat(getVal('threshold')) || 50.0;
    data.hysteresis_w = parseFloat(getVal('hysteresis')) || 30.0;
    data.pwm_rated_load_w = parseFloat(getVal('rated_load')) || 2000.0;
    data.max_import_power_w = parseFloat(getVal('max_import')) || 4000.0;
    data.pwm_frequency = parseFloat(getVal('pwm_frequency')) || 10.0;
    
    // Battery settings
    data.min_battery_soc = parseFloat(getVal('min_soc')) || 0.0;
    data.battery_priority_mode = document.getElementById('battery_priority')?.checked || false;
    data.battery_discharge_threshold_w = parseFloat(getVal('battery_discharge_threshold')) || 50.0;
    
    // PWM Phase shift
    data.pwm_phase_shift = document.getElementById('pwm_phase_shift')?.checked !== false;
    data.pwm_cascade_enabled = document.getElementById('pwm_cascade_enabled')?.checked === true;
    
    // PWM Channels - collect all 4 channels
    data.pwm_channels = [];
    document.querySelectorAll('.channel-config').forEach((ch, idx) => {
        const enabled = ch.querySelector('.ch-enabled')?.checked || false;
        const name = ch.querySelector('.ch-name')?.value || `Resistencia ${idx+1}`;
        const freq = parseFloat(ch.querySelector('.ch-frequency')?.value) || 10;
        const ratedLoad = parseFloat(ch.querySelector('.ch-rated-load')?.value) || 2000;
        data.pwm_channels.push({
            channel: idx,
            enabled: enabled,
            name: name,
            frequency: freq,
            rated_load_w: ratedLoad,
            order: parseInt(ch.querySelector('.ch-order')?.value) || (idx + 1),
            spillover_on_pct: parseInt(ch.querySelector('.ch-spillover-on')?.value) || 90,
            spillover_off_pct: parseInt(ch.querySelector('.ch-spillover-off')?.value) || 80
        });
    });
    
    // Schedules
    data._includeSchedules = true;
    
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
        fetch('/restart', { method: 'POST' })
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
    
    // Pause status polling during OTA so single-threaded WebServer isn't flooded
    if (statusIntervalId) { clearInterval(statusIntervalId); statusIntervalId = null; }
    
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
            if (!statusIntervalId) statusIntervalId = setInterval(updateStatus, STATUS_UPDATE_INTERVAL_MS);
        }
    });
    
    xhr.addEventListener('error', () => {
        progressBar.style.background = '#f44336';
        statusText.textContent = t('connection_error_try_again');
        if (!statusIntervalId) statusIntervalId = setInterval(updateStatus, STATUS_UPDATE_INTERVAL_MS);
    });
    
    xhr.addEventListener('abort', () => {
        statusText.textContent = t('upload_cancelled');
        if (!statusIntervalId) statusIntervalId = setInterval(updateStatus, STATUS_UPDATE_INTERVAL_MS);
    });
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
    
    // Pause status polling during OTA
    if (statusIntervalId) { clearInterval(statusIntervalId); statusIntervalId = null; }
    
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
            if (!statusIntervalId) statusIntervalId = setInterval(updateStatus, STATUS_UPDATE_INTERVAL_MS);
        }
    });
    
    xhr.addEventListener('error', () => {
        progressBar.style.background = '#f44336';
        statusText.textContent = t('connection_error_try_again');
        if (!statusIntervalId) statusIntervalId = setInterval(updateStatus, STATUS_UPDATE_INTERVAL_MS);
    });
    
    xhr.addEventListener('abort', () => {
        statusText.textContent = t('upload_cancelled');
        if (!statusIntervalId) statusIntervalId = setInterval(updateStatus, STATUS_UPDATE_INTERVAL_MS);
    });
    
    xhr.open('POST', '/update-spiffs');
    xhr.send(formData);
}


// ==== (MODBUS SCANNER REMOVED FOR LITE) ====

function toggleSchedTempBand(i) {
    const cb = document.getElementById(`sched_${i}_use_temp`);
    const row = document.getElementById(`sched_${i}_temp_band_row`);
    if (row) row.style.display = (cb && cb.checked) ? '' : 'none';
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

    // Load Meter form handler
    document.getElementById('load-meter-form')?.addEventListener('submit', (e) => {
        e.preventDefault();
        const data = {
            load_meter_enabled: document.getElementById('load_meter_enabled')?.checked || false,
            load_meter_ip:       document.getElementById('load_meter_ip')?.value || '',
            load_meter_username: document.getElementById('load_meter_username')?.value || '',
        };
        const pw = document.getElementById('load_meter_password')?.value || '';
        if (pw && pw !== '********') data.load_meter_password = pw;
        saveConfig(data, false, true);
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

    // LITE: card-0 always visible, card-1 only with activation, cards 2-3 always hidden
    const card1 = document.getElementById('sched-card-1');
    if (card1) card1.style.display = proEnabled ? '' : 'none';
    for (let i = 2; i <= 3; i++) {
        const card = document.getElementById('sched-card-' + i);
        if (card) card.style.display = 'none';
    }

    // LITE: only 1 PWM channel — hide channels 1-3 always
    for (let i = 1; i <= 3; i++) {
        const ch = document.querySelector('.channel-config[data-channel="' + i + '"]');
        if (ch) ch.style.display = 'none';
    }

    // LITE: PWM manual and auto limited to 60% when not activated
    const maxDuty255 = proEnabled ? 255 : 153; // 153 = 60% of 255
    const manualSlider = document.getElementById('pwm_manual_duty');
    const autoSlider = document.getElementById('pwm_max_duty');
    if (manualSlider) {
        manualSlider.max = maxDuty255;
        if (parseInt(manualSlider.value) > maxDuty255) manualSlider.value = maxDuty255;
    }
    if (autoSlider) {
        autoSlider.max = maxDuty255;
        if (parseInt(autoSlider.value) > maxDuty255) autoSlider.value = maxDuty255;
    }
    // Trigger display update for slider labels
    manualSlider && manualSlider.dispatchEvent(new Event('input'));
    autoSlider && autoSlider.dispatchEvent(new Event('input'));

    // LITE: sched-card-0 PWM, temp fields and use_temp locked when not activated
    const sched0Fields = [
        document.getElementById('sched_0_pwm'),
        document.getElementById('sched_0_use_temp'),
        document.getElementById('sched_0_tmin'),
        document.getElementById('sched_0_tmax'),
    ];
    const lockTitle = proEnabled ? '' : 'Ative o dispositivo para desbloquear';
    sched0Fields.forEach(function(el) {
        if (!el) return;
        el.disabled = !proEnabled;
        el.title = lockTitle;
        if (!proEnabled) el.style.opacity = '0.45';
        else el.style.opacity = '';
    });
    const useTemp0 = document.getElementById('sched_0_use_temp');
    if (useTemp0 && !proEnabled) useTemp0.disabled = true;

    // Sensor env + extra only available with PRO (water + triac always visible)
    const sensorEnv = document.getElementById('sensor-env-group');
    const sensorExtraName = document.getElementById('sensor-extra-name-group');
    const sensorExtra = document.getElementById('sensor-extra-group');
    if (sensorEnv) sensorEnv.style.display = proEnabled ? '' : 'none';
    if (sensorExtraName) sensorExtraName.style.display = proEnabled ? '' : 'none';
    if (sensorExtra) sensorExtra.style.display = proEnabled ? '' : 'none';

    // PRO activation card
    const statusBox = document.getElementById('pro-status-box');
    const statusText = document.getElementById('pro-status-text');
    const activateForm = document.getElementById('pro-activate-form');
    if (statusBox && statusText) {
        if (proEnabled) {
            statusBox.style.background = '#e8f5e9';
            statusBox.style.border = '2px solid #4caf50';
            statusText.innerHTML = '✅ <strong>LITE ATIVADO</strong> — Todas as funcionalidades desbloqueadas.';
            statusText.style.color = '#2e7d32';
            if (activateForm) activateForm.style.display = 'none';
        } else {
            statusBox.style.background = '#fff3e0';
            statusBox.style.border = '2px solid #ff9800';
            statusText.innerHTML = '🔒 <strong>LITE NÃO ATIVADO</strong> — Funcionalidades limitadas. Apenas 1 agendamento, 1 canal PWM e sensores básicos disponíveis.';
            statusText.style.color = '#e65100';
            if (activateForm) activateForm.style.display = '';
        }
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
            resultDiv.style.background = '#ffebee';
            resultDiv.style.color = '#c62828';
            resultDiv.textContent = 'Introduza a chave de ativação.';
        }
        return;
    }

    const key = keyInput.value.trim();
    fetch('/activate', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ key: key })
    })
    .then(res => res.json())
    .then(data => {
        if (resultDiv) {
            resultDiv.style.display = '';
            if (data.status === 'ok') {
                resultDiv.style.background = '#e8f5e9';
                resultDiv.style.color = '#2e7d32';
                resultDiv.textContent = '✅ ' + (data.message || 'LITE ativado com sucesso!');
                _lastProState = null; // Force UI refresh
                updateStatus(); // Refresh all
            } else {
                resultDiv.style.background = '#ffebee';
                resultDiv.style.color = '#c62828';
                resultDiv.textContent = '❌ ' + (data.message || 'Chave inválida.');
            }
        }
    })
    .catch(err => {
        if (resultDiv) {
            resultDiv.style.display = '';
            resultDiv.style.background = '#ffebee';
            resultDiv.style.color = '#c62828';
            resultDiv.textContent = '❌ Erro de comunicação: ' + err.message;
        }
    });
}

