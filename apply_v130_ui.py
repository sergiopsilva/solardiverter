"""Apply v1.3.0 UI changes cleanly to fresh data_src files.

Targets (PRO + LITE):
1) HTML: insert env_name + Extra 4 + Extra 5 sensor blocks after Extra 3
2) HTML: insert per-channel temp control block (v2 layout: dual cards) inside each channel-config
3) CSS: append .ch-temp-block styles
4) script.js: extend loadPWMChannels/savePWMChannels for the 7 new fields per channel + sensors save/load

i18n is NOT touched here (will be added separately if needed).
"""
from pathlib import Path
import re

# ============================================================
# 1) NEW SENSOR BLOCKS (env_name input + Extra 4/5)
#    Inserted right after the "<!-- Extra 3 Sensor -->" group.
# ============================================================
SENSOR_INSERT_MARK = '<!-- v130-extra45-marker -->'

SENSOR_NEW_BLOCKS = '''
                ''' + SENSOR_INSERT_MARK + '''
                <!-- Env Sensor Name (v1.3.0) -->
                <div class="form-group">
                    <label for="sensor-env-name" data-i18n="env_sensor_name">Nome do Sensor Ambiente</label>
                    <input type="text" id="sensor-env-name" name="sensor_env_name" placeholder="Ambiente" maxlength="24">
                </div>

                <!-- Extra 4 Sensor (v1.3.0) -->
                <div class="form-group">
                    <label for="sensor-extra4-name" data-i18n="extra4_sensor_name">Nome do Sensor Extra 4</label>
                    <input type="text" id="sensor-extra4-name" name="sensor_extra4_name" placeholder="Extra 4" maxlength="24">
                </div>
                <div class="form-group">
                    <label for="sensor-extra4" data-i18n="temp_extra4">Sensor Extra 4</label>
                    <select id="sensor-extra4">
                        <option value="" data-i18n="select_sensor">-- Seleccione Sensor --</option>
                    </select>
                </div>

                <!-- Extra 5 Sensor (v1.3.0) -->
                <div class="form-group">
                    <label for="sensor-extra5-name" data-i18n="extra5_sensor_name">Nome do Sensor Extra 5</label>
                    <input type="text" id="sensor-extra5-name" name="sensor_extra5_name" placeholder="Extra 5" maxlength="24">
                </div>
                <div class="form-group">
                    <label for="sensor-extra5" data-i18n="temp_extra5">Sensor Extra 5</label>
                    <select id="sensor-extra5">
                        <option value="" data-i18n="select_sensor">-- Seleccione Sensor --</option>
                    </select>
                </div>
'''

# Pattern: match the closing </div> of Extra 3's select group, then insert
SENSOR_PATTERN = re.compile(
    r'(<!-- Extra 3 Sensor -->.*?<select id="sensor-extra3">.*?</select>\s*</div>)',
    re.DOTALL,
)

# ============================================================
# 2) PER-CHANNEL TEMP CONTROL BLOCK (v2 layout)
#    Inserted inside each channel-config, right BEFORE the
#    closing of the channel-fields div (one per channel).
# ============================================================
TEMP_BLOCK = '''                            <!-- v130-temp-block -->
                            <div class="ch-temp-block">
                                <div class="ch-temp-header">
                                    <span class="ch-temp-icon" aria-hidden="true">🌡️</span>
                                    <h5 class="ch-temp-title" data-i18n="ch_temp_control">Controlo por temperatura</h5>
                                </div>
                                <div class="ch-temp-sensor-row">
                                    <label data-i18n="ch_temp_sensor">Sonda associada</label>
                                    <select class="ch-temp-sensor">
                                        <option value="" data-i18n="ch_temp_role_none">— sem sensor —</option>
                                        <option value="water" data-i18n="ch_temp_role_water">Água</option>
                                        <option value="triac" data-i18n="ch_temp_role_triac">TRIAC</option>
                                        <option value="env" data-i18n="ch_temp_role_env">Ambiente</option>
                                        <option value="extra" data-i18n="ch_temp_role_extra">Extra</option>
                                        <option value="extra2" data-i18n="ch_temp_role_extra2">Extra 2</option>
                                        <option value="extra3" data-i18n="ch_temp_role_extra3">Extra 3</option>
                                        <option value="extra4" data-i18n="ch_temp_role_extra4">Extra 4</option>
                                        <option value="extra5" data-i18n="ch_temp_role_extra5">Extra 5</option>
                                    </select>
                                </div>
                                <div class="ch-temp-grid">
                                    <div class="ch-temp-card ch-temp-card-min">
                                        <label class="ch-temp-card-head">
                                            <input type="checkbox" class="ch-temp-min-enabled">
                                            <span class="ch-temp-card-dot ch-temp-card-dot-min" aria-hidden="true"></span>
                                            <span data-i18n="ch_temp_min_enable">Forçar mínimo quando frio</span>
                                        </label>
                                        <div class="ch-temp-card-body">
                                            <div class="ch-temp-field">
                                                <label data-i18n="ch_temp_min_C">Temperatura mínima (°C)</label>
                                                <input type="number" class="ch-temp-min-c" min="-20" max="100" step="0.1" value="40">
                                            </div>
                                            <div class="ch-temp-field">
                                                <label data-i18n="ch_temp_min_duty">Duty mínimo (%)</label>
                                                <input type="number" class="ch-temp-min-duty" min="0" max="100" step="1" value="70">
                                            </div>
                                        </div>
                                    </div>
                                    <div class="ch-temp-card ch-temp-card-max">
                                        <label class="ch-temp-card-head">
                                            <input type="checkbox" class="ch-temp-max-enabled">
                                            <span class="ch-temp-card-dot ch-temp-card-dot-max" aria-hidden="true"></span>
                                            <span data-i18n="ch_temp_max_enable">Cortar acima de</span>
                                        </label>
                                        <div class="ch-temp-card-body">
                                            <div class="ch-temp-field">
                                                <label data-i18n="ch_temp_max_C">Temperatura máxima (°C)</label>
                                                <input type="number" class="ch-temp-max-c" min="-20" max="120" step="0.1" value="60">
                                            </div>
                                            <div class="ch-temp-field">
                                                <label data-i18n="ch_temp_hys_C">Histerese (°C)</label>
                                                <input type="number" class="ch-temp-hys-c" min="0.1" max="10" step="0.1" value="2">
                                            </div>
                                        </div>
                                    </div>
                                </div>
                            </div>
'''

# Anchor: each channel has exactly ONE `class="ch-rated-load"` input.
# In LITE there is a cascade-row form-row AFTER it; in PRO there isn't.
# The LAST form-row close before channel-fields close is the safe insertion point.
# Match: ch-rated-load .* (lazy) then a form-row close (28sp) immediately followed by
# channel-fields close (24sp).
CHANNEL_TAIL_RE = re.compile(
    r'(<input type="number" class="ch-rated-load"[^>]*>'        # anchor
    r'.*?'                                                      # lazy: cascade-row etc.
    r'                            </div>\n)'                    # 28sp form-row close
    r'                        </div>\n',                        # 24sp channel-fields close
    re.DOTALL,
)

def insert_temp_block(text: str) -> tuple[str, int]:
    if 'v130-temp-block' in text:
        return text, 0
    new_text, n = CHANNEL_TAIL_RE.subn(
        r'\1' + TEMP_BLOCK + '                        </div>\n',
        text,
    )
    return new_text, n


# ============================================================
# 3) CSS BLOCK
# ============================================================
CSS_MARK = '/* === v130 Bloco de controlo por temperatura por canal === */'
CSS_BLOCK = CSS_MARK + '''
.ch-temp-block {
    margin-top: 14px;
    padding: 14px 16px 16px;
    border: 1px solid #dee2e6;
    border-radius: 8px;
    background: #ffffff;
    box-shadow: inset 0 0 0 1px rgba(102, 126, 234, 0.05);
}
.ch-temp-header {
    display: flex;
    align-items: center;
    gap: 8px;
    margin-bottom: 12px;
    padding-bottom: 8px;
    border-bottom: 2px solid #f1f3f5;
}
.ch-temp-header .ch-temp-icon {
    font-size: 1.05em;
    line-height: 1;
}
.ch-temp-header .ch-temp-title {
    margin: 0;
    font-size: 0.95em;
    font-weight: 600;
    color: #667eea;
}
.ch-temp-sensor-row {
    display: flex;
    align-items: center;
    gap: 12px;
    margin-bottom: 12px;
    padding: 10px 12px;
    background: #f8f9fa;
    border-radius: 6px;
    border-left: 3px solid #667eea;
}
.ch-temp-sensor-row > label {
    font-size: 0.85em;
    font-weight: 600;
    color: #495057;
    flex: 0 0 auto;
    margin: 0;
}
.ch-temp-sensor-row > select {
    flex: 1;
    padding: 6px 10px;
    border: 1px solid #ced4da;
    border-radius: 4px;
    font-size: 0.9em;
    background: #fff;
}
.ch-temp-grid {
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 10px;
}
@media (max-width: 700px) {
    .ch-temp-grid { grid-template-columns: 1fr; }
    .ch-temp-sensor-row {
        flex-direction: column;
        align-items: stretch;
        gap: 6px;
    }
}
.ch-temp-card {
    border: 1px solid #dee2e6;
    border-radius: 6px;
    background: #f8f9fa;
    overflow: hidden;
    transition: background 0.2s, border-color 0.2s;
}
.ch-temp-card-min { border-top: 3px solid #20c997; }
.ch-temp-card-max { border-top: 3px solid #fd7e14; }
.ch-temp-card-head {
    display: flex;
    align-items: center;
    gap: 8px;
    padding: 8px 12px;
    background: #ffffff;
    border-bottom: 1px solid #e9ecef;
    font-size: 0.88em;
    font-weight: 600;
    color: #343a40;
    cursor: pointer;
    user-select: none;
    margin: 0;
}
.ch-temp-card-head input[type="checkbox"] {
    width: 16px;
    height: 16px;
    margin: 0;
    cursor: pointer;
}
.ch-temp-card-dot {
    display: inline-block;
    width: 8px;
    height: 8px;
    border-radius: 50%;
    flex-shrink: 0;
}
.ch-temp-card-dot-min { background: #20c997; }
.ch-temp-card-dot-max { background: #fd7e14; }
.ch-temp-card-body {
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 10px;
    padding: 10px 12px;
    background: #fafbfc;
}
.ch-temp-field { display: flex; flex-direction: column; gap: 4px; }
.ch-temp-field label {
    font-size: 0.78em;
    color: #6c757d;
    font-weight: 500;
}
.ch-temp-field input {
    padding: 5px 8px;
    border: 1px solid #ced4da;
    border-radius: 4px;
    font-size: 0.88em;
    background: #fff;
}
.ch-temp-card:has(.ch-temp-min-enabled:not(:checked)) .ch-temp-card-body,
.ch-temp-card:has(.ch-temp-max-enabled:not(:checked)) .ch-temp-card-body {
    opacity: 0.45;
    pointer-events: none;
}
.ch-temp-card:has(.ch-temp-min-enabled:checked) { border-color: #20c997; background: #f1fbf6; }
.ch-temp-card:has(.ch-temp-max-enabled:checked) { border-color: #fd7e14; background: #fff7ef; }
'''


def patch_html(path: Path):
    text = path.read_text(encoding='utf-8')

    # 1) sensor blocks
    if SENSOR_INSERT_MARK not in text:
        new_text, sn = SENSOR_PATTERN.subn(r'\1' + SENSOR_NEW_BLOCKS, text, count=1)
        if sn:
            text = new_text
            print(f'  +sensor blocks inserted')

    # 2) per-channel temp blocks
    text, cn = insert_temp_block(text)
    print(f'  +temp blocks inserted in {cn} channels')

    path.write_text(text, encoding='utf-8')

    # validate div balance
    opens = len(re.findall(r'<div\b', text))
    closes = len(re.findall(r'</div>', text))
    print(f'  div balance: open={opens} close={closes} diff={opens-closes}')


def patch_css(path: Path):
    text = path.read_text(encoding='utf-8')
    if CSS_MARK in text:
        print('  CSS already present')
        return
    path.write_text(text.rstrip() + '\n\n' + CSS_BLOCK, encoding='utf-8')
    print('  CSS appended')


def main():
    root = Path(r'd:\1002copiacopia2002ok')
    # PRO only — LITE does not get v1.3.0 features
    targets = [
        ('PRO', root / 'pro' / 'data_src'),
    ]
    for label, folder in targets:
        print(f'\n=== {label} ({folder}) ===')
        idx = folder / 'index.html'
        css = folder / 'style.css'
        if idx.exists():
            print('HTML:')
            patch_html(idx)
        if css.exists():
            print('CSS:')
            patch_css(css)


if __name__ == '__main__':
    main()
