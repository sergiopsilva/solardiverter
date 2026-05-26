with open(r'd:\1002copiacopia2002ok\pro\data_src\index.html', encoding='utf-8') as f:
    content = f.read()

lines = content.split('\n')
print('Lines:', len(lines))
print('Size:', len(content))

# Count tags
opens = content.count('<div')
closes = content.count('</div>')
print('<div:', opens, '  </div>:', closes, '  diff:', opens-closes)

opens2 = content.count('<select')
closes2 = content.count('</select>')
print('<select:', opens2, '  </select>:', closes2)

# Find any remaining <select with temperature-related IDs
import re
selects = re.findall(r'<select[^>]*id=["\']([^"\']*temp[^"\']*)["\']', content)
print('\nRemaining temperature selects:', selects)

# Check for unclosed tags in known problem areas - triac-max-temp input
triac_idx = content.find('triac-max-temp')
if triac_idx >= 0:
    line_num = content[:triac_idx].count('\n') + 1
    print(f'\ntriac-max-temp found at line {line_num}')
    print(content[triac_idx-100:triac_idx+200])

# Check for thermal-no-sensor-warn
warn_idx = content.find('thermal-no-sensor-warn')
if warn_idx >= 0:
    line_num = content[:warn_idx].count('\n') + 1
    print(f'\nthermal-no-sensor-warn found at line {line_num}')
    print(content[warn_idx-50:warn_idx+300])
