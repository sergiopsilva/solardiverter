import re

with open(r'd:\1002copiacopia2002ok\pro\data_src\script.js', encoding='utf-8') as f:
    content = f.read()

print('Lines:', content.count('\n'))
print('Size:', len(content))

opens = content.count('{')
closes = content.count('}')
print('{ count:', opens, '  } count:', closes, '  diff:', opens-closes)

opens2 = content.count('(')
closes2 = content.count(')')
print('( count:', opens2, '  ) count:', closes2, '  diff:', opens2-closes2)

# Find lines with potential issues near recently modified area (lines 2310-2370, 4455-4475)
lines = content.split('\n')
print('\n--- Lines 2318-2360 ---')
for i, l in enumerate(lines[2317:2360], start=2318):
    print(f'{i}: {l}')

print('\n--- Lines 4460-4470 ---')
for i, l in enumerate(lines[4459:4470], start=4460):
    print(f'{i}: {l}')
