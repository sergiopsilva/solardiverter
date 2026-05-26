with open(r'pro\data_src\index.html', 'r', encoding='utf-8') as f:
    content = f.read()

old = (
    '                                <div class="form-group ch-mode-auto-range-row" style="display:none;flex-direction:column">\n'
    '                                    <label data-i18n="ch_auto_range_label">Gama AUTO: mín / máx (%)</label>\n'
    '                                    <div style="display:flex;align-items:center;gap:8px">\n'
    '                                        <input type="number" class="ch-auto-min-duty" min="0" max="100" value="0" style="width:60px">\n'
    '                                        <span>%</span>\n'
    '                                        <span>—</span>\n'
    '                                        <input type="number" class="ch-auto-max-duty" min="0" max="100" value="100" style="width:60px">\n'
    '                                        <span>%</span>\n'
    '                                    </div>\n'
    '                                </div>'
)

new = (
    '                                <div class="form-group ch-mode-auto-range-row" style="display:none;flex-direction:column">\n'
    '                                    <label data-i18n="ch_auto_max_label">Potência Máxima AUTO (%)</label>\n'
    '                                    <div style="display:flex;align-items:center;gap:8px">\n'
    '                                        <input type="range" class="ch-auto-max-duty-slider" min="0" max="100" value="100" style="flex:1">\n'
    '                                        <input type="number" class="ch-auto-max-duty" min="0" max="100" value="100" style="width:60px">\n'
    '                                        <span>%</span>\n'
    '                                    </div>\n'
    '                                    <div style="display:flex;align-items:center;gap:8px;margin-top:4px">\n'
    '                                        <label data-i18n="ch_auto_min_label" style="font-size:0.85em;color:#aaa;margin:0;white-space:nowrap">Mínimo:</label>\n'
    '                                        <input type="number" class="ch-auto-min-duty" min="0" max="100" value="0" style="width:60px">\n'
    '                                        <span>%</span>\n'
    '                                    </div>\n'
    '                                </div>'
)

count = content.count(old)
print(f'Found {count} occurrences')
content = content.replace(old, new)

with open(r'pro\data_src\index.html', 'w', encoding='utf-8') as f:
    f.write(content)
print('Done')
