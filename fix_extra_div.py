"""Remove os 2 </div> extra deixados por engano após cada bloco ch-temp."""
from pathlib import Path
import re

# Padrão exato do erro: depois do bloco ch-temp-block, há
#   </div>          (closes ch-temp-block)
# </div>            (extra - não indentado)
# Queremos remover o </div> NÃO indentado que vem entre ch-temp-block e a próxima </div> indentada
# (que fecha channel-config)
PATTERN = re.compile(
    r'(                            </div>\s*\n)'  # closes ch-temp-block (correct)
    r'</div>\s*\n'                                # extra! to remove
    r'(                    </div>)'               # closes channel-config (correct)
)

def fix(path: Path) -> int:
    text = path.read_text(encoding='utf-8')
    new_text, n = PATTERN.subn(r'\1\2\n', text)
    if n:
        path.write_text(new_text, encoding='utf-8')
    return n


def main():
    root = Path(r'd:\1002copiacopia2002ok')
    for p in [root / 'data_src' / 'index.html', root / 'pro' / 'data_src' / 'index.html']:
        if p.exists():
            print(f'{p}: removed {fix(p)} extra </div>')


if __name__ == '__main__':
    main()
