import re

with open(r'd:\1002copiacopia2002ok\pro\data_src\index.html', encoding='utf-8') as f:
    content = f.read()

lines = content.split('\n')

# Find auto_temp_min area
for i, l in enumerate(lines):
    if 'auto_temp_min' in l or 'auto_temp_max' in l or 'manual_temp_min' in l:
        start = max(0, i-2)
        end = min(len(lines), i+3)
        print(f'=== Line {i+1} ===')
        for j in range(start, end):
            print(f'{j+1}: {lines[j]}')
        print()

# Find channel temp inputs area
print('\n=== ch-temp-min-c occurrences ===')
for i, l in enumerate(lines):
    if 'ch-temp-min-c' in l or 'ch-temp-hys-c' in l:
        print(f'{i+1}: {l[:120]}')
