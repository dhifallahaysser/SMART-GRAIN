#!/usr/bin/env python3
"""
================================================================
 Projet 19 – Smart Grain Silo
 NŒUD CENTRAL : Raspberry Pi
================================================================
 Rôle :
   1. Reçoit les mesures de l'ESP32 capteurs (MQTT, topic silo/capteurs)
   2. Compare aux seuils et applique les scénarios du sujet
   3. Envoie les commandes à l'ESP32 actionneurs (silo/actionneurs/cmd/...)
   4. Transmet mesures + états + alertes au serveur distant (HTTP POST)
   5. Récupère les commandes manuelles de l'interface web (dans la réponse du serveur)

 INSTALLATION (sur la Raspberry Pi) :
   sudo apt update
   sudo apt install -y mosquitto mosquitto-clients python3-paho-mqtt python3-requests
   # autoriser les ESP32 à se connecter au broker :
   echo -e "listener 1883\nallow_anonymous true" | sudo tee /etc/mosquitto/conf.d/silo.conf
   sudo systemctl restart mosquitto

 LANCEMENT :
   python3 silo_central.py
   (démarrage automatique : voir le fichier silo.service)

 ÉCHANGE AVEC LE SERVEUR :
   POST {API_URL}/insert.php
     {"temperature":31.2,"humidite":64.0,"niveau":58,
      "trappe":"ouverte","ventilateur":"on","led":"orange","buzzer":"off",
      "alertes":[{"type":"warn","message":"Échauffement des grains"}]}
   Réponse attendue :
     {"ok":true,"commandes":[{"id":12,"actionneur":"trappe","etat":"fermee"}]}
"""

import json
import logging
import threading
import time
from collections import deque

import paho.mqtt.client as mqtt
import requests

# ===================== CONFIGURATION =====================
MQTT_HOST = "localhost"          # le broker tourne sur la Raspberry elle-même
MQTT_PORT = 1883
MQTT_USER = ""
MQTT_PASS = ""

API_URL = "http://192.168.1.50/silo/api"   # adresse du serveur distant
API_KEY = "silo-secret-123"                # même clé que dans l'API PHP
HTTP_TIMEOUT = 5

SEUILS = {
    "temp": 25.0,           # échauffement -> trappe + ventilateur + LED orange
    "temp_critique": 35.0,  # danger -> buzzer + LED rouge
    "hum_critique": 70.0,   # risque de moisissure -> ventilation + alerte
    "niveau_plein": 90,
    "niveau_vide": 10,
}
HYSTERESIS_T = 1.0     # °C : évite que les actionneurs oscillent autour du seuil
HYSTERESIS_H = 3.0     # %
DUREE_MANUEL = 10 * 60  # s : une commande manuelle est prioritaire pendant 10 min
TIMEOUT_CAPTEURS = 30   # s sans mesure -> alerte

# ===================== TOPICS =====================
T_CAPTEURS = "silo/capteurs"
T_CAPT_STATUS = "silo/capteurs/status"
T_ACT_ETAT = "silo/actionneurs/etat"
T_ACT_STATUS = "silo/actionneurs/status"
T_ACT_CMD = "silo/actionneurs/cmd/"      # + trappe | ventilateur | led | buzzer

logging.basicConfig(level=logging.INFO, format="%(asctime)s [%(levelname)s] %(message)s",
                    datefmt="%H:%M:%S")
log = logging.getLogger("silo")


class SiloCentral:
    def __init__(self):
        self.lock = threading.Lock()
        # dernier état connu des actionneurs (mis à jour par l'ESP32 n°2)
        self.actionneurs = {"trappe": "fermee", "ventilateur": "off", "led": "vert", "buzzer": "off"}
        # états "actifs" des alarmes (pour l'hystérésis et éviter de répéter les alertes)
        self.echauffement = False
        self.critique = False
        self.humide = False
        self.niveau_etat = "normal"
        self.capteurs_ok = True
        # commandes manuelles : actionneur -> (etat, heure d'expiration)
        self.manuel = {}
        self.derniere_mesure = time.time()
        # file d'attente si le serveur est injoignable
        self.file_envoi = deque(maxlen=2000)
        self.http_lock = threading.Lock()

        try:   # paho-mqtt 2.x
            self.client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="raspberry-central")
        except AttributeError:   # paho-mqtt 1.x
            self.client = mqtt.Client(client_id="raspberry-central")
        if MQTT_USER:
            self.client.username_pw_set(MQTT_USER, MQTT_PASS)
        self.client.on_connect = self.on_connect
        self.client.on_message = self.on_message
        self.client.reconnect_delay_set(1, 30)

    # ---------------- MQTT ----------------
    def on_connect(self, client, userdata, flags, rc, properties=None):
        log.info("Connecté au broker MQTT (rc=%s)", rc)
        client.subscribe([(T_CAPTEURS, 1), (T_CAPT_STATUS, 1), (T_ACT_ETAT, 1), (T_ACT_STATUS, 1)])

    def on_message(self, client, userdata, msg):
        texte = msg.payload.decode(errors="ignore").strip()
        try:
            if msg.topic == T_CAPTEURS:
                self.traiter_mesure(json.loads(texte))
            elif msg.topic == T_ACT_ETAT:
                with self.lock:
                    self.actionneurs.update(json.loads(texte))
            elif msg.topic in (T_CAPT_STATUS, T_ACT_STATUS):
                noeud = "capteurs" if msg.topic == T_CAPT_STATUS else "actionneurs"
                log.info("Nœud %s : %s", noeud, texte)
                if texte == "offline":
                    self.envoyer_alerte_seule("danger", f"Nœud ESP32 {noeud} hors ligne")
        except (json.JSONDecodeError, ValueError) as e:
            log.warning("Message invalide sur %s : %s (%s)", msg.topic, texte, e)

    def commander(self, actionneur, etat):
        """Publie une commande seulement si l'état change (ou si un manuel est actif)."""
        with self.lock:
            if self.actionneurs.get(actionneur) == etat:
                return
            self.actionneurs[actionneur] = etat   # mise à jour optimiste
        self.client.publish(T_ACT_CMD + actionneur, etat, qos=1)
        log.info("→ Commande %s = %s", actionneur, etat)

    # ---------------- Logique de décision ----------------
    def traiter_mesure(self, m):
        self.derniere_mesure = time.time()
        t, h, n = m.get("temperature"), m.get("humidite"), m.get("niveau")
        log.info("Mesure : T=%s °C  H=%s %%  niveau=%s %%", t, h, n)
        alertes = []

        if not self.capteurs_ok:
            self.capteurs_ok = True
            alertes.append({"type": "info", "message": "Réception des mesures rétablie"})

        if t is None or h is None or n is None:
            manquants = [k for k, v in (("température", t), ("humidité", h), ("niveau", n)) if v is None]
            alertes.append({"type": "warn", "message": "Capteur en défaut : " + ", ".join(manquants)})

        # --- Température (avec hystérésis) ---
        if t is not None:
            s, sc = SEUILS["temp"], SEUILS["temp_critique"]
            critique = t > sc if not self.critique else t > sc - HYSTERESIS_T
            echauf = t > s if not self.echauffement else t > s - HYSTERESIS_T
            if critique and not self.critique:
                alertes.append({"type": "danger", "message": f"Température critique : {t:.1f} °C"})
            if echauf and not self.echauffement:
                alertes.append({"type": "warn", "message": f"Échauffement des grains : {t:.1f} °C"})
            if not echauf and self.echauffement:
                alertes.append({"type": "info", "message": f"Température revenue à la normale : {t:.1f} °C"})
            self.critique, self.echauffement = critique, echauf

        # --- Humidité ---
        if h is not None:
            hc = SEUILS["hum_critique"]
            humide = h > hc if not self.humide else h > hc - HYSTERESIS_H
            if humide and not self.humide:
                alertes.append({"type": "warn", "message": f"Risque de moisissure : humidité {h:.0f} %"})
            self.humide = humide

        # --- Niveau ---
        if n is not None:
            etat = "plein" if n > SEUILS["niveau_plein"] else "vide" if n < SEUILS["niveau_vide"] else "normal"
            if etat != self.niveau_etat and etat != "normal":
                alertes.append({"type": "warn",
                                "message": "Silo plein" if etat == "plein" else "Silo presque vide"})
            self.niveau_etat = etat

        self.appliquer_scenarios()

        for a in alertes:
            log.warning("ALERTE [%s] %s", a["type"], a["message"])

        with self.lock:
            donnees = {"temperature": t, "humidite": h, "niveau": n, **self.actionneurs, "alertes": alertes}
        self.envoyer_serveur(donnees)

    def appliquer_scenarios(self):
        # États souhaités par la logique automatique
        trappe = "ouverte" if (self.echauffement or self.critique) else "fermee"
        ventil = "on" if (self.echauffement or self.critique or self.humide) else "off"
        if self.critique:
            led, buzzer = "rouge", "on"
        elif self.echauffement or self.humide:
            led, buzzer = "orange", "off"
        else:
            led, buzzer = "vert", "off"

        # Les commandes manuelles (interface web) sont prioritaires pendant DUREE_MANUEL
        now = time.time()
        for act in list(self.manuel):
            if self.manuel[act][1] < now:
                log.info("Fin du mode manuel pour %s", act)
                del self.manuel[act]
        if "trappe" in self.manuel:
            trappe = self.manuel["trappe"][0]
        if "ventilateur" in self.manuel:
            ventil = self.manuel["ventilateur"][0]

        self.commander("trappe", trappe)
        self.commander("ventilateur", ventil)
        self.commander("led", led)          # LED et buzzer restent toujours automatiques (sécurité)
        self.commander("buzzer", buzzer)

    def commande_manuelle(self, actionneur, etat):
        if actionneur not in ("trappe", "ventilateur"):
            return
        if etat not in ("ouverte", "fermee", "on", "off"):
            return
        log.info("Commande manuelle (web) : %s = %s", actionneur, etat)
        self.manuel[actionneur] = (etat, time.time() + DUREE_MANUEL)
        self.commander(actionneur, etat)

    # ---------------- HTTP vers le serveur ----------------
    def envoyer_serveur(self, donnees):
        with self.http_lock:   # appelé depuis le thread MQTT et le thread de surveillance
            self._vider_file(donnees)

    def _vider_file(self, donnees):
        self.file_envoi.append(donnees)
        while self.file_envoi:
            item = self.file_envoi[0]
            try:
                r = requests.post(f"{API_URL}/insert.php", json=item,
                                  headers={"X-API-Key": API_KEY}, timeout=HTTP_TIMEOUT)
                r.raise_for_status()
                rep = r.json()
            except (requests.RequestException, ValueError) as e:
                log.error("Serveur injoignable (%s) – %d envoi(s) en attente", e, len(self.file_envoi))
                return
            self.file_envoi.popleft()
            for c in rep.get("commandes", []):
                self.commande_manuelle(c.get("actionneur"), c.get("etat"))

    def envoyer_alerte_seule(self, type_, message):
        log.warning("ALERTE [%s] %s", type_, message)
        with self.lock:
            donnees = {"temperature": None, "humidite": None, "niveau": None,
                       **self.actionneurs, "alertes": [{"type": type_, "message": message}]}
        self.envoyer_serveur(donnees)

    # ---------------- Surveillance ----------------
    def surveiller(self):
        """Vérifie que les mesures arrivent et récupère les commandes manuelles
        même si l'ESP32 capteurs est muet."""
        while True:
            time.sleep(5)
            if time.time() - self.derniere_mesure > TIMEOUT_CAPTEURS and self.capteurs_ok:
                self.capteurs_ok = False
                self.envoyer_alerte_seule("danger", f"Aucune mesure reçue depuis {TIMEOUT_CAPTEURS} s")
            elif not self.capteurs_ok:
                # garde le lien avec le serveur pour les commandes manuelles
                self.envoyer_alerte_seule_silencieuse()

    def envoyer_alerte_seule_silencieuse(self):
        with self.lock:
            donnees = {"temperature": None, "humidite": None, "niveau": None,
                       **self.actionneurs, "alertes": []}
        self.envoyer_serveur(donnees)

    def demarrer(self):
        log.info("Démarrage du nœud central Smart Grain Silo")
        while True:
            try:
                self.client.connect(MQTT_HOST, MQTT_PORT, keepalive=30)
                break
            except OSError as e:
                log.error("Broker MQTT injoignable (%s), nouvel essai dans 5 s", e)
                time.sleep(5)
        threading.Thread(target=self.surveiller, daemon=True).start()
        self.client.loop_forever()


if __name__ == "__main__":
    try:
        SiloCentral().demarrer()
    except KeyboardInterrupt:
        log.info("Arrêt")
