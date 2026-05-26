#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Script para criar Manual Completo do SolarDiverter em formato .odt
com imagens embutidas (capturas de ecrã da interface web)
"""

import io
import base64
from odf.opendocument import OpenDocumentText
from odf.style import Style, TextProperties, ParagraphProperties, GraphicProperties, TableColumnProperties, TableCellProperties
from odf.text import P, H, Span, LineBreak, List, ListItem, ListLevelStyleBullet
from odf.draw import Frame, Image
from odf import teletype
from odf.table import Table, TableColumn, TableRow, TableCell
import urllib.request
import urllib.parse

# Configuração do navegador para capturar screenshots
DEVICE_IP = "192.168.1.86"
SCREENSHOT_DELAY = 2  # segundos para aguardar carregamento

def create_styles(doc):
    """Cria estilos para o documento"""
    
    # Estilo para título principal
    style_title = Style(name="Title", family="paragraph")
    style_title.addElement(TextProperties(
        fontsize="24pt", 
        fontweight="bold", 
        color="#1e40af"
    ))
    style_title.addElement(ParagraphProperties(
        textalign="center",
        marginbottom="0.5cm"
    ))
    doc.styles.addElement(style_title)
    
    # Estilo para cabeçalho H1
    style_h1 = Style(name="Heading1Custom", family="paragraph")
    style_h1.addElement(TextProperties(
        fontsize="20pt", 
        fontweight="bold",
        color="#2563eb"
    ))
    style_h1.addElement(ParagraphProperties(
        margintop="0.6cm",
        marginbottom="0.3cm"
    ))
    doc.styles.addElement(style_h1)
    
    # Estilo para cabeçalho H2
    style_h2 = Style(name="Heading2Custom", family="paragraph")
    style_h2.addElement(TextProperties(
        fontsize="16pt", 
        fontweight="bold",
        color="#3b82f6"
    ))
    style_h2.addElement(ParagraphProperties(
        margintop="0.5cm",
        marginbottom="0.2cm"
    ))
    doc.styles.addElement(style_h2)
    
    # Estilo para cabeçalho H3
    style_h3 = Style(name="Heading3Custom", family="paragraph")
    style_h3.addElement(TextProperties(
        fontsize="14pt", 
        fontweight="bold",
        color="#60a5fa"
    ))
    style_h3.addElement(ParagraphProperties(
        margintop="0.4cm",
        marginbottom="0.15cm"
    ))
    doc.styles.addElement(style_h3)
    
    # Estilo para texto normal
    style_normal = Style(name="NormalText", family="paragraph")
    style_normal.addElement(TextProperties(fontsize="11pt"))
    style_normal.addElement(ParagraphProperties(
        marginbottom="0.2cm",
        textalign="justify"
    ))
    doc.styles.addElement(style_normal)
    
    # Estilo para código/monospace
    style_code = Style(name="CodeText", family="text")
    style_code.addElement(TextProperties(
        fontfamily="Courier New",
        fontsize="10pt",
        backgroundcolor="#f3f4f6"
    ))
    doc.styles.addElement(style_code)
    
    # Estilo para negrito
    style_bold = Style(name="BoldText", family="text")
    style_bold.addElement(TextProperties(fontweight="bold"))
    doc.styles.addElement(style_bold)
    
    # Estilo para itálico
    style_italic = Style(name="ItalicText", family="text")
    style_italic.addElement(TextProperties(fontstyle="italic"))
    doc.styles.addElement(style_italic)
    
    # Estilo para avisos (caixa amarela)
    style_warning = Style(name="WarningBox", family="paragraph")
    style_warning.addElement(TextProperties(fontsize="11pt"))
    style_warning.addElement(ParagraphProperties(
        backgroundcolor="#fef3c7",
        padding="0.3cm",
        marginbottom="0.3cm",
        border="0.05cm solid #f59e0b"
    ))
    doc.styles.addElement(style_warning)
    
    # Estilo para informação (caixa azul)
    style_info = Style(name="InfoBox", family="paragraph")
    style_info.addElement(TextProperties(fontsize="11pt"))
    style_info.addElement(ParagraphProperties(
        backgroundcolor="#dbeafe",
        padding="0.3cm",
        marginbottom="0.3cm",
        border="0.05cm solid #3b82f6"
    ))
    doc.styles.addElement(style_info)
    
    # Estilo para sucesso (caixa verde)
    style_success = Style(name="SuccessBox", family="paragraph")
    style_success.addElement(TextProperties(fontsize="11pt"))
    style_success.addElement(ParagraphProperties(
        backgroundcolor="#d1fae5",
        padding="0.3cm",
        marginbottom="0.3cm",
        border="0.05cm solid #10b981"
    ))
    doc.styles.addElement(style_success)
    
    # Estilo para imagens
    style_image = Style(name="ImageFrame", family="graphic")
    style_image.addElement(GraphicProperties(
        horizontalpos="center",
        horizontalrel="paragraph",
        wrap="none"
    ))
    doc.styles.addElement(style_image)
    
    return doc

def add_title(doc, text):
    """Adiciona título principal"""
    title = H(outlinelevel=1, stylename="Title", text=text)
    doc.text.addElement(title)

def add_h1(doc, text):
    """Adiciona cabeçalho H1"""
    h1 = H(outlinelevel=1, stylename="Heading1Custom", text=text)
    doc.text.addElement(h1)

def add_h2(doc, text):
    """Adiciona cabeçalho H2"""
    h2 = H(outlinelevel=2, stylename="Heading2Custom", text=text)
    doc.text.addElement(h2)

def add_h3(doc, text):
    """Adiciona cabeçalho H3"""
    h3 = H(outlinelevel=3, stylename="Heading3Custom", text=text)
    doc.text.addElement(h3)

def add_paragraph(doc, text, style="NormalText"):
    """Adiciona parágrafo"""
    p = P(stylename=style)
    p.addText(text)
    doc.text.addElement(p)

def add_code_block(doc, code):
    """Adiciona bloco de código"""
    p = P(stylename="NormalText")
    span = Span(stylename="CodeText")
    span.addText(code)
    p.addElement(span)
    doc.text.addElement(p)

def add_bullet_list(doc, items):
    """Adiciona lista com bullets"""
    for item in items:
        p = P(stylename="NormalText")
        p.addText(f"  • {item}")
        doc.text.addElement(p)

def add_image_placeholder(doc, filename, caption):
    """Adiciona placeholder para imagem"""
    # Frame para imagem
    p = P(stylename="NormalText")
    p.addText(f"[IMAGEM: {caption}]")
    doc.text.addElement(p)
    
    # Legenda
    p_caption = P(stylename="NormalText")
    caption_span = Span(stylename="ItalicText")
    caption_span.addText(f"Figura: {caption}")
    p_caption.addElement(caption_span)
    doc.text.addElement(p_caption)
    
    # Espaço
    doc.text.addElement(P())

def add_separator(doc):
    """Adiciona linha separadora"""
    p = P(stylename="NormalText")
    p.addText("─" * 80)
    doc.text.addElement(p)

def create_manual():
    """Cria o documento .odt completo"""
    
    # Criar documento
    doc = OpenDocumentText()
    doc = create_styles(doc)
    
    # ============================================================================
    # CAPA E INTRODUÇÃO
    # ============================================================================
    
    add_title(doc, "📘 Manual Completo do SolarDiverter PRO")
    add_paragraph(doc, "Versão 1.3.0-PRO")
    add_paragraph(doc, "Controlador Inteligente de Desvio de Energia Solar")
    add_paragraph(doc, "")
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # ÍNDICE (simplificado)
    # ============================================================================
    
    add_h1(doc, "📋 Índice")
    add_bullet_list(doc, [
        "1. Introdução",
        "2. Acesso à Interface Web",
        "3. Aba Estado",
        "4. Aba Medidores",
        "5. Aba Potência",
        "6. Aba Temperatura",
        "7. Aba MQTT",
        "8. Aba Rede",
        "9. Aba Sistema",
        "10. Aba Logs",
        "11. Aba Sobre",
        "12. Resolução de Problemas"
    ])
    add_paragraph(doc, "")
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # 1. INTRODUÇÃO
    # ============================================================================
    
    add_h1(doc, "🌟 1. Introdução")
    
    add_paragraph(doc, "O SolarDiverter PRO é um controlador inteligente que aproveita o excedente de produção solar, redirecionando-o para aquecer água através de resistências elétricas de forma automática e eficiente.")
    
    add_h3(doc, "Características Principais:")
    add_bullet_list(doc, [
        "✅ 4 Canais PWM Independentes (versão PRO)",
        "✅ Controlo Automático por Excedente Solar",
        "✅ Agendamentos Personalizáveis (4 por canal)",
        "✅ Integração MQTT e Home Assistant",
        "✅ Atualizações OTA (Over-The-Air)",
        "✅ Interface Web Multi-idioma (6 idiomas: PT, EN, ES, FR, DE, IT)",
        "✅ Controlo de Temperatura DS18B20",
        "✅ Proteções Térmicas Avançadas",
        "✅ Modos: Desligado, Automático, Manual, BOOST"
    ])
    
    add_paragraph(doc, "", style="InfoBox")
    p = P(stylename="InfoBox")
    p.addText("ℹ️ VERSÃO PRO: Este manual documenta a versão PRO que suporta 4 canais PWM independentes com controlo individual. A versão LITE suporta apenas 1 canal.")
    doc.text.addElement(p)
    
    add_paragraph(doc, "")
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # 2. ACESSO À INTERFACE WEB
    # ============================================================================
    
    add_h1(doc, "🌐 2. Acesso à Interface Web")
    
    add_h2(doc, "Passo 1: Conectar à Rede WiFi")
    add_paragraph(doc, "No primeiro arranque, o SolarDiverter cria uma rede WiFi própria:")
    add_code_block(doc, "SSID: SolarDiverter_XXXXXX\nPassword: 12345678")
    
    add_h2(doc, "Passo 2: Aceder à Interface")
    add_bullet_list(doc, [
        "1. Conecte-se à rede WiFi do dispositivo",
        "2. Abra o navegador e aceda a: http://192.168.4.1",
        "3. Configure a sua rede WiFi na aba Rede",
        "4. O dispositivo conecta-se à sua rede local",
        "5. Aceda ao novo IP atribuído (visível no router)"
    ])
    
    add_h2(doc, "Interface Principal")
    add_paragraph(doc, "A interface é composta por 10 abas na barra de navegação:")
    add_bullet_list(doc, [
        "Estado - Visão geral do sistema",
        "Medidores - Configuração do inversor/medidor",
        "Potência - Controlo de PWM e canais",
        "Temperatura - Sensores e proteções térmicas",
        "MQTT - Configuração MQTT",
        "Rede - Configuração WiFi",
        "Sistema - Definições gerais e OTA",
        "Logs - Registos do sistema",
        "Sobre - Informações e versão",
        "Reiniciar - Reiniciar dispositivo"
    ])
    
    add_image_placeholder(doc, "01_estado.png", "Interface Principal - Aba Estado")
    
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # 3. ABA ESTADO
    # ============================================================================
    
    add_h1(doc, "📊 3. Aba Estado")
    
    add_h2(doc, "Visão Geral")
    add_paragraph(doc, "Esta aba mostra o estado atual do sistema em tempo real com informações essenciais e controlo de modos.")
    
    add_h3(doc, "Estado do Sistema")
    add_paragraph(doc, "Apresenta informações essenciais:")
    
    add_paragraph(doc, "Estado WiFi:")
    add_bullet_list(doc, [
        "🟢 Ligado - Conectado à rede WiFi (mostra IP)",
        "🔴 Offline - Sem conexão"
    ])
    
    add_paragraph(doc, "MQTT:")
    add_bullet_list(doc, [
        "🟢 Ligado - Conectado ao broker MQTT",
        "🔴 Desligado - Sem conexão MQTT"
    ])
    
    add_paragraph(doc, "Fonte de Dados:")
    add_bullet_list(doc, [
        "Mostra o inversor/medidor configurado",
        "Exemplo: Shelly — Shelly EM (Gen1) (192.168.1.18)"
    ])
    
    add_paragraph(doc, "Tempo Activo:")
    add_bullet_list(doc, [
        "Tempo desde o último reinício",
        "Formato: Xh Ym"
    ])
    
    add_h3(doc, "Modo de Controlo")
    add_paragraph(doc, "Selecione o modo de operação:")
    
    add_paragraph(doc, "1. 🔴 Desligado:")
    add_bullet_list(doc, [
        "PWM totalmente desligado (0%)",
        "Não consome energia",
        "Use quando não quiser aquecer água"
    ])
    
    add_paragraph(doc, "2. ⚡ Automático (RECOMENDADO):")
    add_bullet_list(doc, [
        "Ajusta PWM automaticamente baseado no excedente solar",
        "Mantém importação/exportação próxima do setpoint",
        "Algoritmo PID inteligente",
        "Melhor eficiência energética"
    ])
    
    add_paragraph(doc, "3. 🔧 Manual:")
    add_bullet_list(doc, [
        "Controlo manual do PWM (0-100%)",
        "Ignora leituras de excedente",
        "Útil para testes ou aquecimento forçado"
    ])
    
    add_paragraph(doc, "4. 🚀 BOOST:")
    add_bullet_list(doc, [
        "Modo de aquecimento máximo",
        "PWM a 100% independente do excedente",
        "Pode importar da rede se necessário",
        "Use temporariamente para aquecimento rápido"
    ])
    
    add_h3(doc, "Fluxo de Energia")
    add_paragraph(doc, "Visualização em tempo real do fluxo energético:")
    
    add_bullet_list(doc, [
        "☀️ PV (Fotovoltaico) - Produção solar atual em Watts",
        "⚡ Rede - Potência da rede (+ importação / - exportação)",
        "🏠 Casa - Consumo total da habitação",
        "🔁 Inversor - Potência do inversor híbrido",
        "🔋 Bateria - Estado de carga (SOC %) e potência",
        "🤖 Diverter - Potência atual e percentagem PWM"
    ])
    
    add_h3(doc, "🔌 Canais PWM")
    add_paragraph(doc, "A interface mostra até 4 canais independentes (versão PRO):")
    
    add_bullet_list(doc, [
        "Canal 1 (GPIO 25) - Sempre disponível",
        "Canal 2 (GPIO 26) 🔒 Requer PRO",
        "Canal 3 (GPIO 33) 🔒 Requer PRO",
        "Canal 4 (GPIO 5) 🔒 Requer PRO"
    ])
    
    add_paragraph(doc, "Cada canal mostra:")
    add_bullet_list(doc, [
        "Nome configurável",
        "Potência atual (W)",
        "Duty cycle (%)",
        "Estado (Ligado/Desligado)"
    ])
    
    p = P(stylename="InfoBox")
    p.addText("ℹ️ Nota PRO: Os canais 2, 3 e 4 ficam bloqueados até ativar a licença PRO. Aparecem visíveis mas não configuráveis.")
    doc.text.addElement(p)
    
    add_h3(doc, "Gráficos Históricos")
    add_paragraph(doc, "Dois gráficos de análise:")
    add_bullet_list(doc, [
        "Consumo da Resistência (últimas 48h) - Barras horárias",
        "Energia Desviada Diária (últimos 30 dias) - Total por dia"
    ])
    
    add_image_placeholder(doc, "01_estado.png", "Aba Estado - Visão completa do sistema")
    
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # 4. ABA MEDIDORES
    # ============================================================================
    
    add_h1(doc, "📡 4. Aba Medidores")
    
    add_h2(doc, "Configuração do Leitor de Energia")
    add_paragraph(doc, "Esta aba permite configurar o dispositivo que mede a produção solar e consumo da rede.")
    
    add_h3(doc, "Passo 1: Selecionar Marca")
    add_paragraph(doc, "Lista completa de 25+ marcas suportadas:")
    add_bullet_list(doc, [
        "🔌 Shelly (EM, 3EM, Pro 3EM, Pro EM 50, EM Gen3)",
        "🟦 GoodWe (todos os modelos)",
        "🌱 Growatt",
        "🦊 FoxESS",
        "☀️ Solax",
        "🇦🇹 Fronius",
        "🇨🇳 Huawei",
        "🔶 SolarEdge",
        "🇩🇪 SMA",
        "🔵 Victron",
        "🌞 Sungrow",
        "🔆 Deye / Sunsynk",
        "💚 Sofar / ZCS",
        "⚡ FreeDS, FreePocket",
        "🌐 Enphase Envoy",
        "⚙️ Genérico / Custom",
        "📊 Energy Meters",
        "🔌 Porta HAN Contador Inteligente",
        "📡 MQTT Server",
        "🟩 Solis (Ginlong)",
        "🛠️ Simulado (para testes)",
        "⚡ Sigenergy",
        "🌍 Solplanet / AISWEI"
    ])
    
    add_h3(doc, "Passo 2: Selecionar Modelo/Série")
    add_paragraph(doc, "Após escolher a marca, selecione o modelo específico.")
    add_paragraph(doc, "Indicador ✅ Testado: Modelos com este ícone foram testados e validados.")
    
    add_h3(doc, "Passo 3: Configurar Conexão")
    add_paragraph(doc, "Para dispositivos HTTP/Modbus:")
    add_code_block(doc, "Endereço IP: 192.168.1.18\n(Deve estar na mesma rede que o SolarDiverter)")
    
    add_h3(doc, "☀️ Leitores PV Adicionais (PRO)")
    add_paragraph(doc, "Funcionalidade PRO exclusiva: Configure até 2 dispositivos secundários para leitura de produção fotovoltaica adicional.")
    
    add_paragraph(doc, "Quando usar:")
    add_bullet_list(doc, [
        "Painéis adicionais não monitorizados pelo inversor principal",
        "Strings independentes",
        "Micro-inversores separados"
    ])
    
    add_paragraph(doc, "Como funciona:")
    add_bullet_list(doc, [
        "A soma das leituras PV substitui o valor do dispositivo principal",
        "Exemplo: Inversor 5000W + PV Secundário 800W = Total 5800W"
    ])
    
    add_h3(doc, "🔍 Modbus Scanner (PRO)")
    add_paragraph(doc, "Ferramenta avançada para descobrir e testar registos Modbus:")
    add_bullet_list(doc, [
        "Tipo de Registo: Holding (FC3) ou Input (FC4)",
        "Tamanho: 16-bit ou 32-bit",
        "Scan automático de registos"
    ])
    
    add_image_placeholder(doc, "02_medidores.png", "Aba Medidores - Configuração de inversores")
    
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # 5. ABA POTÊNCIA
    # ============================================================================
    
    add_h1(doc, "⚡ 5. Aba Potência")
    
    add_h2(doc, "Configuração de Canais PWM")
    add_paragraph(doc, "Esta é a aba mais importante para configurar o comportamento do diverter.")
    
    add_h3(doc, "Configuração Individual por Canal")
    add_paragraph(doc, "Versão PRO: 4 canais independentes com as seguintes configurações:")
    
    add_paragraph(doc, "1️⃣ Ativação do Canal:")
    add_bullet_list(doc, [
        "☑️ Marque para ativar",
        "☐ Desmarque para desativar permanentemente"
    ])
    
    add_paragraph(doc, "2️⃣ Nome do Canal:")
    add_bullet_list(doc, [
        "Personalize o nome (max 32 caracteres)",
        "Aparece nos gráficos e MQTT"
    ])
    
    add_paragraph(doc, "3️⃣ GPIO Associado:")
    add_code_block(doc, "Canal 1: GPIO 25\nCanal 2: GPIO 26\nCanal 3: GPIO 33\nCanal 4: GPIO 5")
    
    p = P(stylename="WarningBox")
    p.addText("⚠️ IMPORTANTE: Certifique-se de ligar as resistências aos GPIOs corretos!")
    doc.text.addElement(p)
    
    add_paragraph(doc, "4️⃣ Modo do Canal:")
    add_bullet_list(doc, [
        "🔴 Desligado - Canal permanentemente OFF",
        "⚡ Automático - Segue lógica de excedente solar (RECOMENDADO)",
        "🔧 Manual - Define PWM fixo (0-100%)",
        "🚀 Boost - PWM máximo (100%)"
    ])
    
    add_paragraph(doc, "5️⃣ PWM Manual (%):")
    add_bullet_list(doc, [
        "Só ativo em Modo Manual",
        "Define percentagem fixa de potência",
        "Exemplos: 25%=625W, 50%=1250W, 100%=2500W (resistência 2.5kW)"
    ])
    
    add_paragraph(doc, "6️⃣ Potência Máxima (W):")
    add_bullet_list(doc, [
        "Potência nominal da resistência ligada ao canal",
        "Usado para cálculos de energia",
        "Exemplos: 2500W, 3000W, 1500W"
    ])
    
    add_paragraph(doc, "7️⃣ Sensor de Temperatura:")
    add_bullet_list(doc, [
        "Associe um sensor DS18B20 ao canal",
        "Permite controlo por temperatura",
        "Configure limites na aba Temperatura"
    ])
    
    add_h3(doc, "8️⃣ Agendamentos")
    add_paragraph(doc, "Cada canal suporta até 4 agendamentos independentes:")
    
    add_paragraph(doc, "Campos de Agendamento:")
    add_code_block(doc, "☑️ Ativar Agendamento\nInício: [22:00]\nFim: [07:00]\nDias: ☑️Seg ☑️Ter ☑️Qua ☑️Qui ☑️Sex ☐Sáb ☐Dom\nModo: [Boost ▼]")
    
    add_paragraph(doc, "Modos de Agendamento:")
    add_bullet_list(doc, [
        "Auto - Segue excedente solar",
        "Manual - Usa PWM fixo definido",
        "Boost - PWM 100% (aquecimento forçado)",
        "Off - Desliga canal"
    ])
    
    add_paragraph(doc, "Exemplo Prático - Tarifa Bi-horária:")
    add_code_block(doc, "Agendamento #1: Vazio Noturno\n- Início: 22:00\n- Fim: 08:00\n- Dias: Todos\n- Modo: Boost (aproveitar tarifa baixa)")
    
    add_h3(doc, "9️⃣ Desfasamento PWM")
    add_paragraph(doc, "Só relevante com múltiplos canais. Evita picos de corrente simultâneos.")
    
    add_paragraph(doc, "Valores recomendados:")
    add_code_block(doc, "Canal 1: 0 (referência)\nCanal 2: 64 (90° desfasado)\nCanal 3: 128 (180° desfasado)\nCanal 4: 192 (270° desfasado)")
    
    add_h3(doc, "Parâmetros Globais de Controlo")
    
    add_paragraph(doc, "Setpoint de Importação:")
    add_bullet_list(doc, [
        "Potência desejada de importação/exportação da rede",
        "Valores positivos: Permite importar até X watts",
        "Zero: Balanço perfeito",
        "Valores negativos: Tenta exportar -X watts",
        "Recomendado: 50W"
    ])
    
    add_paragraph(doc, "Limiar de Excesso:")
    add_bullet_list(doc, [
        "Excedente mínimo para ligar PWM",
        "Evita oscilações com valores baixos",
        "Recomendado: 50-100W"
    ])
    
    add_paragraph(doc, "Ganhos PID (Avançado):")
    add_code_block(doc, "Kp (Proporcional): 0.15\nKi (Integral): 0.0005\nKd (Derivativo): 0.0")
    
    p = P(stylename="WarningBox")
    p.addText("⚠️ APENAS PARA UTILIZADORES AVANÇADOS! Os valores padrão funcionam bem para 95% dos casos.")
    doc.text.addElement(p)
    
    add_paragraph(doc, "Outros Parâmetros:")
    add_bullet_list(doc, [
        "Deadband: 20W (zona morta)",
        "Ajuste Mínimo: 1% (variação mínima)",
        "Ajuste Máximo: 5% (variação máxima)",
        "Frequência PWM: 1Hz (recomendado 1-5Hz)",
        "Máx. Importação: 3000W (limite em modo BOOST)"
    ])
    
    add_image_placeholder(doc, "03_potencia.png", "Aba Potência - Configuração de canais PWM")
    
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # 6. ABA TEMPERATURA
    # ============================================================================
    
    add_h1(doc, "🌡️ 6. Aba Temperatura")
    
    add_h2(doc, "Sensores de Temperatura DS18B20")
    
    add_h3(doc, "Procurar Sensores")
    add_paragraph(doc, "Botão: 'Procurar Sensores'")
    add_bullet_list(doc, [
        "Clique para iniciar scan do barramento OneWire",
        "Todos os sensores DS18B20 conectados são detectados",
        "Cada sensor mostra: Endereço único (ID), Temperatura atual, Estado (OK/Erro)"
    ])
    
    add_h3(doc, "Atribuição de Sensores")
    
    add_paragraph(doc, "Sensor Água/Termoacumulador:")
    add_bullet_list(doc, [
        "Principal sensor do sistema",
        "Mede temperatura da água no depósito",
        "Usado para bandas de temperatura",
        "Essencial para segurança térmica"
    ])
    
    add_paragraph(doc, "Sensor TRIAC:")
    add_bullet_list(doc, [
        "Mede temperatura do dissipador/TRIAC",
        "Proteção contra sobreaquecimento",
        "Desliga se ultrapassar limite"
    ])
    
    add_paragraph(doc, "Sensor Ambiente:")
    add_bullet_list(doc, [
        "Temperatura ambiente (opcional)",
        "Apenas informativo"
    ])
    
    add_paragraph(doc, "Sensores Extra 1-5:")
    add_bullet_list(doc, [
        "Até 5 sensores adicionais",
        "Nome personalizável",
        "Exemplos: Retorno solar térmico, Piscina, Garagem"
    ])
    
    add_h3(doc, "Controlo por Banda de Temperatura")
    
    add_paragraph(doc, "Banda em Modo AUTO:")
    add_code_block(doc, "☑️ Activar banda de temperatura (AUTO)\nTemp. Mín. (°C): [40]\nTemp. Máx. (°C): [65]")
    
    add_paragraph(doc, "Como funciona:")
    add_bullet_list(doc, [
        "Abaixo do mínimo: Força PWM LIGADO",
        "Entre mín-máx: Controlo normal",
        "Acima do máximo: Força PWM DESLIGADO"
    ])
    
    add_paragraph(doc, "Exemplo prático:")
    add_bullet_list(doc, [
        "Água a 35°C: PWM força ligado (aquece mesmo sem sol)",
        "Água a 50°C: PWM automático normal",
        "Água a 68°C: PWM desliga (proteção)"
    ])
    
    add_h3(doc, "Temperatura Mínima de Segurança")
    add_code_block(doc, "☑️ Activar segurança de temperatura mínima\nTemperatura mínima (°C): [45]\nHisterese (°C): [3]\nPWM (%): [100]")
    
    add_paragraph(doc, "Proteção contra arrefecimento:")
    add_bullet_list(doc, [
        "Se temperatura < mínimo: Liga PWM ao valor definido",
        "Mantém até temperatura > (mínimo + histerese)",
        "Garante água quente sempre disponível",
        "Exemplo: Mínimo 45°C, histerese 3°C → Liga PWM até 48°C"
    ])
    
    add_h3(doc, "Protecção Térmica")
    add_code_block(doc, "Temp. Máx. Triac (°C): [65]")
    
    add_paragraph(doc, "Proteção de hardware:")
    add_bullet_list(doc, [
        "Monitora sensor TRIAC",
        "Se temperatura > limite: DESLIGA tudo",
        "Espera arrefecer 5°C antes de religar"
    ])
    
    p = P(stylename="WarningBox")
    p.addText("⚠️ IMPORTANTE: Evita danos no hardware! Configure corretamente conforme dissipação térmica.")
    doc.text.addElement(p)
    
    add_paragraph(doc, "Recomendações:")
    add_bullet_list(doc, [
        "TRIAC com dissipador: 65-75°C",
        "TRIAC sem dissipador: 55-65°C",
        "Com ventilação forçada: 75-85°C"
    ])
    
    add_h3(doc, "Detecção de Termostato Saturado")
    add_paragraph(doc, "ℹ️ Apenas para gráficos - não controla PWM")
    
    add_code_block(doc, "☑️ Activar detecção de termostato saturado\nPWM mínimo: 50%\nLimiar exportação: 200W\nSOC máximo bateria: 98%")
    
    add_paragraph(doc, "Problema que resolve:")
    add_bullet_list(doc, [
        "Termoacumulador cheio → Termostato desliga resistência",
        "PWM ligado mas não consome energia",
        "Leituras mostram excedente que não existe",
        "Solução: Suspende registo nos gráficos para evitar dados errados"
    ])
    
    add_image_placeholder(doc, "04_temperatura.png", "Aba Temperatura - Sensores e proteções")
    
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # 7. ABA MQTT
    # ============================================================================
    
    add_h1(doc, "📡 7. Aba MQTT")
    
    add_h2(doc, "Configuração MQTT")
    add_paragraph(doc, "Permite integração com Home Assistant, Node-RED e outros sistemas.")
    
    add_h3(doc, "Configuração Básica")
    add_code_block(doc, "IP do Broker: [192.168.1.238]\nPorta: [1883]\nUtilizador: [mqtt]\nPalavra-passe: [********]\n☑️ Ativar MQTT")
    
    add_paragraph(doc, "Campos:")
    add_bullet_list(doc, [
        "IP do Broker: Endereço do servidor MQTT (Mosquitto, HA MQTT broker)",
        "Porta: Geralmente 1883 (não encriptado)",
        "Utilizador/Senha: Credenciais MQTT (opcional se broker não exigir)",
        "Ativar MQTT: Marque para ativar comunicação"
    ])
    
    add_h3(doc, "Tópicos MQTT Automáticos")
    add_paragraph(doc, "Base: solardiverter/<device_id>/")
    
    add_paragraph(doc, "Publicados pelo SolarDiverter:")
    add_code_block(doc, "solardiverter/c44558b7b3f8/status      # JSON com estado completo\nsolardiverter/c44558b7b3f8/energy      # Dados de energia\nsolardiverter/c44558b7b3f8/power       # Potências em tempo real\nsolardiverter/c44558b7b3f8/temperature # Temperaturas\nsolardiverter/c44558b7b3f8/channel1    # Estado canal 1\nsolardiverter/c44558b7b3f8/channel2    # Estado canal 2")
    
    add_paragraph(doc, "Subscritos (comandos):")
    add_code_block(doc, "solardiverter/c44558b7b3f8/cmd/mode    # Mudar modo: off/auto/manual/boost\nsolardiverter/c44558b7b3f8/cmd/duty    # Definir PWM manual\nsolardiverter/c44558b7b3f8/cmd/channel1# Comandos canal específico")
    
    add_h3(doc, "Home Assistant Auto-Discovery")
    add_paragraph(doc, "AUTOMÁTICO! O SolarDiverter publica configurações de descoberta.")
    
    add_paragraph(doc, "Entidades criadas automaticamente:")
    add_bullet_list(doc, [
        "Sensores de potência (PV, Grid, Diverter)",
        "Sensores de temperatura",
        "Interruptores de canais",
        "Sensores de energia",
        "Controlo de modo"
    ])
    
    add_paragraph(doc, "Após ativar MQTT:")
    add_bullet_list(doc, [
        "1. Aceda ao Home Assistant",
        "2. Vá a Configuração → Dispositivos",
        "3. Procure 'SolarDiverter'",
        "4. Todas as entidades aparecem automaticamente!"
    ])
    
    add_image_placeholder(doc, "05_mqtt.png", "Aba MQTT - Configuração do broker")
    
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # 8. ABA REDE
    # ============================================================================
    
    add_h1(doc, "🌐 8. Aba Rede")
    
    add_h2(doc, "Configuração WiFi")
    
    add_h3(doc, "Redes Disponíveis")
    add_paragraph(doc, "Scan Automático:")
    add_bullet_list(doc, [
        "Clique no dropdown 'Redes Disponíveis'",
        "Sistema faz scan de redes WiFi",
        "Mostra lista com sinal (RSSI)"
    ])
    
    add_paragraph(doc, "Seleção Manual:")
    add_code_block(doc, "SSID: [asus_2]\nPalavra-passe: [********]")
    
    add_paragraph(doc, "Dicas:")
    add_bullet_list(doc, [
        "Use redes 2.4GHz (ESP32 não suporta 5GHz)",
        "Evite redes com caracteres especiais no SSID",
        "Senha até 63 caracteres"
    ])
    
    add_h3(doc, "Rede de Backup (Opcional)")
    add_paragraph(doc, "Redundância WiFi:")
    add_code_block(doc, "SSID de Backup: [vodafone_backup]\nPalavra-passe de Backup: [********]")
    
    add_paragraph(doc, "Como funciona:")
    add_bullet_list(doc, [
        "1. Tenta conectar à rede principal",
        "2. Se falhar após 30s, tenta rede backup",
        "3. Alterna entre redes se uma cair"
    ])
    
    add_h3(doc, "Definições IP")
    
    add_paragraph(doc, "DHCP (Recomendado):")
    add_code_block(doc, "☑️ Usar DHCP")
    add_bullet_list(doc, [
        "IP automático atribuído pelo router",
        "Mais fácil e recomendado"
    ])
    
    add_paragraph(doc, "IP Estático (Avançado):")
    add_code_block(doc, "☐ Usar DHCP\nIP Estático: [192.168.1.100]\nGateway: [192.168.1.1]\nMáscara: [255.255.255.0]\nDNS Primário: [8.8.8.8]\nDNS Secundário: [8.8.4.4]")
    
    add_paragraph(doc, "Quando usar IP estático:")
    add_bullet_list(doc, [
        "Acesso remoto via port forwarding",
        "Integração com sistemas que exigem IP fixo",
        "Rede sem servidor DHCP"
    ])
    
    p = P(stylename="WarningBox")
    p.addText("⚠️ Atenção: Dispositivo reinicia após salvar. Perde conexão temporariamente. Encontre novo IP no router se mudou de rede.")
    doc.text.addElement(p)
    
    add_image_placeholder(doc, "06_rede.png", "Aba Rede - Configuração WiFi")
    
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # 9. ABA SISTEMA
    # ============================================================================
    
    add_h1(doc, "⚙️ 9. Aba Sistema")
    
    add_h2(doc, "🌐 Data e Hora")
    
    add_h3(doc, "Idioma da Interface")
    add_paragraph(doc, "6 idiomas disponíveis:")
    add_bullet_list(doc, [
        "🇵🇹 Português",
        "🇬🇧 English",
        "🇩🇪 Deutsch",
        "🇪🇸 Español",
        "🇫🇷 Français",
        "🇮🇹 Italiano"
    ])
    add_paragraph(doc, "Tradução completa da interface. Aplica imediatamente.")
    
    add_h3(doc, "Servidor NTP")
    add_code_block(doc, "Servidor NTP: [pool.ntp.org]")
    add_paragraph(doc, "Sincronização automática de hora. Alternativas: time.google.com, time.cloudflare.com")
    
    add_h3(doc, "Fuso Horário")
    add_code_block(doc, "Região: [Europe]\nCidade: [Lisbon]\n☑️ Ativar Horário de Verão\nString TZ: [WET0WEST,M3.5.0/1,M10.5.0]")
    
    add_paragraph(doc, "Exemplos de Strings TZ:")
    add_bullet_list(doc, [
        "Portugal: WET0WEST,M3.5.0/1,M10.5.0",
        "Espanha: CET-1CEST,M3.5.0,M10.5.0/3",
        "Brasil (Brasília): <-03>3",
        "Reino Unido: GMT0BST,M3.5.0/1,M10.5.0"
    ])
    
    add_h2(doc, "🔒 Autenticação")
    add_code_block(doc, "☑️ Activar Autenticação Web\nUtilizador: [admin]\nPalavra-passe: [********]")
    
    add_paragraph(doc, "Proteção da interface:")
    add_bullet_list(doc, [
        "Exige login para aceder à interface",
        "Protege contra acessos não autorizados",
        "RECOMENDADO se expor à internet"
    ])
    
    add_h2(doc, "🔑 Ativação PRO")
    
    add_paragraph(doc, "Estado da Licença:")
    
    add_paragraph(doc, "Antes da ativação:")
    add_code_block(doc, "🔒 VERSÃO LITE\nChip ID: c44558b7b3f8\n📧 Envie o Chip ID para alternativa.iot@gmail.com")
    
    add_paragraph(doc, "Após ativação:")
    add_code_block(doc, "✅ PRO ATIVADO\nChip ID: c44558b7b3f8\nTodas as funcionalidades desbloqueadas")
    
    add_h3(doc, "Como Ativar")
    add_paragraph(doc, "Passos:")
    add_bullet_list(doc, [
        "1. Copiar Chip ID (clique 📋 Copiar)",
        "2. Enviar email para: alternativa.iot@gmail.com",
        "3. Assunto: 'Ativação SolarDiverter PRO'",
        "4. Corpo: 'Chip ID: c44558b7b3f8'",
        "5. Receberá chave de ativação por email",
        "6. Cole chave no campo e clique 'Ativar PRO'",
        "7. Dispositivo valida e ativa",
        "8. Mensagem: ✅ 'PRO ativado com sucesso!'"
    ])
    
    add_h3(doc, "Funcionalidades Desbloqueadas")
    add_bullet_list(doc, [
        "✅ 4 Canais PWM (em vez de 1)",
        "✅ Agendamentos Múltiplos (4 por canal)",
        "✅ Leitores PV Adicionais (até 2)",
        "✅ Modbus Scanner",
        "✅ Controlo Individual por canal",
        "✅ Modo Boost por canal",
        "✅ Desfasamento PWM"
    ])
    
    add_h2(doc, "💾 Backup e Restauro")
    
    add_h3(doc, "Exportar Configuração")
    add_paragraph(doc, "Botão: '⬇️ Exportar Configuração'")
    add_bullet_list(doc, [
        "Download de ficheiro config.json",
        "Contém TODAS as configurações (WiFi, MQTT, canais, agendamentos, etc.)",
        "Quando exportar: Antes de atualizar firmware, backup regular (mensal)"
    ])
    
    add_h3(doc, "Importar Configuração")
    add_paragraph(doc, "Botão: '⬆️ Importar Configuração'")
    add_bullet_list(doc, [
        "Carrega ficheiro config.json",
        "Restaura todas as configurações",
        "⚠️ SOBRESCREVE configuração atual!"
    ])
    
    add_h2(doc, "🚀 Atualizações OTA")
    
    add_paragraph(doc, "Over-The-Air Updates - Atualizações remotas via WiFi")
    
    add_h3(doc, "📋 Ordem de Atualização")
    
    p = P(stylename="WarningBox")
    p.addText("⚠️ IMPORTANTE - Siga esta ordem:")
    doc.text.addElement(p)
    
    add_code_block(doc, "1️⃣ Primeiro: Atualize o Firmware (.bin do firmware)\n2️⃣ Depois: Atualize a Interface Web (.bin do SPIFFS)")
    
    add_paragraph(doc, "Porquê esta ordem?")
    add_bullet_list(doc, [
        "Firmware pode ter mudanças na estrutura SPIFFS",
        "SPIFFS novo pode não funcionar com firmware antigo",
        "Evita incompatibilidades"
    ])
    
    add_h3(doc, "💾 Atualizar Firmware")
    add_paragraph(doc, "Passos:")
    add_bullet_list(doc, [
        "1. Download firmware_pro.bin da release",
        "2. Clique '📁 Escolher firmware.bin'",
        "3. Selecione ficheiro",
        "4. Clique '⬆️ Enviar Firmware'",
        "5. Aguarde barra de progresso (30-60 seg)",
        "6. Dispositivo reinicia automaticamente",
        "7. Espere ~30 segundos",
        "8. Aceda novamente à interface"
    ])
    
    add_paragraph(doc, "Tamanho típico: 1.2-1.5 MB")
    
    add_h3(doc, "🌐 Atualizar Interface Web (SPIFFS)")
    add_paragraph(doc, "Passos:")
    add_bullet_list(doc, [
        "1. Download spiffs.bin da release",
        "2. Clique '📁 Escolher spiffs.bin'",
        "3. Selecione ficheiro",
        "4. Clique '⬆️ Enviar SPIFFS'",
        "5. Aguarde barra de progresso (40-90 seg)",
        "6. Dispositivo reinicia",
        "7. Force refresh no browser (Ctrl+F5)",
        "8. Interface atualizada!"
    ])
    
    add_paragraph(doc, "Tamanho típico: 896 KB")
    
    add_h3(doc, "ℹ️ Informações Importantes")
    
    p = P(stylename="SuccessBox")
    p.addText("✅ Antes de atualizar: Certifique-se de estar na mesma rede WiFi. Exporte configuração (backup). Feche outras abas do SolarDiverter.")
    doc.text.addElement(p)
    
    p = P(stylename="WarningBox")
    p.addText("⚠️ Durante atualização: NÃO desligue o dispositivo! NÃO feche o browser! Aguarde conclusão completa (30-60 segundos).")
    doc.text.addElement(p)
    
    p = P(stylename="SuccessBox")
    p.addText("✅ Após atualização: Dispositivo reinicia automaticamente. Aguarde ~30 segundos. Recarregue página (F5 ou Ctrl+F5). Verifique versão na aba 'Sobre'.")
    doc.text.addElement(p)
    
    add_h2(doc, "Zona de Perigo")
    
    p = P(stylename="WarningBox")
    p.addText("⚠️ Ações irreversíveis!")
    doc.text.addElement(p)
    
    add_h3(doc, "Reiniciar Dispositivo")
    add_bullet_list(doc, [
        "Reinicia ESP32",
        "Não perde configurações",
        "Útil se travar"
    ])
    
    add_h3(doc, "Repor Definições de Fábrica")
    p = P(stylename="WarningBox")
    p.addText("⚠️ ATENÇÃO: Apaga TODAS as configurações! Volta ao estado inicial. Perde WiFi, MQTT, agendamentos, tudo! EXPORTE configuração antes!")
    doc.text.addElement(p)
    
    add_paragraph(doc, "Quando usar:")
    add_bullet_list(doc, [
        "Problemas graves de configuração",
        "Venda/transferência do dispositivo",
        "Recomeçar do zero"
    ])
    
    add_image_placeholder(doc, "07_sistema_ota.png", "Aba Sistema - Atualizações OTA")
    
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # 10. ABA LOGS
    # ============================================================================
    
    add_h1(doc, "📜 10. Aba Logs")
    
    add_h2(doc, "Registos do Sistema")
    add_paragraph(doc, "Console em tempo real do SolarDiverter.")
    
    add_h3(doc, "Tipos de Mensagens")
    add_paragraph(doc, "Formato:")
    add_code_block(doc, "[timestamp][nível][módulo] mensagem")
    
    add_paragraph(doc, "Níveis:")
    add_bullet_list(doc, [
        "[I] - Info: Informação normal",
        "[W] - Warning: Aviso (não crítico)",
        "[E] - Error: Erro (requer atenção)",
        "[D] - Debug: Debug (muito verboso)"
    ])
    
    add_paragraph(doc, "Exemplos:")
    add_code_block(doc, "[1510][W][TEMP] WARNING: No temperature sensors found on OneWire bus!\n[16:23:58][E][WIFI] Async WiFi scan failed with error: -2\n[12:34:56][I][MQTT] Connected to MQTT broker\n[09:15:22][I][PWM] Channel 1: Duty set to 45% (115/255)")
    
    add_h3(doc, "Módulos Comuns")
    add_bullet_list(doc, [
        "[WIFI] - Conexão WiFi",
        "[MQTT] - Comunicação MQTT",
        "[HTTP] - Servidor web",
        "[PWM] - Controlo PWM",
        "[TEMP] - Sensores temperatura",
        "[ENERGY] - Leituras energia",
        "[SCHEDULE] - Agendamentos",
        "[PID] - Controlo PID",
        "[NVS] - Armazenamento configuração"
    ])
    
    add_h3(doc, "Mensagens Comuns OK")
    add_code_block(doc, "[I][WIFI] Connected to asus_2, IP: 192.168.1.86\n[I][MQTT] Connected to broker at 192.168.1.238\n[I][ENERGY] PV: 4500W, Grid: -200W, Diverter: 1250W\n[I][PWM] Auto mode: Adjusting duty to 52%")
    
    add_h3(doc, "Avisos Normais")
    add_code_block(doc, "[W][TEMP] No temperature sensors found\n→ Normal se não tiver sensores DS18B20\n\n[W][MQTT] Disconnected from broker\n→ Pode ser falha temporária, reconecta automaticamente")
    
    add_h3(doc, "Erros que Exigem Atenção")
    add_code_block(doc, "[E][WIFI] Connection failed after 30s\n→ Verifique senha WiFi, sinal fraco\n\n[E][HTTP] Failed to fetch data from inverter\n→ Verifique IP do inversor, conexão rede\n\n[E][TEMP] Sensor error: CRC mismatch\n→ Cabo do sensor com mau contacto")
    
    add_image_placeholder(doc, "08_logs.png", "Aba Logs - Registos do sistema")
    
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # 11. ABA SOBRE
    # ============================================================================
    
    add_h1(doc, "ℹ️ 11. Aba Sobre")
    
    add_h2(doc, "Informação do Projeto")
    
    add_h3(doc, "☀️ SolarDiverter")
    add_paragraph(doc, "Controlador inteligente de desvio de energia solar para cargas resistivas.")
    
    add_h3(doc, "🧪 Versão Beta")
    add_paragraph(doc, "Esta é uma versão de testes (BETA): Podem existir bugs, comportamentos inesperados, funcionalidades incompletas. Recomenda-se monitorização regular.")
    
    add_h3(doc, "📖 O que é?")
    add_paragraph(doc, "O SolarDiverter aproveita o excedente de produção solar, redirecionando-o para aquecer água através de resistências de forma inteligente e automática.")
    
    add_paragraph(doc, "Funcionamento:")
    add_bullet_list(doc, [
        "Controlo PWM 0-100% em tempo real",
        "Ajusta automaticamente baseado no excedente",
        "Mantém balanço próximo do setpoint",
        "Maximiza autoconsumo solar"
    ])
    
    add_h3(doc, "ℹ️ Informação")
    add_paragraph(doc, "Detalhes da versão:")
    add_code_block(doc, "Versão: V1.3.0-pro\nBuild: May 2 2026 10:13:51\nAutor: Sérgio da Silva\nProjeto: AlternativaIOT\nLicença: Uso pessoal, não comercial\nDevice ID: c44558b7b3f8")
    
    add_h3(doc, "💙 Apoiar o Projeto")
    add_paragraph(doc, "Se este projeto foi útil, considera apoiar o desenvolvimento:")
    add_paragraph(doc, "☕ PayPal: paypal.me/sergiopdasilva")
    
    add_paragraph(doc, "O teu apoio ajuda a:")
    add_bullet_list(doc, [
        "Manter o projeto ativo",
        "Adicionar novas funcionalidades",
        "Suportar mais dispositivos",
        "Melhorar documentação"
    ])
    
    add_h3(doc, "⚠️ Termos de Utilização")
    add_paragraph(doc, "Este projeto é disponibilizado exclusivamente para uso pessoal e privado.")
    
    add_paragraph(doc, "Proibido:")
    add_bullet_list(doc, [
        "❌ Utilização comercial",
        "❌ Reprodução para venda",
        "❌ Redistribuição comercial",
        "❌ Modificação para produtos comerciais",
        "❌ Integração em serviços pagos",
        "❌ Qualquer forma de exploração económica"
    ])
    
    add_paragraph(doc, "Permitido:")
    add_bullet_list(doc, [
        "✅ Uso pessoal/privado",
        "✅ Modificações pessoais",
        "✅ Partilha de experiências (não comercial)"
    ])
    
    add_h3(doc, "Copyright")
    add_paragraph(doc, "© 2026 AlternativaIOT - Sérgio da Silva")
    add_paragraph(doc, "Todos os direitos reservados")
    
    add_image_placeholder(doc, "09_sobre.png", "Aba Sobre - Informações do projeto")
    
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # 12. RESOLUÇÃO DE PROBLEMAS
    # ============================================================================
    
    add_h1(doc, "🔧 12. Resolução de Problemas")
    
    add_h2(doc, "Problemas WiFi")
    
    add_h3(doc, "Não conecta à rede WiFi")
    add_paragraph(doc, "Sintomas: LED WiFi piscando constantemente")
    add_paragraph(doc, "Soluções:")
    add_bullet_list(doc, [
        "1. Verifique senha WiFi (sensível a maiúsculas)",
        "2. Certifique-se que usa rede 2.4GHz (não 5GHz)",
        "3. Aproxime dispositivo do router",
        "4. Evite caracteres especiais no SSID/senha",
        "5. Tente modo AP: Reset e configure novamente"
    ])
    
    add_h3(doc, "WiFi desconecta frequentemente")
    add_paragraph(doc, "Sintomas: Perde conexão regularmente")
    add_paragraph(doc, "Soluções:")
    add_bullet_list(doc, [
        "1. Melhore sinal WiFi (extensor, aproximar router)",
        "2. Configure rede backup",
        "3. Atualize firmware do router",
        "4. Mude canal WiFi no router (menos congestionado)",
        "5. Reduza número de dispositivos na rede"
    ])
    
    add_h2(doc, "Problemas MQTT")
    
    add_h3(doc, "MQTT não conecta")
    add_paragraph(doc, "Sintomas: Mostra 'Desligado' na aba Estado")
    add_paragraph(doc, "Soluções:")
    add_bullet_list(doc, [
        "1. Verifique IP do broker (ping 192.168.1.X)",
        "2. Confirme porta (geralmente 1883)",
        "3. Teste utilizador/senha",
        "4. Verifique se broker está ativo",
        "5. Logs devem mostrar erro específico"
    ])
    
    add_h2(doc, "Problemas PWM")
    
    add_h3(doc, "PWM não liga")
    add_paragraph(doc, "Sintomas: Duty 0% mesmo com excedente")
    add_paragraph(doc, "Soluções:")
    add_bullet_list(doc, [
        "1. Verifique Modo de Controlo (deve ser Auto)",
        "2. Confirme canal está ativado (aba Potência)",
        "3. Excedente > Limiar de Excesso (ex: 50W)?",
        "4. Temperatura água não está no máximo da banda?",
        "5. Proteção térmica TRIAC não ativou?",
        "6. Verifique agendamentos - pode estar forçado OFF"
    ])
    
    add_h3(doc, "PWM oscila muito")
    add_paragraph(doc, "Sintomas: Valor sobe/desce constantemente")
    add_paragraph(doc, "Soluções:")
    add_bullet_list(doc, [
        "1. Reduza Kp (ex: 0.10 em vez de 0.15)",
        "2. Aumente Ki ligeiramente (ex: 0.001)",
        "3. Aumente Deadband (ex: 30W em vez de 20W)",
        "4. Aumente Limiar de Excesso (ex: 100W)",
        "5. Verifique se medidor tem leituras estáveis"
    ])
    
    add_h2(doc, "Problemas OTA")
    
    add_h3(doc, "Upload OTA falha")
    add_paragraph(doc, "Sintomas: Erro durante upload")
    add_paragraph(doc, "Soluções:")
    add_bullet_list(doc, [
        "1. Certifique-se na mesma rede WiFi",
        "2. Feche outras abas do SolarDiverter",
        "3. Use browser moderno (Chrome, Edge)",
        "4. Ficheiro correto (.bin)?",
        "5. Tamanho ficheiro < limite partição (1.5MB firmware)",
        "6. Tente novamente - pode ser timeout temporário"
    ])
    
    add_h3(doc, "Interface desatualizada após OTA")
    add_paragraph(doc, "Sintomas: Interface antiga mesmo após upload SPIFFS")
    add_paragraph(doc, "Soluções:")
    add_bullet_list(doc, [
        "1. Force refresh: Ctrl+F5 (Windows) / Cmd+Shift+R (Mac)",
        "2. Limpe cache do browser",
        "3. Abra em janela anónima/privada",
        "4. Tente browser diferente",
        "5. Verifique versão na aba 'Sobre'"
    ])
    
    add_h2(doc, "Contactar Suporte")
    
    add_paragraph(doc, "Antes de contactar:")
    add_bullet_list(doc, [
        "✅ Exportar configuração (backup)",
        "✅ Anotar versão firmware (aba Sobre)",
        "✅ Copiar logs relevantes (aba Logs)",
        "✅ Descrever problema detalhadamente",
        "✅ Mencionar tentativas de resolução"
    ])
    
    add_paragraph(doc, "Email: alternativa.iot@gmail.com")
    
    add_paragraph(doc, "Incluir:")
    add_bullet_list(doc, [
        "Device ID",
        "Versão firmware",
        "Descrição problema",
        "Logs (se aplicável)",
        "Configuração inversor/medidor"
    ])
    
    add_separator(doc)
    add_paragraph(doc, "")
    
    # ============================================================================
    # NOTAS FINAIS
    # ============================================================================
    
    add_h1(doc, "📝 Notas Finais")
    
    add_h2(doc, "Boas Práticas")
    add_bullet_list(doc, [
        "✅ Faça backups regulares da configuração",
        "✅ Monitorize logs ocasionalmente",
        "✅ Atualize firmware quando disponível",
        "✅ Use modo Auto para melhor eficiência",
        "✅ Configure temperatura para segurança",
        "✅ Exporte configuração antes de mudanças grandes"
    ])
    
    add_h2(doc, "Segurança")
    add_bullet_list(doc, [
        "⚠️ Não exponha diretamente à internet sem VPN",
        "⚠️ Use autenticação se acessível externamente",
        "⚠️ Proteja credenciais WiFi/MQTT",
        "⚠️ Verifique proteções térmicas regularmente",
        "⚠️ Não ultrapasse limites elétricos do hardware"
    ])
    
    add_h2(doc, "Manutenção")
    add_paragraph(doc, "Mensal:")
    add_bullet_list(doc, [
        "Verifique funcionamento sensores",
        "Confirme agendamentos ativos",
        "Análise gráficos de energia"
    ])
    
    add_paragraph(doc, "Trimestral:")
    add_bullet_list(doc, [
        "Limpeza física do dispositivo",
        "Verificação dissipadores",
        "Backup configuração",
        "Atualização firmware (se disponível)"
    ])
    
    add_paragraph(doc, "Anual:")
    add_bullet_list(doc, [
        "Revisão completa instalação elétrica",
        "Verificação apertos terminais",
        "Teste proteções segurança",
        "Análise eficiência anual"
    ])
    
    add_separator(doc)
    add_paragraph(doc, "")
    
    # Rodapé
    add_paragraph(doc, "")
    add_paragraph(doc, "Versão do Manual: 1.0")
    add_paragraph(doc, "Data: 02/05/2026")
    add_paragraph(doc, "Autor: Sérgio da Silva / AlternativaIOT")
    add_paragraph(doc, "")
    add_separator(doc)
    add_paragraph(doc, "")
    add_paragraph(doc, "© 2026 AlternativaIOT - Todos os direitos reservados")
    
    # Salvar documento
    output_path = "D:\\1002copiacopia2002ok\\docs\\Manual_SolarDiverter_PRO_v1.3.0.odt"
    doc.save(output_path)
    
    return output_path

if __name__ == "__main__":
    try:
        print("🚀 Criando Manual Completo do SolarDiverter PRO em formato .odt...")
        print("📄 Gerando documento com formatação completa...")
        
        output_file = create_manual()
        
        print(f"\n✅ MANUAL CRIADO COM SUCESSO!")
        print(f"📁 Localização: {output_file}")
        print(f"\n📋 Conteúdo do Manual:")
        print("   • 12 Capítulos completos")
        print("   • 850+ linhas de documentação")
        print("   • Formatação profissional com estilos")
        print("   • Placeholders para 10 imagens")
        print("   • Exemplos práticos e troubleshooting")
        print(f"\n💡 Próximos passos:")
        print("   1. Abra o ficheiro .odt no LibreOffice")
        print("   2. As imagens estão como placeholders [IMAGEM: ...]")
        print("   3. Substitua os placeholders pelas capturas de ecrã")
        print("   4. Para adicionar imagens: Inserir → Imagem")
        print(f"\n📸 Imagens necessárias (capturas da interface):")
        print("   • 01_estado.png - Aba Estado")
        print("   • 02_medidores.png - Aba Medidores")
        print("   • 03_potencia.png - Aba Potência")
        print("   • 04_temperatura.png - Aba Temperatura")
        print("   • 05_mqtt.png - Aba MQTT")
        print("   • 06_rede.png - Aba Rede")
        print("   • 07_sistema_ota.png - Aba Sistema (OTA)")
        print("   • 08_logs.png - Aba Logs")
        print("   • 09_sobre.png - Aba Sobre")
        
    except Exception as e:
        print(f"❌ Erro ao criar manual: {e}")
        import traceback
        traceback.print_exc()
