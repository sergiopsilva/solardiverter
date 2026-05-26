"""Insert per-channel temperature control HTML block in PRO index.html (no cascade-row)."""
import re, pathlib
p = pathlib.Path(r"d:\1002copiacopia2002ok\pro\data_src\index.html")
html = p.read_text(encoding="utf-8")
orig_count = html.count('ch-temp-sensor')

block = """                            <div class="form-row temp-control-row">
                                <div class="form-group">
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
                                <div class="form-group">
                                    <label><input type="checkbox" class="ch-temp-min-enabled"> <span data-i18n="ch_temp_min_enable">Forçar mínimo</span></label>
                                </div>
                                <div class="form-group">
                                    <label data-i18n="ch_temp_min_C">Temperatura mínima (°C)</label>
                                    <input type="number" class="ch-temp-min-c" min="-20" max="100" step="0.1" value="40">
                                </div>
                                <div class="form-group">
                                    <label data-i18n="ch_temp_min_duty">Duty mínimo (%)</label>
                                    <input type="number" class="ch-temp-min-duty" min="0" max="100" step="1" value="70">
                                </div>
                            </div>
                            <div class="form-row temp-control-row">
                                <div class="form-group">
                                    <label><input type="checkbox" class="ch-temp-max-enabled"> <span data-i18n="ch_temp_max_enable">Cortar acima de</span></label>
                                </div>
                                <div class="form-group">
                                    <label data-i18n="ch_temp_max_C">Temperatura máxima (°C)</label>
                                    <input type="number" class="ch-temp-max-c" min="-20" max="120" step="0.1" value="60">
                                </div>
                                <div class="form-group">
                                    <label data-i18n="ch_temp_hys_C">Histerese (°C)</label>
                                    <input type="number" class="ch-temp-hys-c" min="0.1" max="10" step="0.1" value="2">
                                </div>
                            </div>
"""

# Pattern: ch-rated-load input then </div></div> closing form-group + form-row.
# Insert block right after that, before the next </div> closing channel-fields.
pattern = re.compile(r'(<input type="number" class="ch-rated-load"[^>]*>\s*</div>\s*</div>\s*)(\s*</div>)')
new_html, n = pattern.subn(lambda m: m.group(1) + block + m.group(2), html)
print(f"Inserted in {n} channel blocks")
p.write_text(new_html, encoding="utf-8")
