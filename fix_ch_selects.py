import re

file = r"d:\1002copiacopia2002ok\pro\data_src\index.html"
with open(file, encoding="utf-8") as f:
    html = f.read()

replacements = [
    ("ch-temp-auto-min",   10, 90,  1,    40),
    ("ch-temp-auto-max",   10, 90,  1,    65),
    ("ch-temp-manual-min", 10, 90,  1,    40),
    ("ch-temp-manual-max", 10, 90,  1,    65),
    ("ch-temp-min-c",      10, 90,  1,    45),
    ("ch-temp-hys-c",       1, 20,  0.5,   3),
    ("ch-temp-min-duty",    0, 100, 1,   100),
]

for cls, mn, mx, step, default in replacements:
    pat = r'<select class="' + re.escape(cls) + r'">\s*(?:<option[^>]*>[^<]*</option>\s*)*</select>'
    rep = f'<input type="number" class="{cls}" min="{mn}" max="{mx}" step="{step}" value="{default}">'
    count = len(re.findall(pat, html, re.DOTALL))
    html = re.sub(pat, rep, html, flags=re.DOTALL)
    print(f"{cls}: {count} replaced")

with open(file, "w", encoding="utf-8") as f:
    f.write(html)

print("Done")
