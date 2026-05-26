"""Reorganiza o bloco de Controlo por temperatura nos canais (PRO + LITE)."""
from pathlib import Path
import re

OLD_BLOCK_RE = re.compile(
    r'[ \t]*<div class="form-row temp-control-row">\s*'
    r'<div class="form-group">\s*'
    r'<label data-i18n="ch_temp_sensor">[^<]*</label>\s*'
    r'<select class="ch-temp-sensor">.*?</select>\s*'
    r'</div>\s*'
    r'<div class="form-group">\s*'
    r'<label><input type="checkbox" class="ch-temp-min-enabled">[^<]*<span data-i18n="ch_temp_min_enable">[^<]*</span></label>\s*'
    r'</div>\s*'
    r'<div class="form-group">\s*'
    r'<label data-i18n="ch_temp_min_C">[^<]*</label>\s*'
    r'<input type="number" class="ch-temp-min-c"[^>]*>\s*'
    r'</div>\s*'
    r'<div class="form-group">\s*'
    r'<label data-i18n="ch_temp_min_duty">[^<]*</label>\s*'
    r'<input type="number" class="ch-temp-min-duty"[^>]*>\s*'
    r'</div>\s*'
    r'</div>\s*'
    r'<div class="form-row temp-control-row">\s*'
    r'<div class="form-group">\s*'
    r'<label><input type="checkbox" class="ch-temp-max-enabled">[^<]*<span data-i18n="ch_temp_max_enable">[^<]*</span></label>\s*'
    r'</div>\s*'
    r'<div class="form-group">\s*'
    r'<label data-i18n="ch_temp_max_C">[^<]*</label>\s*'
    r'<input type="number" class="ch-temp-max-c"[^>]*>\s*'
    r'</div>\s*'
    r'<div class="form-group">\s*'
    r'<label data-i18n="ch_temp_hys_C">[^<]*</label>\s*'
    r'<input type="number" class="ch-temp-hys-c"[^>]*>\s*'
    r'</div>\s*'
    r'</div>',
    re.DOTALL,
)

NEW_BLOCK = '''                            <div class="ch-temp-block">
                                <h5 class="ch-temp-title" data-i18n="ch_temp_control">Controlo por temperatura</h5>
                                <div class="form-row">
                                    <div class="form-group form-group-full">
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
                                </div>
                                <div class="ch-temp-sub">
                                    <label class="ch-temp-sub-title">
                                        <input type="checkbox" class="ch-temp-min-enabled">
                                        <span data-i18n="ch_temp_min_enable">Forçar mínimo quando frio</span>
                                    </label>
                                    <div class="form-row ch-temp-sub-row">
                                        <div class="form-group">
                                            <label data-i18n="ch_temp_min_C">Temperatura mínima (°C)</label>
                                            <input type="number" class="ch-temp-min-c" min="-20" max="100" step="0.1" value="40">
                                        </div>
                                        <div class="form-group">
                                            <label data-i18n="ch_temp_min_duty">Duty mínimo (%)</label>
                                            <input type="number" class="ch-temp-min-duty" min="0" max="100" step="1" value="70">
                                        </div>
                                    </div>
                                </div>
                                <div class="ch-temp-sub">
                                    <label class="ch-temp-sub-title">
                                        <input type="checkbox" class="ch-temp-max-enabled">
                                        <span data-i18n="ch_temp_max_enable">Cortar acima de</span>
                                    </label>
                                    <div class="form-row ch-temp-sub-row">
                                        <div class="form-group">
                                            <label data-i18n="ch_temp_max_C">Temperatura máxima (°C)</label>
                                            <input type="number" class="ch-temp-max-c" min="-20" max="120" step="0.1" value="60">
                                        </div>
                                        <div class="form-group">
                                            <label data-i18n="ch_temp_hys_C">Histerese (°C)</label>
                                            <input type="number" class="ch-temp-hys-c" min="0.1" max="10" step="0.1" value="2">
                                        </div>
                                    </div>
                                </div>
                            </div>'''

CSS_BLOCK = '''
/* === Bloco de controlo por temperatura por canal === */
.ch-temp-block {
    margin-top: 14px;
    padding: 12px 14px;
    border: 1px solid var(--border-color, #d8dde6);
    border-radius: 8px;
    background: var(--surface-2, #f7f9fc);
}
.ch-temp-block .ch-temp-title {
    margin: 0 0 10px 0;
    font-size: 0.95em;
    font-weight: 600;
    color: var(--text-primary, #1f2937);
    border-bottom: 1px solid var(--border-color, #e3e7ee);
    padding-bottom: 6px;
}
.ch-temp-block .form-group-full {
    flex: 1 1 100%;
}
.ch-temp-sub {
    margin-top: 10px;
    padding: 10px 12px;
    background: var(--surface-1, #ffffff);
    border: 1px solid var(--border-soft, #e3e7ee);
    border-radius: 6px;
}
.ch-temp-sub-title {
    display: flex;
    align-items: center;
    gap: 8px;
    font-weight: 600;
    color: var(--text-primary, #1f2937);
    cursor: pointer;
    margin-bottom: 8px;
}
.ch-temp-sub-title input[type="checkbox"] {
    width: 16px;
    height: 16px;
    margin: 0;
}
.ch-temp-sub-row {
    margin: 0;
}
.ch-temp-sub-row .form-group {
    flex: 1;
}
'''


def patch_html(path: Path) -> int:
    text = path.read_text(encoding='utf-8')
    new_text, n = OLD_BLOCK_RE.subn(NEW_BLOCK, text)
    if n:
        path.write_text(new_text, encoding='utf-8')
    return n


def patch_css(path: Path) -> bool:
    text = path.read_text(encoding='utf-8')
    if '.ch-temp-block' in text:
        return False
    path.write_text(text.rstrip() + '\n' + CSS_BLOCK, encoding='utf-8')
    return True


def main():
    root = Path(r'd:\1002copiacopia2002ok')
    targets = [
        root / 'data_src' / 'index.html',
        root / 'pro' / 'data_src' / 'index.html',
    ]
    for p in targets:
        if p.exists():
            n = patch_html(p)
            print(f'[HTML] {p}: replaced {n} blocks')
        else:
            print(f'[HTML] missing: {p}')
    css_targets = [
        root / 'data_src' / 'style.css',
        root / 'pro' / 'data_src' / 'style.css',
    ]
    for p in css_targets:
        if p.exists():
            added = patch_css(p)
            print(f'[CSS]  {p}: {"added" if added else "already had"} ch-temp-block CSS')
        else:
            print(f'[CSS]  missing: {p}')


if __name__ == '__main__':
    main()
