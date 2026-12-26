/*
 * ================================================================
 *  Projet 19 – Smart Grain Silo
 *  NŒUD 2 : ESP32 ACTIONNEURS
 *  Servomoteur (trappe) + moteur pas à pas bipolaire (ventilateur)
 *  + LED RGB + buzzer   <-  commandes MQTT de la Raspberry Pi
 * ================================================================
 *
 *  BIBLIOTHÈQUES (Gestionnaire de bibliothèques) :
 *    - PubSubClient  (Nick O'Leary)
 *    - ESP32Servo    (Kevin Harrington)
 *    - AccelStepper  (Mike McCauley)
 *  Carte : "ESP32 Dev Module"
 *
 *  CÂBLAGE :
 *    Servo (SG90/MG996R) : signal->GPIO19  V+ -> 5V externe  GND commun
 *    Moteur pas à pas bipolaire via driver A4988 / DRV8825 (par défaut) :
 *        STEP->GPIO26  DIR->GPIO27  EN->GPIO14  (VMOT 12V externe, VDD 3V3)
 *        bobine A -> 1A/1B , bobine B -> 2A/2B
 *      ou via L298N (mettre DRIVER_TYPE à DRIVER_L298N) :
 *        IN1->GPIO26 IN2->GPIO27 IN3->GPIO14 IN4->GPIO23
 *    LED RGB (cathode commune) : R->GPIO25  G->GPIO33  B->GPIO32  (220 Ω sur chaque patte)
 *    Buzzer actif : + -> GPIO13 , - -> GND
 *    ⚠ Relier toutes les masses (ESP32, alim 5V servo, alim 12V moteur).
 *
 *  TOPICS MQTT ÉCOUTÉS (messages texte simples) :
 *    silo/actionneurs/cmd/trappe       "ouverte" | "fermee"
 *    silo/actionneurs/cmd/ventilateur  "on" | "off"
 *    silo/actionneurs/cmd/led          "vert" | "orange" | "rouge" | "off"
 *    silo/actionneurs/cmd/buzzer       "on" | "off"
 *
 *  TOPICS MQTT PUBLIÉS :
 *    silo/actionneurs/etat    {"trappe":"fermee","ventilateur":"off","led":"vert","buzzer":"off"} (retenu)
 *                             + "repli":"critique" à la reconnexion si le repli critique était actif
 *    silo/actionneurs/status  "online" / "offline" (Last Will)
 *
 *  REPLI AUTONOME (perte Wi-Fi / MQTT) :
 *    - alerte en cours (LED rouge ou buzzer actif) : buzzer maintenu et ventilateur laissé dans
 *      son état jusqu'à la reconnexion (en marche si température critique, arrêté si fumée),
 *      LED rouge/bleu clignotante ;
 *    - sinon : ventilateur et buzzer arrêtés, LED bleue clignotante.
 *    La trappe garde toujours sa position. Ce nœud n'a pas de capteur de température : une
 *    surchauffe qui commence PENDANT la coupure ne peut pas être détectée ici.
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include <ESP32Servo.h>
#include <AccelStepper.h>
#include <esp_timer.h>

/* ===================== CONFIGURATION ===================== */
const char* WIFI_SSID     = "Wajed";
const char* WIFI_PASSWORD = "wajed2003";

const char* MQTT_SERVER   = "10.81.210.93";
const int   MQTT_PORT     = 1883;
const char* MQTT_USER     = "";
const char* MQTT_PASS     = "";
const char* MQTT_CLIENT   = "esp32-actionneurs";

const char* TOPIC_CMD     = "silo/actionneurs/cmd/#";
const char* TOPIC_ETAT    = "silo/actionneurs/etat";
const char* TOPIC_STATUS  = "silo/actionneurs/status";

// Servo de la trappe
const int ANGLE_FERMEE  = 0;     // degrés
const int ANGLE_OUVERTE = 90;

// Ventilateur (moteur pas à pas)
const float VITESSE_VENTIL = 800.0;   // pas/s (réduire si le moteur décroche)

// LED RGB : mettre true pour une LED à anode commune
const bool LED_ANODE_COMMUNE = false;

/* ===================== BROCHES ===================== */
#define PIN_SERVO   19
#define DRIVER_A4988 1
#define DRIVER_L298N 2
#define DRIVER_TYPE  DRIVER_A4988

#if DRIVER_TYPE == DRIVER_A4988
  #define PIN_STEP  26
  #define PIN_DIR   27
  #define PIN_EN    14     // actif à l'état BAS
  AccelStepper moteur(AccelStepper::DRIVER, PIN_STEP, PIN_DIR);
#else
  #define PIN_IN1   26
  #define PIN_IN2   27
  #define PIN_IN3   14
  #define PIN_IN4   23
  AccelStepper moteur(AccelStepper::FULL4WIRE, PIN_IN1, PIN_IN2, PIN_IN3, PIN_IN4);
#endif

#define PIN_R       25
#define PIN_G       33
#define PIN_B       32
#define PIN_BUZZER  13

/* ===================== OBJETS / ÉTAT ===================== */
WiFiClient   espClient;
PubSubClient mqtt(espClient);
Servo        servoTrappe;

String etatTrappe = "fermee";
String etatVentil = "off";
String etatLed    = "vert";
String etatBuzzer = "off";

int  angleActuel = ANGLE_FERMEE, angleCible = ANGLE_FERMEE;
unsigned long tServo = 0, tBuzzer = 0, tReconnect = 0, tClignote = 0;
bool buzzerHaut = false, clignoteBleu = false;
bool securiteDejaAppliquee = false;

// Les pas du moteur sont générés par un timer : une tentative de connexion MQTT, bloquante,
// n'arrête donc plus la ventilation.
const uint64_t PERIODE_TIMER_US = 100;
esp_timer_handle_t timerMoteur = nullptr;
portMUX_TYPE muxMoteur = portMUX_INITIALIZER_UNLOCKED;
volatile bool moteurActif = false;

/* ================================================================ */

void tickMoteur(void*) {
  portENTER_CRITICAL(&muxMoteur);
  if (moteurActif) moteur.runSpeed();   // fait un pas seulement si l'intervalle est écoulé
  portEXIT_CRITICAL(&muxMoteur);
}

void activerMoteur(bool actif) {
  portENTER_CRITICAL(&muxMoteur);
  moteurActif = actif;
  portEXIT_CRITICAL(&muxMoteur);
}

// Dernière situation connue : Node-RED ne met la LED rouge et le buzzer qu'en température critique ou fumée
bool alerteCritique() { return etatLed == "rouge" || etatBuzzer == "on"; }

void setRGB(uint8_t r, uint8_t g, uint8_t b) {
  if (LED_ANODE_COMMUNE) { r = 255 - r; g = 255 - g; b = 255 - b; }
  analogWrite(PIN_R, r);
  analogWrite(PIN_G, g);
  analogWrite(PIN_B, b);
}

void appliquerLed() {
  if      (etatLed == "vert")   setRGB(0, 255, 0);
  else if (etatLed == "orange") setRGB(255, 70, 0);
  else if (etatLed == "rouge")  setRGB(255, 0, 0);
  else                          setRGB(0, 0, 0);
}

void publierEtat(bool repliCritique = false) {
  if (!mqtt.connected()) return;
  char json[160];
  snprintf(json, sizeof(json),
           "{\"trappe\":\"%s\",\"ventilateur\":\"%s\",\"led\":\"%s\",\"buzzer\":\"%s\"%s}",
           etatTrappe.c_str(), etatVentil.c_str(), etatLed.c_str(), etatBuzzer.c_str(),
           repliCritique ? ",\"repli\":\"critique\"" : "");
  mqtt.publish(TOPIC_ETAT, json, true);   // retenu : la Raspberry connaît toujours l'état
  Serial.printf("Etat -> %s\n", json);
}

/* ---------- Actions ---------- */
void commanderTrappe(const String& v) {
  if (v != "ouverte" && v != "fermee") return;
  etatTrappe = v;
  angleCible = (v == "ouverte") ? ANGLE_OUVERTE : ANGLE_FERMEE;   // mouvement progressif dans loop()
}

void commanderVentil(const String& v) {
  if (v != "on" && v != "off") return;
  etatVentil = v;
  if (v == "off") activerMoteur(false);           // plus aucun pas avant de couper le courant
#if DRIVER_TYPE == DRIVER_A4988
  digitalWrite(PIN_EN, v == "on" ? LOW : HIGH);   // coupe le courant quand arrêté
#else
  if (v == "off") moteur.disableOutputs(); else moteur.enableOutputs();
#endif
  if (v == "on") activerMoteur(true);
}

void commanderLed(const String& v) {
  if (v != "vert" && v != "orange" && v != "rouge" && v != "off") return;
  etatLed = v;
  appliquerLed();
}

void commanderBuzzer(const String& v) {
  if (v != "on" && v != "off") return;
  etatBuzzer = v;
  if (v == "off") { digitalWrite(PIN_BUZZER, LOW); buzzerHaut = false; }
}

/* ---------- Réception MQTT ---------- */
void callback(char* topic, byte* payload, unsigned int len) {
  String msg;
  for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];
  msg.trim(); msg.toLowerCase();
  String t = String(topic);
  String act = t.substring(t.lastIndexOf('/') + 1);
  Serial.printf("Commande reçue : %s = %s\n", act.c_str(), msg.c_str());

  if      (act == "trappe")      commanderTrappe(msg);
  else if (act == "ventilateur") commanderVentil(msg);
  else if (act == "led")         commanderLed(msg);
  else if (act == "buzzer")      commanderBuzzer(msg);
  else return;

  publierEtat();
}

/* ---------- Connexions ---------- */
void connecterWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("WiFi");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) { delay(500); Serial.print("."); }
  if (WiFi.status() == WL_CONNECTED) Serial.printf("\nWiFi OK, IP : %s\n", WiFi.localIP().toString().c_str());
  else Serial.println("\nWiFi : échec, nouvel essai plus tard");
}

bool connecterMQTT() {
  Serial.print("MQTT... ");
  if (etatBuzzer == "on") digitalWrite(PIN_BUZZER, HIGH);   // l'alarme sonne pendant l'attente
  bool ok = mqtt.connect(MQTT_CLIENT,
                         strlen(MQTT_USER) ? MQTT_USER : nullptr,
                         strlen(MQTT_PASS) ? MQTT_PASS : nullptr,
                         TOPIC_STATUS, 1, true, "offline");
  if (ok) {
    Serial.println("connecté");
    mqtt.publish(TOPIC_STATUS, "online", true);
    mqtt.subscribe(TOPIC_CMD, 1);
    securiteDejaAppliquee = false;
    appliquerLed();
    // Si l'alerte s'est terminée pendant la coupure, Node-RED renverra l'état normal
    publierEtat(alerteCritique());
  } else {
    Serial.printf("échec (rc=%d)\n", mqtt.state());
  }
  return ok;
}

/* ================================================================ */

void setup() {
  Serial.begin(115200);

  pinMode(PIN_R, OUTPUT); pinMode(PIN_G, OUTPUT); pinMode(PIN_B, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT); digitalWrite(PIN_BUZZER, LOW);

  ESP32PWM::allocateTimer(0);
  servoTrappe.setPeriodHertz(50);
  servoTrappe.attach(PIN_SERVO, 500, 2400);
  servoTrappe.write(ANGLE_FERMEE);

#if DRIVER_TYPE == DRIVER_A4988
  pinMode(PIN_EN, OUTPUT);
  digitalWrite(PIN_EN, HIGH);     // moteur désactivé au démarrage
#endif
  moteur.setMaxSpeed(1500);
  moteur.setSpeed(VITESSE_VENTIL);   // le moteur ne tourne que si moteurActif est vrai
  esp_timer_create_args_t cfg = {};
  cfg.callback = tickMoteur;
  cfg.name = "moteur";
  ESP_ERROR_CHECK(esp_timer_create(&cfg, &timerMoteur));
  ESP_ERROR_CHECK(esp_timer_start_periodic(timerMoteur, PERIODE_TIMER_US));

  setRGB(0, 0, 255);              // bleu = démarrage
  connecterWiFi();
  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setCallback(callback);
  mqtt.setSocketTimeout(2);       // s : limite la durée d'une tentative de connexion
  connecterMQTT();
}

void loop() {
  unsigned long now = millis();

  // Reconnexions non bloquantes
  if (WiFi.status() != WL_CONNECTED) {
    if (now - tReconnect > 10000) { tReconnect = now; WiFi.disconnect(); WiFi.reconnect(); }
  } else if (!mqtt.connected()) {
    if (now - tReconnect > 5000) { tReconnect = now; connecterMQTT(); }
  }
  mqtt.loop();

  // Trappe : mouvement progressif (1° toutes les 15 ms)
  if (angleActuel != angleCible && now - tServo >= 15) {
    tServo = now;
    angleActuel += (angleCible > angleActuel) ? 1 : -1;
    servoTrappe.write(angleActuel);
  }

  // Buzzer : bips intermittents (300 ms ON / 300 ms OFF)
  if (etatBuzzer == "on" && now - tBuzzer >= 300) {
    tBuzzer = now;
    buzzerHaut = !buzzerHaut;
    digitalWrite(PIN_BUZZER, buzzerHaut);
  }

  // Perte MQTT : repli local. En alerte, le buzzer est maintenu et le ventilateur garde son
  // état : le démarrer pendant une alerte fumée attiserait un feu ;
  // sinon le moteur et le buzzer sont arrêtés.
  // La trappe est maintenue en position : la fermer/ouvrir sans connaître le procédé peut être dangereux.
  if (!mqtt.connected()) {
    if (!securiteDejaAppliquee) {
      const bool alerte = alerteCritique();
      if (!alerte) commanderVentil("off");
      commanderBuzzer(alerte ? "on" : "off");
      securiteDejaAppliquee = true;
      Serial.printf("MQTT perdu : ventilateur %s, buzzer %s, trappe maintenue\n", etatVentil.c_str(), etatBuzzer.c_str());
    }
    if (now - tClignote >= 500) {
      tClignote = now; clignoteBleu = !clignoteBleu;
      if (clignoteBleu) setRGB(0, 0, 255);
      else setRGB(alerteCritique() ? 255 : 0, 0, 0);
    }
  }
}
