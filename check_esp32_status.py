import requests

# Verificar configuração do ESP32
esp_ip = "192.168.1.86"

try:
    response = requests.get(f"http://{esp_ip}/status", timeout=5)
    data = response.json()
    
    print("=" * 80)
    print(f"ESP32 DIVERTER - Estado atual ({esp_ip})")
    print("=" * 80)
    
    print(f"\n📊 Fonte de Dados:")
    print(f"  Tipo: {data.get('source_type', 'N/A')}")
    print(f"  IP: {data.get('source_ip', 'N/A')}")
    print(f"  Profile ID: {data.get('profile_id', 'N/A')}")
    
    print(f"\n⚡ Potências:")
    print(f"  PV (solar_power):    {data.get('solar_power', 0):.1f} W")
    print(f"  Grid (grid_power):   {data.get('grid_power', 0):.1f} W")
    print(f"  House (house_power): {data.get('house_power', 0):.1f} W")
    print(f"  Load (load_power):   {data.get('load_power', 0):.1f} W")
    print(f"  Excess:              {data.get('excess_power', 0):.1f} W")
    
    print(f"\n🔌 Fontes PV Secundárias:")
    print(f"  PV1 enabled: {data.get('source_pv1_enabled', False)}")
    print(f"  PV2 enabled: {data.get('source_pv2_enabled', False)}")
    
    if data.get('source_pv1_enabled'):
        pv1 = data.get('source_pv1_status', {})
        print(f"\n  PV1 Status:")
        print(f"    Type: {pv1.get('type', 'N/A')}")
        print(f"    IP: {pv1.get('ip', 'N/A')}")
        print(f"    Power: {pv1.get('power_w', 0):.1f} W")
        print(f"    Error: {pv1.get('error', False)}")
    
    if data.get('source_pv2_enabled'):
        pv2 = data.get('source_pv2_status', {})
        print(f"\n  PV2 Status:")
        print(f"    Type: {pv2.get('type', 'N/A')}")
        print(f"    IP: {pv2.get('ip', 'N/A')}")
        print(f"    Power: {pv2.get('power_w', 0):.1f} W")
        print(f"    Error: {pv2.get('error', False)}")
    
    print(f"\n" + "=" * 80)
    print("DIAGNÓSTICO:")
    print("=" * 80)
    
    source_type = data.get('source_type', '')
    grid_power = data.get('grid_power', 0)
    solar_power = data.get('solar_power', 0)
    
    if 'shelly' in source_type.lower() and 'gen3' in source_type.lower():
        print(f"\n✅ Shelly EM Gen3 detectado como fonte principal")
        print(f"   Grid Power: {grid_power:.1f} W")
        print(f"   Solar Power: {solar_power:.1f} W")
        
        if solar_power == 0 and grid_power < 0:
            print(f"\n⚠️  PROBLEMA: Grid negativo ({grid_power:.1f} W = exportação) mas PV = 0 W")
            print(f"\n💡 CAUSA:")
            print(f"   O Shelly EM Gen3 só mede grid/rede, não mede PV diretamente.")
            print(f"   Para ver PV no diagrama, precisa de:")
            print(f"   1. Configurar um dos clamps para medir produção PV, OU")
            print(f"   2. Adicionar uma fonte PV secundária (inversor Modbus/HTTP)")
            print(f"\n📋 SOLUÇÕES:")
            print(f"   Opção A: Mover clamp EM1(1) para saída do inversor PV")
            print(f"   Opção B: Adicionar fonte PV1 com IP do inversor solar")

except Exception as e:
    print(f"❌ Erro: {e}")
