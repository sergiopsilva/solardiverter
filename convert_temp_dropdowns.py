#!/usr/bin/env python3
"""
Converte campos de temperatura dos canais de carga de input para select (dropdown)
"""

def convert_auto_min():
    return '''<select class="ch-temp-auto-min">
                                                <option value="30">30</option>
                                                <option value="35">35</option>
                                                <option value="40" selected>40</option>
                                                <option value="45">45</option>
                                                <option value="50">50</option>
                                                <option value="55">55</option>
                                                <option value="60">60</option>
                                            </select>'''

def convert_auto_max():
    return '''<select class="ch-temp-auto-max">
                                                <option value="50">50</option>
                                                <option value="55">55</option>
                                                <option value="60">60</option>
                                                <option value="65" selected>65</option>
                                                <option value="70">70</option>
                                                <option value="75">75</option>
                                                <option value="80">80</option>
                                                <option value="85">85</option>
                                            </select>'''

def convert_manual_min():
    return '''<select class="ch-temp-manual-min">
                                                <option value="30">30</option>
                                                <option value="35">35</option>
                                                <option value="40" selected>40</option>
                                                <option value="45">45</option>
                                                <option value="50">50</option>
                                                <option value="55">55</option>
                                                <option value="60">60</option>
                                            </select>'''

def convert_manual_max():
    return '''<select class="ch-temp-manual-max">
                                                <option value="50">50</option>
                                                <option value="55">55</option>
                                                <option value="60">60</option>
                                                <option value="65" selected>65</option>
                                                <option value="70">70</option>
                                                <option value="75">75</option>
                                                <option value="80">80</option>
                                                <option value="85">85</option>
                                            </select>'''

def convert_min_c():
    return '''<select class="ch-temp-min-c">
                                                <option value="30">30</option>
                                                <option value="35">35</option>
                                                <option value="40">40</option>
                                                <option value="45" selected>45</option>
                                                <option value="50">50</option>
                                                <option value="55">55</option>
                                                <option value="60">60</option>
                                            </select>'''

def convert_hys_c():
    return '''<select class="ch-temp-hys-c">
                                                <option value="1">1</option>
                                                <option value="2">2</option>
                                                <option value="3" selected>3</option>
                                                <option value="4">4</option>
                                                <option value="5">5</option>
                                                <option value="6">6</option>
                                                <option value="7">7</option>
                                                <option value="8">8</option>
                                                <option value="9">9</option>
                                                <option value="10">10</option>
                                            </select>'''

def convert_min_duty():
    return '''<select class="ch-temp-min-duty">
                                                <option value="0">0</option>
                                                <option value="10">10</option>
                                                <option value="20">20</option>
                                                <option value="30">30</option>
                                                <option value="40">40</option>
                                                <option value="50">50</option>
                                                <option value="60">60</option>
                                                <option value="70">70</option>
                                                <option value="80">80</option>
                                                <option value="90">90</option>
                                                <option value="100" selected>100</option>
                                            </select>'''

# Ler ficheiro
filepath = 'pro/data_src/index.html'
with open(filepath, 'r', encoding='utf-8') as f:
    content = f.read()

# Substituir campos
content = content.replace(
    '<input type="number" class="ch-temp-auto-min" min="-20" max="120" step="0.1" value="40">',
    convert_auto_min()
)
content = content.replace(
    '<input type="number" class="ch-temp-auto-max" min="-20" max="120" step="0.1" value="65">',
    convert_auto_max()
)
content = content.replace(
    '<input type="number" class="ch-temp-manual-min" min="-20" max="120" step="0.1" value="40">',
    convert_manual_min()
)
content = content.replace(
    '<input type="number" class="ch-temp-manual-max" min="-20" max="120" step="0.1" value="65">',
    convert_manual_max()
)
content = content.replace(
    '<input type="number" class="ch-temp-min-c" min="-20" max="100" step="0.1" value="45">',
    convert_min_c()
)
content = content.replace(
    '<input type="number" class="ch-temp-hys-c" min="0.1" max="10" step="0.1" value="3">',
    convert_hys_c()
)
content = content.replace(
    '<input type="number" class="ch-temp-min-duty" min="0" max="100" step="1" value="100">',
    convert_min_duty()
)

# Gravar ficheiro
with open(filepath, 'w', encoding='utf-8') as f:
    f.write(content)

print("✅ Conversão completa!")
print("Campos convertidos:")
print("  - ch-temp-auto-min (banda AUTO min)")
print("  - ch-temp-auto-max (banda AUTO max)")
print("  - ch-temp-manual-min (banda MANUAL min)")
print("  - ch-temp-manual-max (banda MANUAL max)")
print("  - ch-temp-min-c (temperatura mínima segurança)")
print("  - ch-temp-hys-c (histerese)")
print("  - ch-temp-min-duty (PWM%)")
