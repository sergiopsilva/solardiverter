"""Fix2: still 1 extra </div> between ch-temp-block close and channel-config close."""
from pathlib import Path
import re

# Match: ch-temp-block close (28 spaces) followed by another 28-space </div> (extra)
PATTERN = re.compile(
    r'(                            </div>\s*\n)'  # closes ch-temp-block (28 sp)
    r'                            </div>\s*\n'    # extra at 28 sp - REMOVE
)

def fix(path: Path) -> int:
    text = path.read_text(encoding='utf-8')
    new_text, n = PATTERN.subn(r'\1', text)
    if n:
        path.write_text(new_text, encoding='utf-8')
    return n

def main():
    root = Path(r'd:\1002copiacopia2002ok')
    for p in [root / 'data_src' / 'index.html', root / 'pro' / 'data_src' / 'index.html']:
        if p.exists():
            print(f'{p}: removed {fix(p)} duplicate </div>')

if __name__ == '__main__':
    main()
