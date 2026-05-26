import pdfplumber

pdf_path = r'C:\Users\Utilizador\OneDrive - IPLeiria\Documents\1aa_SOLAR_DIV_dist\melhorias\Gmail - Gestor Excedentes.pdf'

with pdfplumber.open(pdf_path) as pdf:
    print(f"Total de páginas: {len(pdf.pages)}")
    for i, page in enumerate(pdf.pages):
        print(f"\n{'='*60}")
        print(f"PAGINA {i+1}")
        print('='*60)
        t = page.extract_text()
        print(t if t else '[sem texto - pode ser imagem/screenshot]')
