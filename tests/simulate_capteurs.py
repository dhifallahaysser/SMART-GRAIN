"""Publie des mesures de test sur silo/capteurs. Usage labo isolé uniquement."""
import argparse, json, time
try:
    import paho.mqtt.client as mqtt
except ImportError:
    raise SystemExit("Dépendance manquante : pip install paho-mqtt")

p = argparse.ArgumentParser()
p.add_argument('--host', default='127.0.0.1')
p.add_argument('--port', type=int, default=1883)
p.add_argument('--count', type=int, default=10)
p.add_argument('--interval', type=float, default=2)
p.add_argument('--temperature', type=float, default=22.5)
p.add_argument('--humidity', type=float, default=48.0)
p.add_argument('--level', type=int, default=40)
a = p.parse_args()
if not (-10 <= a.temperature <= 80 and 0 <= a.humidity <= 100 and 0 <= a.level <= 100):
    p.error('Mesures hors plages de test autorisées')
client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id='silo-simulateur-test')
client.connect(a.host, a.port, 30)
client.loop_start()
try:
    for i in range(a.count):
        msg = {'temperature': a.temperature, 'humidite': a.humidity, 'niveau': a.level,
               'timestamp': int(time.time()), 'source': 'simulateur_test'}
        info = client.publish('silo/capteurs', json.dumps(msg), qos=1)
        info.wait_for_publish(timeout=5)
        print(f'{i+1}/{a.count}: {msg}')
        time.sleep(a.interval)
finally:
    client.loop_stop()
    client.disconnect()
