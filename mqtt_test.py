import paho.mqtt.client as mqtt
import time, sys

msgs = []
def on_connect(client, userdata, flags, rc):
    if rc == 0:
        print("CONNECTED to broker 192.168.1.238")
        client.subscribe([("solardiverter/#", 0), ("homeassistant/#", 0)])
    else:
        print(f"Connection FAILED rc={rc}")
        sys.exit(1)

def on_message(client, userdata, msg):
    payload = msg.payload.decode("utf-8", errors="replace")
    if len(payload) > 200:
        payload = payload[:200] + "..."
    print(f"{msg.topic} => {payload}")
    msgs.append(msg.topic)

client = mqtt.Client()
client.username_pw_set("mqtt", "onofres")
client.on_connect = on_connect
client.on_message = on_message
try:
    client.connect("192.168.1.238", 1883, 60)
except Exception as e:
    print(f"ERROR connecting: {e}")
    sys.exit(1)

client.loop_start()
time.sleep(8)
client.loop_stop()
client.disconnect()

print(f"\n--- SUMMARY: {len(msgs)} messages received ---")
topics = set(msgs)
solar_topics = [t for t in topics if t.startswith("solardiverter/")]
ha_topics = [t for t in topics if t.startswith("homeassistant/")]
print(f"SolarDiverter topics: {len(solar_topics)}")
for t in sorted(solar_topics): print(f"  {t}")
print(f"HomeAssistant discovery topics: {len(ha_topics)}")
for t in sorted(ha_topics): print(f"  {t}")
if not solar_topics and not ha_topics:
    print("NO MESSAGES from SolarDiverter!")
