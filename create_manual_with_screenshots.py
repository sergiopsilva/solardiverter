#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Cria Manual SolarDiverter PRO em .odt com screenshots embutidos
Versão simplificada - usa screenshots já capturados
"""

import os
from odf.opendocument import OpenDocumentText
from odf.style import Style, TextProperties, ParagraphProperties, GraphicProperties
from odf.text import P, H, Span
from odf.draw import Frame, Image as ODFImage

SCREENSHOTS_DIR = "D:\\1002copiacopia2002ok\\docs\\screenshots"
OUTPUT_FILE = "D:\\1002copiacopia2002ok\\docs\\Manual_SolarDiverter_PRO_COMPLETO.odt"

def create_styles(doc):
    """Cria todos os estilos necessários"""
    
    # Título capa
    s = Style(name="CoverTitle", family="paragraph")
    s.addElement(TextProperties(fontsize="28pt", fontweight="bold", color="#1e3a8a"))
    s.addElement(ParagraphProperties(textalign="center", margintop="2cm", marginbottom="0.6cm"))
    doc.styles.addElement(s)
    
    # Subtítulo
    s = Style(name="Subtitle", family="paragraph")
    s.addElement(TextProperties(fontsize="16pt", color="#3b82f6"))
    s.addElement(ParagraphProperties(textalign="center", marginbottom="0.3cm"))
    doc.styles.addElement(s)
    
    # H1
    s = Style(name="H1", family="paragraph")
    s.addElement(TextProperties(fontsize="22pt", fontweight="bold", color="#1e40af"))
    s.addElement(ParagraphProperties(margintop="1cm", marginbottom="0.5cm"))
    doc.styles.addElement(s)
    
    # H2
    s = Style(name="H2", family="paragraph")
    s.addElement(TextProperties(fontsize="18pt", fontweight="bold", color="#2563eb"))
    s.addElement(ParagraphProperties(margintop="0.6cm", marginbottom="0.3cm"))
    doc.styles.addElement(s)
    
    # Texto normal
    s = Style(name="Normal", family="paragraph")
    s.addElement(TextProperties(fontsize="11pt"))
    s.addElement(ParagraphProperties(marginbottom="0.25cm", textalign="justify"))
    doc.styles.addElement(s)
    
    # Lista
    s = Style(name="List", family="paragraph")
    s.addElement(TextProperties(fontsize="11pt"))
    s.addElement(ParagraphProperties(marginbottom="0.15cm", marginleft="1cm"))
    doc.styles.addElement(s)
    
    # Código
    s = Style(name="Code", family="paragraph")
    s.addElement(TextProperties(fontfamily="Courier New", fontsize="10pt"))
    s.addElement(ParagraphProperties(backgroundcolor="#f5f5f5", padding="0.3cm", marginbottom="0.3cm"))
    doc.styles.addElement(s)
    
    # Info box
    s = Style(name="InfoBox", family="paragraph")
    s.addElement(TextProperties(fontsize="11pt"))
    s.addElement(ParagraphProperties(backgroundcolor="#dbeafe", padding="0.4cm", marginbottom="0.4cm"))
    doc.styles.addElement(s)
    
    # Warning box
    s = Style(name="WarnBox", family="paragraph")
    s.addElement(TextProperties(fontsize="11pt"))
    s.addElement(ParagraphProperties(backgroundcolor="#fef3c7", padding="0.4cm", marginbottom="0.4cm"))
    doc.styles.addElement(s)
    
    # Success box
    s = Style(name="SuccessBox", family="paragraph")
    s.addElement(TextProperties(fontsize="11pt"))
    s.addElement(ParagraphProperties(backgroundcolor="#d1fae5", padding="0.4cm", marginbottom="0.4cm"))
    doc.styles.addElement(s)
    
    # Legenda imagem
    s = Style(name="Caption", family="paragraph")
    s.addElement(TextProperties(fontsize="10pt", fontstyle="italic", color="#666666"))
    s.addElement(ParagraphProperties(textalign="center", marginbottom="0.5cm"))
    doc.styles.addElement(s)
    
    # Frame imagem
    s = Style(name="ImgFrame", family="graphic")
    s.addElement(GraphicProperties(horizontalpos="center", horizontalrel="paragraph"))
    doc.styles.addElement(s)
    
    # Negrito
    s = Style(name="Bold", family="text")
    s.addElement(TextProperties(fontweight="bold"))
    doc.styles.addElement(s)
    
    return doc

def add_image(doc, filename, caption):
    """Adiciona imagem se existir, senão adiciona placeholder"""
    image_path = os.path.join(SCREENSHOTS_DIR, filename)
    
    if os.path.exists(image_path):
        try:
            # Adiciona imagem ao documento e obtém o href
            href = doc.addPicture(image_path)
            
            # Cria frame para a imagem
            frame = Frame(width="15cm", height="10cm", anchortype="paragraph")
            
            # Cria elemento Image com o href
            img = ODFImage()
            img.setAttribute("href", href)
            frame.addElement(img)
            
            # Adiciona frame ao parágrafo
            p = P(stylename="Normal")
            p.addElement(frame)
            doc.text.addElement(p)
            
            # Adiciona legenda
            p_cap = P(stylename="Caption")
            p_cap.addText(f"📸 {caption}")
            doc.text.addElement(p_cap)
            doc.text.addElement(P())
            return True
        except Exception as e:
            print(f"   ⚠️ Erro ao embutir {filename}: {e}")
    
    # Placeholder se não existir
    p = P(stylename="InfoBox")
    p.addText(f"📸 [Screenshot: {caption}]")
    doc.text.addElement(p)
    return False

def create_manual():
    """Cria o manual completo"""
    
    print("📄 Criando Manual SolarDiverter PRO...\n")
    
    doc = OpenDocumentText()
    doc = create_styles(doc)
    
    # ========== CAPA ==========
    for _ in range(4):
        doc.text.addElement(P())
    
    p = P(stylename="CoverTitle")
    p.addText("☀️ SolarDiverter PRO")
    doc.text.addElement(p)
    
    p = P(stylename="Subtitle")
    p.addText("Manual de Utilizador Completo")
    doc.text.addElement(p)
    
    p = P(stylename="Subtitle")
    p.addText("Versão 1.3.0-PRO")
    doc.text.addElement(p)
    
    doc.text.addElement(P())
    
    # Centro style
    s = Style(name="Center", family="paragraph")
    s.addElement(ParagraphProperties(textalign="center"))
    doc.styles.addElement(s)
    
    p = P(stylename="Center")
    p.addText("Controlador Inteligente de Desvio de Energia Solar")
    doc.text.addElement(p)
    
    for _ in range(6):
        doc.text.addElement(P())
    
    p = P(stylename="Caption")
    p.addText("AlternativaIOT • Sérgio da Silva • Maio 2026")
    doc.text.addElement(p)
    
    for _ in range(2):
        doc.text.addElement(P())
    
    # ========== 1. INTRODUÇÃO ==========
    h = H(outlinelevel=1, stylename="H1")
    h.addText("1. 🌟 Introdução")
    doc.text.addElement(h)
    
    p = P(stylename="Normal")
    p.addText("O SolarDiverter PRO é um controlador inteligente de última geração que maximiza o aproveitamento da energia solar, redirecionando automaticamente o excedente de produção para aquecer água através de resistências elétricas.")
    doc.text.addElement(p)
    
    h2 = H(outlinelevel=2, stylename="H2")
    h2.addText("Características Principais")
    doc.text.addElement(h2)
    
    features = [
        "✅ 4 Canais PWM Independentes (versão PRO)",
        "✅ Controlo Automático Inteligente com algoritmo PID",
        "✅ 16 Agendamentos Programáveis (4 por canal)",
        "✅ Integração MQTT + Home Assistant Auto-Discovery",
        "✅ Atualizações OTA (Over-The-Air) via WiFi",
        "✅ Interface Web Multi-idioma (6 línguas)",
        "✅ Sensores DS18B20 e Proteções Térmicas",
        "✅ Suporte para 25+ marcas de inversores",
        "✅ Gráficos Históricos (48h + 30 dias)"
    ]
    
    for feat in features:
        p = P(stylename="List")
        p.addText(f"  {feat}")
        doc.text.addElement(p)
    
    doc.text.addElement(P())
    
    # ========== 2. INTERFACE - ABA ESTADO ==========
    h = H(outlinelevel=1, stylename="H1")
    h.addText("2. 📊 Aba Estado")
    doc.text.addElement(h)
    
    p = P(stylename="Normal")
    p.addText("A aba Estado é o painel principal que mostra o estado completo do sistema em tempo real.")
    doc.text.addElement(p)
    
    add_image(doc, "01_estado.png", "Aba Estado - Visão Geral do Sistema")
    
    h2 = H(outlinelevel=2, stylename="H2")
    h2.addText("Informações Apresentadas")
    doc.text.addElement(h2)
    
    items = [
        "Estado WiFi: Conectividade de rede (IP atribuído)",
        "MQTT: Estado da conexão ao broker",
        "Fonte de Dados: Dispositivo de leitura configurado",
        "Tempo Activo: Uptime desde último reinício",
        "Modo de Controlo: Desligado / Automático / Manual / BOOST",
        "Fluxo de Energia: PV, Rede, Casa, Inversor, Bateria, Diverter",
        "Canais PWM: Estado individual dos 4 canais",
        "Gráficos: Consumo 48h e Energia 30 dias"
    ]
    
    for item in items:
        p = P(stylename="List")
        p.addText(f"  • {item}")
        doc.text.addElement(p)
    
    doc.text.addElement(P())
    
    # ========== 3. ABA MEDIDORES ==========
    h = H(outlinelevel=1, stylename="H1")
    h.addText("3. 📡 Aba Medidores")
    doc.text.addElement(h)
    
    p = P(stylename="Normal")
    p.addText("Configure o inversor ou medidor de energia que fornece os dados de produção solar e consumo da rede.")
    doc.text.addElement(p)
    
    add_image(doc, "02_medidores.png", "Aba Medidores - Configuração de Inversores")
    
    p = P(stylename="Normal")
    p.addText("Suporta 25+ marcas incluindo: Shelly, GoodWe, Growatt, FoxESS, Solax, Fronius, Huawei, SolarEdge, SMA, Victron, Sungrow, Deye/Sunsynk, Sofar/ZCS e muitos outros.")
    doc.text.addElement(p)
    
    doc.text.addElement(P())
    
    # ========== 4. ABA POTÊNCIA ==========
    h = H(outlinelevel=1, stylename="H1")
    h.addText("4. ⚡ Aba Potência")
    doc.text.addElement(h)
    
    p = P(stylename="Normal")
    p.addText("A aba mais importante! Configure individualmente os 4 canais PWM, agendamentos e parâmetros de controlo.")
    doc.text.addElement(p)
    
    add_image(doc, "03_potencia.png", "Aba Potência - Controlo de Canais PWM")
    
    h2 = H(outlinelevel=2, stylename="H2")
    h2.addText("Configuração por Canal")
    doc.text.addElement(h2)
    
    items = [
        "Ativar/Desativar canal",
        "Nome personalizado (até 32 caracteres)",
        "GPIO associado (25, 26, 33, 5)",
        "Modo: Desligado / Auto / Manual / Boost",
        "PWM Manual (0-100%)",
        "Potência Máxima da resistência (W)",
        "Sensor de temperatura associado",
        "Até 4 agendamentos por canal"
    ]
    
    for item in items:
        p = P(stylename="List")
        p.addText(f"  • {item}")
        doc.text.addElement(p)
    
    doc.text.addElement(P())
    
    # ========== 5. ABA TEMPERATURA ==========
    h = H(outlinelevel=1, stylename="H1")
    h.addText("5. 🌡️ Aba Temperatura")
    doc.text.addElement(h)
    
    p = P(stylename="Normal")
    p.addText("Gestão completa de sensores DS18B20, bandas de temperatura e proteções térmicas avançadas.")
    doc.text.addElement(p)
    
    add_image(doc, "04_temperatura.png", "Aba Temperatura - Sensores e Proteções")
    
    doc.text.addElement(P())
    
    # ========== 6. ABA MQTT ==========
    h = H(outlinelevel=1, stylename="H1")
    h.addText("6. 📡 Aba MQTT")
    doc.text.addElement(h)
    
    p = P(stylename="Normal")
    p.addText("Configure a integração MQTT para Home Assistant, Node-RED ou outros sistemas de automação.")
    doc.text.addElement(p)
    
    add_image(doc, "05_mqtt.png", "Aba MQTT - Configuração do Broker")
    
    p = P(stylename="SuccessBox")
    span_bold = Span(stylename="Bold")
    span_bold.addText("💚 AUTO-DISCOVERY: ")
    p.addElement(span_bold)
    p.addText("O SolarDiverter configura automaticamente todas as entidades no Home Assistant! Basta ativar MQTT.")
    doc.text.addElement(p)
    
    doc.text.addElement(P())
    
    # ========== 7. ABA REDE ==========
    h = H(outlinelevel=1, stylename="H1")
    h.addText("7. 🌐 Aba Rede")
    doc.text.addElement(h)
    
    p = P(stylename="Normal")
    p.addText("Configuração completa de WiFi: rede principal, rede backup, IP estático ou DHCP.")
    doc.text.addElement(p)
    
    add_image(doc, "06_rede.png", "Aba Rede - Configuração WiFi")
    
    p = P(stylename="WarnBox")
    span_bold = Span(stylename="Bold")
    span_bold.addText("⚠️ ATENÇÃO: ")
    p.addElement(span_bold)
    p.addText("O ESP32 apenas suporta redes WiFi 2.4GHz. Redes 5GHz NÃO são compatíveis!")
    doc.text.addElement(p)
    
    doc.text.addElement(P())
    
    # ========== 8. ABA SISTEMA ==========
    h = H(outlinelevel=1, stylename="H1")
    h.addText("8. ⚙️ Aba Sistema")
    doc.text.addElement(h)
    
    p = P(stylename="Normal")
    p.addText("Definições gerais: idioma, data/hora, autenticação, ativação PRO, backup e atualizações OTA.")
    doc.text.addElement(p)
    
    add_image(doc, "07_sistema.png", "Aba Sistema - OTA e Configurações Gerais")
    
    h2 = H(outlinelevel=2, stylename="H2")
    h2.addText("Atualizações OTA")
    doc.text.addElement(h2)
    
    p = P(stylename="InfoBox")
    span_bold = Span(stylename="Bold")
    span_bold.addText("📋 ORDEM CORRETA: ")
    p.addElement(span_bold)
    p.addText("1️⃣ Primeiro atualize o Firmware (.bin) | 2️⃣ Depois atualize a Interface Web (SPIFFS .bin)")
    doc.text.addElement(p)
    
    doc.text.addElement(P())
    
    # ========== 9. ABA LOGS ==========
    h = H(outlinelevel=1, stylename="H1")
    h.addText("9. 📜 Aba Logs")
    doc.text.addElement(h)
    
    p = P(stylename="Normal")
    p.addText("Console em tempo real com registos detalhados do sistema para diagnóstico, monitorização e debug.")
    doc.text.addElement(p)
    
    add_image(doc, "08_logs.png", "Aba Logs - Registos do Sistema")
    
    doc.text.addElement(P())
    
    # ========== 10. ABA SOBRE ==========
    h = H(outlinelevel=1, stylename="H1")
    h.addText("10. ℹ️ Aba Sobre")
    doc.text.addElement(h)
    
    p = P(stylename="Normal")
    p.addText("Informações do projeto, versão do firmware, Device ID, licença e termos de utilização.")
    doc.text.addElement(p)
    
    add_image(doc, "09_sobre.png", "Aba Sobre - Informações do Projeto")
    
    doc.text.addElement(P())
    
    # ========== RODAPÉ ==========
    for _ in range(3):
        doc.text.addElement(P())
    
    p = P(stylename="Caption")
    p.addText("━" * 60)
    doc.text.addElement(p)
    
    p = P(stylename="Caption")
    p.addText("Manual SolarDiverter PRO v1.3.0 • Versão 1.0 • Maio 2026")
    doc.text.addElement(p)
    
    p = P(stylename="Caption")
    p.addText("© 2026 AlternativaIOT • Sérgio da Silva • Todos os direitos reservados")
    doc.text.addElement(p)
    
    p = P(stylename="Caption")
    p.addText("Documentação completa: docs/MANUAL_COMPLETO_PT.md")
    doc.text.addElement(p)
    
    # Salvar
    doc.save(OUTPUT_FILE)
    print(f"✅ Manual criado: {OUTPUT_FILE}\n")
    return OUTPUT_FILE

if __name__ == "__main__":
    print("=" * 70)
    print("  MANUAL SOLARDIVERTER PRO - GERADOR .ODT COM SCREENSHOTS")
    print("=" * 70)
    print()
    
    # Verificar screenshots
    screenshots = [
        "01_estado.png",
        "02_medidores.png",
        "03_potencia.png",
        "04_temperatura.png",
        "05_mqtt.png",
        "06_rede.png",
        "07_sistema.png",
        "08_logs.png",
        "09_sobre.png"
    ]
    
    print("📸 Verificando screenshots disponíveis:\n")
    found = 0
    for img in screenshots:
        path = os.path.join(SCREENSHOTS_DIR, img)
        if os.path.exists(path):
            print(f"   ✅ {img}")
            found += 1
        else:
            print(f"   ⚠️ {img} (será placeholder)")
    
    print(f"\n📊 {found}/{len(screenshots)} screenshots encontrados\n")
    print("-" * 70)
    print()
    
    output_file = create_manual()
    
    print("=" * 70)
    print("✅ MANUAL CRIADO COM SUCESSO!")
    print("=" * 70)
    print(f"\n📁 Localização: {output_file}\n")
    print("📋 Características:")
    print("   ✅ Capa profissional")
    print("   ✅ 10 Secções completas")
    print(f"   ✅ {found} screenshots embutidos")
    print("   ✅ Formatação profissional (H1, H2, caixas coloridas)")
    print("   ✅ Pronto para distribuição")
    print("\n💡 Abra no LibreOffice Writer, MS Word ou Google Docs\n")
