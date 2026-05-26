"""Reorganiza v2: layout 2-colunas lado-a-lado, cores concretas do tema."""
from pathlib import Path
import re

# Bloco atual (do passo anterior) — substituímos pelo novo
OLD_BLOCK_RE = re.compile(
    r'[ \t]*<div class="ch-temp-block">\s*'
    r'<h5 class="ch-temp-title"[^>]*>[^<]*</h5>.*?'
    r'<div class="ch-temp-sub">\s*<label class="ch-temp-sub-title">.*?ch_temp_max_enable.*?</div>\s*</div>\s*</div>',
    re.DOTALL,
)

NEW_BLOCK = '''                            <div class="ch-temp-block">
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
                            </div>'''

# Marcador para encontrar e substituir o CSS antigo (do passo anterior)
CSS_OLD_MARK = '/* === Bloco de controlo por temperatura por canal === */'
NEW_CSS = '''/* === Bloco de controlo por temperatura por canal (v2) === */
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
    .ch-temp-grid {
        grid-template-columns: 1fr;
    }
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
/* Quando o checkbox está desativado, esmaecer os campos */
.ch-temp-card:has(.ch-temp-min-enabled:not(:checked)) .ch-temp-card-body,
.ch-temp-card:has(.ch-temp-max-enabled:not(:checked)) .ch-temp-card-body {
    opacity: 0.45;
    pointer-events: none;
}
.ch-temp-card:has(.ch-temp-min-enabled:checked) { border-color: #20c997; background: #f1fbf6; }
.ch-temp-card:has(.ch-temp-max-enabled:checked) { border-color: #fd7e14; background: #fff7ef; }
'''


def patch_html(path: Path) -> int:
    text = path.read_text(encoding='utf-8')
    new_text, n = OLD_BLOCK_RE.subn(NEW_BLOCK, text)
    if n:
        path.write_text(new_text, encoding='utf-8')
    return n


def patch_css(path: Path):
    text = path.read_text(encoding='utf-8')
    idx = text.find(CSS_OLD_MARK)
    if idx == -1:
        # Just append
        path.write_text(text.rstrip() + '\n\n' + NEW_CSS, encoding='utf-8')
        return 'appended'
    new_text = text[:idx].rstrip() + '\n\n' + NEW_CSS
    path.write_text(new_text, encoding='utf-8')
    return 'replaced'


def main():
    root = Path(r'd:\1002copiacopia2002ok')
    html_targets = [root / 'data_src' / 'index.html', root / 'pro' / 'data_src' / 'index.html']
    for p in html_targets:
        if p.exists():
            n = patch_html(p)
            print(f'[HTML] {p}: replaced {n} blocks')
    css_targets = [root / 'data_src' / 'style.css', root / 'pro' / 'data_src' / 'style.css']
    for p in css_targets:
        if p.exists():
            r = patch_css(p)
            print(f'[CSS]  {p}: {r}')


if __name__ == '__main__':
    main()
