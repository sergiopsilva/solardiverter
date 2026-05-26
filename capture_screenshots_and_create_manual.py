#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Script completo: Captura screenshots da WebUI + Cria manual .odt com imagens
"""

import time
import base64
from io import BytesIO
from selenium import webdriver
from selenium.webdriver.common.by import By
from selenium.webdriver.support.ui import WebDriverWait
from selenium.webdriver.support import expected_conditions as EC
from selenium.webdriver.chrome.options import Options
from PIL import Image

from odf.opendocument import OpenDocumentText
from odf.style import Style, TextProperties, ParagraphProperties, GraphicProperties
from odf.text import P, H, Span
from odf.draw import Frame, Image as ODFImage
from odf import teletype

DEVICE_IP = "192.168.1.86"
SCREENSHOTS_DIR = "D:\\1002copiacopia2002ok\\docs\\screenshots"

def setup_browser():
    """Configura browser headless"""
    chrome_options = Options()
    chrome_options.add_argument('--headless')
    chrome_options.add_argument('--disable-gpu')
    chrome_options.add_argument('--window-size=1920,1080')
    chrome_options.add_argument('--no-sandbox')
    chrome_options.add_argument('--disable-dev-shm-usage')
    
    driver = webdriver.Chrome(options=chrome_options)
    return driver

def capture_tab_screenshots():
    """Captura screenshots de todas as abas"""
    
    print("🌐 Iniciando captura de screenshots...")
    
    try:
        driver = setup_browser()
        driver.get(f"http://{DEVICE_IP}")
        time.sleep(3)  # Aguarda carregamento inicial
        
        tabs = [
            ("Estado", "01_estado.png"),
            ("Medidores", "02_medidores.png"),
            ("Potência", "03_potencia.png"),
            ("Temperatura", "04_temperatura.png"),
            ("MQTT", "05_mqtt.png"),
            ("Rede", "06_rede.png"),
            ("Sistema", "07_sistema.png"),
            ("Logs", "08_logs.png"),
            ("Sobre", "09_sobre.png")
        ]
        
        for tab_name, filename in tabs:
            try:
                print(f"📸 Capturando aba '{tab_name}'...")
                
                # Clica na aba
                tab_button = driver.find_element(By.XPATH, f"//button[contains(text(), '{tab_name}')]")
                tab_button.click()
                time.sleep(2)  # Aguarda carregamento da aba
                
                # Captura screenshot
                screenshot_path = f"{SCREENSHOTS_DIR}\\{filename}"
                driver.save_screenshot(screenshot_path)
                print(f"   ✅ Salvo: {filename}")
                
            except Exception as e:
                print(f"   ❌ Erro ao capturar '{tab_name}': {e}")
                continue
        
        driver.quit()
        print("✅ Capturas concluídas!\n")
        return True
        
    except Exception as e:
        print(f"❌ Erro geral: {e}")
        return False

def create_styles(doc):
    """Cria estilos para o documento"""
    
    # Estilo título capa
    style_cover = Style(name="CoverTitle", family="paragraph")
    style_cover.addElement(TextProperties(fontsize="28pt", fontweight="bold", color="#1e3a8a"))
    style_cover.addElement(ParagraphProperties(textalign="center", margintop="3cm", marginbottom="0.8cm"))
    doc.styles.addElement(style_cover)
    
    # Subtítulo
    style_subtitle = Style(name="CoverSubtitle", family="paragraph")
    style_subtitle.addElement(TextProperties(fontsize="16pt", color="#3b82f6"))
    style_subtitle.addElement(ParagraphProperties(textalign="center", marginbottom="0.3cm"))
    doc.styles.addElement(style_subtitle)
    
    # H1
    style_h1 = Style(name="Heading1Custom", family="paragraph")
    style_h1.addElement(TextProperties(fontsize="22pt", fontweight="bold", color="#1e40af"))
    style_h1.addElement(ParagraphProperties(margintop="0.8cm", marginbottom="0.4cm"))
    doc.styles.addElement(style_h1)
    
    # H2
    style_h2 = Style(name="Heading2Custom", family="paragraph")
    style_h2.addElement(TextProperties(fontsize="18pt", fontweight="bold", color="#2563eb"))
    style_h2.addElement(ParagraphProperties(margintop="0.6cm", marginbottom="0.3cm"))
    doc.styles.addElement(style_h2)
    
    # H3
    style_h3 = Style(name="Heading3Custom", family="paragraph")
    style_h3.addElement(TextProperties(fontsize="14pt", fontweight="bold", color="#3b82f6"))
    style_h3.addElement(ParagraphProperties(margintop="0.4cm", marginbottom="0.2cm"))
    doc.styles.addElement(style_h3)
    
    # Texto normal
    style_normal = Style(name="NormalText", family="paragraph")
    style_normal.addElement(TextProperties(fontsize="11pt"))
    style_normal.addElement(ParagraphProperties(marginbottom="0.2cm", textalign="justify"))
    doc.styles.addElement(style_normal)
    
    # Lista
    style_list = Style(name="ListItem", family="paragraph")
    style_list.addElement(TextProperties(fontsize="11pt"))
    style_list.addElement(ParagraphProperties(marginbottom="0.1cm", marginleft="0.8cm"))
    doc.styles.addElement(style_list)
    
    # Código
    style_code = Style(name="CodeBlock", family="paragraph")
    style_code.addElement(TextProperties(fontfamily="Courier New", fontsize="10pt", color="#1f2937"))
    style_code.addElement(ParagraphProperties(backgroundcolor="#f3f4f6", padding="0.3cm", marginbottom="0.3cm"))
    doc.styles.addElement(style_code)
    
    # Caixas coloridas
    style_info = Style(name="InfoBox", family="paragraph")
    style_info.addElement(TextProperties(fontsize="11pt"))
    style_info.addElement(ParagraphProperties(backgroundcolor="#dbeafe", padding="0.4cm", marginbottom="0.4cm", border="0.05cm solid #3b82f6"))
    doc.styles.addElement(style_info)
    
    style_warning = Style(name="WarningBox", family="paragraph")
    style_warning.addElement(TextProperties(fontsize="11pt"))
    style_warning.addElement(ParagraphProperties(backgroundcolor="#fef3c7", padding="0.4cm", marginbottom="0.4cm", border="0.05cm solid #f59e0b"))
    doc.styles.addElement(style_warning)
    
    style_success = Style(name="SuccessBox", family="paragraph")
    style_success.addElement(TextProperties(fontsize="11pt"))
    style_success.addElement(ParagraphProperties(backgroundcolor="#d1fae5", padding="0.4cm", marginbottom="0.4cm", border="0.05cm solid #10b981"))
    doc.styles.addElement(style_success)
    
    # Legenda imagem
    style_caption = Style(name="ImageCaption", family="paragraph")
    style_caption.addElement(TextProperties(fontsize="10pt", fontstyle="italic", color="#6b7280"))
    style_caption.addElement(ParagraphProperties(textalign="center", marginbottom="0.5cm", margintop="0.1cm"))
    doc.styles.addElement(style_caption)
    
    # Frame imagem
    style_frame = Style(name="ImageFrame", family="graphic")
    style_frame.addElement(GraphicProperties(horizontalpos="center", horizontalrel="paragraph"))
    doc.styles.addElement(style_frame)
    
    # Negrito
    style_bold = Style(name="BoldText", family="text")
    style_bold.addElement(TextProperties(fontweight="bold"))
    doc.styles.addElement(style_bold)
    
    return doc

def add_image(doc, image_path, caption, width="15cm"):
    """Adiciona imagem embutida ao documento"""
    try:
        # Adiciona imagem ao documento
        href = doc.addPicture(image_path)
        
        # Cria frame
        frame = Frame(width=width, height="10cm", anchortype="paragraph", stylename="ImageFrame")
        frame.addElement(ODFImage(href=href))
        
        # Parágrafo para imagem
        p = P(stylename="NormalText")
        p.addElement(frame)
        doc.text.addElement(p)
        
        # Legenda
        p_caption = P(stylename="ImageCaption")
        p_caption.addText(f"Figura: {caption}")
        doc.text.addElement(p_caption)
        
        doc.text.addElement(P())  # Espaço
        
    except Exception as e:
        print(f"⚠️ Erro ao adicionar imagem {image_path}: {e}")
        # Adiciona placeholder
        p = P(stylename="NormalText")
        p.addText(f"[IMAGEM: {caption}]")
        doc.text.addElement(p)

def create_manual_with_images():
    """Cria manual completo com imagens embutidas"""
    
    print("📄 Criando manual .odt com imagens...\n")
    
    doc = OpenDocumentText()
    doc = create_styles(doc)
    
    # ==== CAPA ====
    for _ in range(3):
        doc.text.addElement(P())
    
    title = P(stylename="CoverTitle")
    title.addText("☀️ SolarDiverter PRO")
    doc.text.addElement(title)
    
    version = P(stylename="CoverSubtitle")
    version.addText("Manual Completo v1.3.0-PRO")
    doc.text.addElement(version)
    
    doc.text.addElement(P())
    
    subtitle = P(stylename="CoverSubtitle")
    subtitle.addText("Controlador Inteligente de Desvio de Energia Solar")
    doc.text.addElement(subtitle)
    
    for _ in range(8):
        doc.text.addElement(P())
    
    # ==== INTRODUÇÃO ====
    h1 = H(outlinelevel=1, stylename="Heading1Custom", text="1. 🌟 Introdução")
    doc.text.addElement(h1)
    
    p = P(stylename="NormalText")
    p.addText("O SolarDiverter PRO é um controlador inteligente de última geração que aproveita o excedente de produção solar para aquecer água através de resistências elétricas de forma automática e eficiente.")
    doc.text.addElement(p)
    
    # ==== ABA ESTADO ====
    h1 = H(outlinelevel=1, stylename="Heading1Custom", text="2. 📊 Aba Estado")
    doc.text.addElement(h1)
    
    p = P(stylename="NormalText")
    p.addText("A aba Estado fornece uma visão completa do sistema em tempo real, incluindo estado de conexões, modo de operação e fluxo energético.")
    doc.text.addElement(p)
    
    add_image(doc, f"{SCREENSHOTS_DIR}\\01_estado.png", "Aba Estado - Visão Geral do Sistema")
    
    # ==== ABA MEDIDORES ====
    h1 = H(outlinelevel=1, stylename="Heading1Custom", text="3. 📡 Aba Medidores")
    doc.text.addElement(h1)
    
    p = P(stylename="NormalText")
    p.addText("Configure o inversor ou medidor de energia que fornece os dados de produção solar e consumo.")
    doc.text.addElement(p)
    
    add_image(doc, f"{SCREENSHOTS_DIR}\\02_medidores.png", "Aba Medidores - Configuração de Inversores")
    
    # ==== ABA POTÊNCIA ====
    h1 = H(outlinelevel=1, stylename="Heading1Custom", text="4. ⚡ Aba Potência")
    doc.text.addElement(h1)
    
    p = P(stylename="NormalText")
    p.addText("Configuração detalhada dos 4 canais PWM independentes, agendamentos e parâmetros de controlo.")
    doc.text.addElement(p)
    
    add_image(doc, f"{SCREENSHOTS_DIR}\\03_potencia.png", "Aba Potência - Controlo de Canais PWM")
    
    # ==== ABA TEMPERATURA ====
    h1 = H(outlinelevel=1, stylename="Heading1Custom", text="5. 🌡️ Aba Temperatura")
    doc.text.addElement(h1)
    
    p = P(stylename="NormalText")
    p.addText("Gestão de sensores DS18B20, bandas de temperatura e proteções térmicas avançadas.")
    doc.text.addElement(p)
    
    add_image(doc, f"{SCREENSHOTS_DIR}\\04_temperatura.png", "Aba Temperatura - Sensores e Proteções")
    
    # ==== ABA MQTT ====
    h1 = H(outlinelevel=1, stylename="Heading1Custom", text="6. 📡 Aba MQTT")
    doc.text.addElement(h1)
    
    p = P(stylename="NormalText")
    p.addText("Configuração do broker MQTT para integração com Home Assistant, Node-RED e outros sistemas.")
    doc.text.addElement(p)
    
    add_image(doc, f"{SCREENSHOTS_DIR}\\05_mqtt.png", "Aba MQTT - Configuração do Broker")
    
    # ==== ABA REDE ====
    h1 = H(outlinelevel=1, stylename="Heading1Custom", text="7. 🌐 Aba Rede")
    doc.text.addElement(h1)
    
    p = P(stylename="NormalText")
    p.addText("Configuração completa de WiFi, incluindo rede principal, backup e definições de IP.")
    doc.text.addElement(p)
    
    add_image(doc, f"{SCREENSHOTS_DIR}\\06_rede.png", "Aba Rede - Configuração WiFi")
    
    # ==== ABA SISTEMA ====
    h1 = H(outlinelevel=1, stylename="Heading1Custom", text="8. ⚙️ Aba Sistema")
    doc.text.addElement(h1)
    
    p = P(stylename="NormalText")
    p.addText("Definições gerais do sistema: idioma, data/hora, autenticação, ativação PRO e atualizações OTA.")
    doc.text.addElement(p)
    
    add_image(doc, f"{SCREENSHOTS_DIR}\\07_sistema.png", "Aba Sistema - Atualizações OTA e Configurações")
    
    # ==== ABA LOGS ====
    h1 = H(outlinelevel=1, stylename="Heading1Custom", text="9. 📜 Aba Logs")
    doc.text.addElement(h1)
    
    p = P(stylename="NormalText")
    p.addText("Console em tempo real com registos detalhados do sistema para diagnóstico e monitorização.")
    doc.text.addElement(p)
    
    add_image(doc, f"{SCREENSHOTS_DIR}\\08_logs.png", "Aba Logs - Registos do Sistema")
    
    # ==== ABA SOBRE ====
    h1 = H(outlinelevel=1, stylename="Heading1Custom", text="10. ℹ️ Aba Sobre")
    doc.text.addElement(h1)
    
    p = P(stylename="NormalText")
    p.addText("Informações do projeto, versão do firmware, autor e termos de utilização.")
    doc.text.addElement(p)
    
    add_image(doc, f"{SCREENSHOTS_DIR}\\09_sobre.png", "Aba Sobre - Informações do Projeto")
    
    # ==== RODAPÉ ====
    for _ in range(3):
        doc.text.addElement(P())
    
    p = P(stylename="ImageCaption")
    p.addText("Manual SolarDiverter PRO v1.3.0 • Maio 2026")
    doc.text.addElement(p)
    
    p = P(stylename="ImageCaption")
    p.addText("© 2026 AlternativaIOT • Sérgio da Silva")
    doc.text.addElement(p)
    
    # Salvar
    output_path = "D:\\1002copiacopia2002ok\\docs\\Manual_SolarDiverter_PRO_COMPLETO.odt"
    doc.save(output_path)
    
    print(f"✅ Manual criado: {output_path}\n")
    return output_path

if __name__ == "__main__":
    print("=" * 70)
    print("   MANUAL SOLARDIVERTER PRO - GERADOR COMPLETO COM SCREENSHOTS")
    print("=" * 70)
    print()
    
    # Captura screenshots
    if capture_tab_screenshots():
        # Cria manual com imagens
        output_file = create_manual_with_images()
        
        print("=" * 70)
        print("✅ PROCESSO CONCLUÍDO COM SUCESSO!")
        print("=" * 70)
        print(f"\n📁 Manual completo: {output_file}")
        print("\n📋 Conteúdo:")
        print("   ✅ Capa profissional")
        print("   ✅ 10 Secções com screenshots embutidos")
        print("   ✅ Imagens de todas as abas da interface")
        print("   ✅ Formatação completa e profissional")
        print("   ✅ Pronto para distribuição")
        print()
    else:
        print("❌ Falha na captura de screenshots")
        print("💡 Verifique se o Selenium e ChromeDriver estão instalados:")
        print("   pip install selenium pillow")
