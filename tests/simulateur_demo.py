"""Simulateur des deux ESP32 pour une démonstration sans matériel.

    python tests/simulateur_demo.py          choix des situations au clavier
    python tests/simulateur_demo.py --auto   enchaîne toutes les situations en boucle

Les mesures sont fictives et sont enregistrées dans la base comme de vraies mesures.
"""
import argparse, json, queue, random, sys, threading, time
try:
    import paho.mqtt.client as mqtt
except ImportError:
    raise SystemExit("Dépendance manquante : pip install paho-mqtt")

# touche : (nom, température, humidité, niveau, fumée) ; None = capteur en panne
SITUATIONS = {
    '1': ('Silo normal', 22, 55, 60, False),
    '2': ('Échauffement des grains', 29, 55, 60, False),
    '3': ('Température critique', 39, 55, 60, False),
    '4': ('Humidité trop élevée', 22, 78, 60, False),
    '5': ('Silo plein', 22, 55, 95, False),
    '6': ('Silo presque vide', 22, 55, 5, False),
    '7': ('Capteur de niveau en panne', 22, 55, None, False),
    '8': ('Fumée ou gaz détecté', 22, 55, 60, True),
}
ORDRE_AUTO = ['1', '2', '3', '1', '4', '1', '5', '6', '7', '1', '8']
AIDE = '\n'.join(f'  {k} = {v[0]}' for k, v in SITUATIONS.items()) + '\n  q = quitter'
VERSION = mqtt.CallbackAPIVersion.VERSION2


def dire(texte):
    print(time.strftime('%H:%M:%S'), texte, flush=True)


class Actionneurs:
    """Même protocole MQTT que esp32_actionneurs.ino."""
    PERMIS = {'trappe': ('ouverte', 'fermee'), 'ventilateur': ('on', 'off'),
              'led': ('vert', 'orange', 'rouge', 'off'), 'buzzer': ('on', 'off')}

    def __init__(self):
        self.etat = dict(trappe='fermee', ventilateur='off', led='vert', buzzer='off')
        self.client = mqtt.Client(VERSION, client_id='simulateur-actionneurs')
        self.client.will_set('silo/actionneurs/status', 'offline', 1, True)
        self.client.on_connect = self.connecte
        self.client.on_message = self.commande

    def connecte(self, client, *_):
        client.subscribe('silo/actionneurs/cmd/#', 1)
        client.publish('silo/actionneurs/status', 'online', 1, True)
        self.publier()

    def publier(self):
        self.client.publish('silo/actionneurs/etat', json.dumps(self.etat), retain=True)

    def commande(self, _client, _u, m):
        nom, valeur = m.topic.split('/')[-1], m.payload.decode(errors='replace')
        if valeur not in self.PERMIS.get(nom, ()):
            return
        if self.etat[nom] != valeur:
            self.etat[nom] = valeur
            dire(f'      >>> {nom.upper()} : {valeur}')
        self.publier()


def capteurs():
    """Même protocole MQTT que esp32_capteurs.ino."""
    c = mqtt.Client(VERSION, client_id='simulateur-capteurs')
    c.will_set('silo/capteurs/status', 'offline', 1, True)

    def connecte(client, *_):
        client.subscribe('silo/lcd')
        client.publish('silo/capteurs/status', 'online', 1, True)

    c.on_connect = connecte
    c.on_message = lambda _c, _u, m: dire('      LCD : ' + m.payload.decode(errors='replace').replace('|', ' / '))
    return c


def deja_en_ligne(host, port):
    """Vrai si un ESP32 réel ou un autre simulateur est déjà connecté : les deux se contrediraient."""
    vus = []
    c = mqtt.Client(VERSION, client_id='simulateur-controle')
    c.on_message = lambda _c, _u, m: vus.append(m.topic) if m.payload == b'online' else None
    c.on_connect = lambda client, *_: client.subscribe('silo/+/status', 1)
    c.connect(host, port, 15)
    c.loop_start()
    time.sleep(1.5)
    c.disconnect()
    c.loop_stop()
    return vus


def lire_clavier(touches):
    for ligne in sys.stdin:
        touches.put(ligne.strip().lower())


def main():
    for flux in (sys.stdout, sys.stderr):
        flux.reconfigure(encoding='utf-8', errors='replace')
    p = argparse.ArgumentParser(description='Simule les deux ESP32 du silo.')
    p.add_argument('--host', default='127.0.0.1')
    p.add_argument('--port', type=int, default=1883)
    p.add_argument('--auto', action='store_true', help='enchaîne les situations en boucle')
    p.add_argument('--intervalle', type=float, default=3, help='secondes entre deux mesures (3 par défaut)')
    p.add_argument('--duree', type=float, default=20, help='secondes par situation avec --auto (20 par défaut)')
    a = p.parse_args()
    if not 0.5 <= a.intervalle <= 20 or a.duree < a.intervalle:
        p.error('intervalle entre 0.5 et 20 s, et durée au moins égale à l\'intervalle')

    try:
        en_ligne = deja_en_ligne(a.host, a.port)
    except OSError:
        raise SystemExit(f'Mosquitto injoignable sur {a.host}:{a.port}. Démarrez Docker Desktop, puis réessayez.')
    if en_ligne:
        raise SystemExit('Un ESP32 ou un autre simulateur est déjà connecté : débranchez-le ou fermez-le d\'abord.')

    act, cap = Actionneurs(), capteurs()
    for c in (act.client, cap):
        c.connect(a.host, a.port, 15)
        c.loop_start()

    touches = queue.Queue()
    threading.Thread(target=lire_clavier, args=(touches,), daemon=True).start()
    print('=== SIMULATEUR DU SILO (mesures fictives) ===')
    print('Tapez un chiffre puis Entrée :\n' + AIDE + '\n', flush=True)

    auto, rang = a.auto, 0
    cle = ORDRE_AUTO[0]
    t, h, n = 22.0, 55.0, 60.0
    dire('--- ' + SITUATIONS[cle][0])
    fin_situation = time.monotonic() + a.duree
    prochaine = time.monotonic() + 1
    try:
        while True:
            try:
                touche = touches.get(timeout=0.1)
            except queue.Empty:
                touche = None
            if touche == 'q':
                break
            if touche in SITUATIONS:
                cle, auto = touche, False      # un choix au clavier arrête l'enchaînement
                dire('--- ' + SITUATIONS[cle][0])
            elif touche:
                print('Touche inconnue.\n' + AIDE, flush=True)
            maintenant = time.monotonic()
            if auto and maintenant >= fin_situation:
                rang = (rang + 1) % len(ORDRE_AUTO)
                cle = ORDRE_AUTO[rang]
                fin_situation = maintenant + a.duree
                dire('--- ' + SITUATIONS[cle][0])
            if maintenant < prochaine:
                continue
            prochaine = maintenant + a.intervalle
            _, ct, ch, cn, fumee = SITUATIONS[cle]
            # Les valeurs rejoignent la cible progressivement, avec un léger bruit de capteur
            t += (ct - t) * 0.5 + random.uniform(-0.2, 0.2)
            h += (ch - h) * 0.5 + random.uniform(-0.5, 0.5)
            if cn is not None:
                n += (cn - n) * 0.6
            niveau = None if cn is None else round(n)
            cap.publish('silo/capteurs', json.dumps({
                'temperature': round(t, 1), 'humidite': round(h, 1), 'niveau': niveau,
                'distance': None if niveau is None else round(200 - 1.8 * niveau, 1),
                'gaz': round((60 if fumee else 12) + random.uniform(-1, 1), 1), 'fumee': fumee}), 1)
            dire(f'T={t:.1f} °C  H={h:.1f} %  Niveau=' + ('ERREUR' if niveau is None else f'{niveau} %') + ('  FUMÉE' if fumee else ''))
    except KeyboardInterrupt:
        pass
    finally:
        for c, sujet in ((act.client, 'silo/actionneurs/status'), (cap, 'silo/capteurs/status')):
            try:
                c.publish(sujet, 'offline', 1, True).wait_for_publish(3)
            except (RuntimeError, ValueError):
                pass
            c.disconnect()
            c.loop_stop()
        print('Simulateur arrêté.')


if __name__ == '__main__':
    main()
