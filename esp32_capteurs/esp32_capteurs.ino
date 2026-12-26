/*
 * ================================================================
 *  Projet 19 – Smart Grain Silo
 *  NŒUD 1 : ESP32 CAPTEURS
 *  DS18B20 (température grains) + DHT22 (humidité air)
 *  + HC-SR04 (niveau) + LCD 16x2 I2C  ->  MQTT vers la Raspberry Pi
 * ================================================================
 *
 *  BIBLIOTHÈQUES (Arduino IDE > Gestionnaire de bibliothèques) :
 *    - PubSubClient        (Nick O'Leary)
 *    - OneWire             (Paul Stoffregen)
 *    - DallasTemperature   (Miles Burton)
 *    - DHT sensor library  (Adafruit)  + Adafruit Unified Sensor
 *    - LiquidCrystal I2C   (Frank de Brabander)
 *  Carte : "ESP32 Dev Module"
 *
 *  CÂBLAGE :
 *    DS18B20  : VCC->3V3  GND->GND  DATA->GPIO4  (résistance 4,7 kΩ entre DATA et 3V3)
 *    DHT22    : VCC->3V3  GND->GND  DATA->GPIO15 (résistance 10 kΩ entre DATA et 3V3 si module nu)
 *    HC-SR04  : VCC->5V (VIN)  GND->GND  TRIG->GPIO5
 *               ECHO->GPIO18 via pont diviseur (ECHO -1kΩ- GPIO18 -2kΩ- GND) : l'ECHO sort du 5 V !
 *    LCD I2C  : VCC->5V (VIN)  GND->GND  SDA->GPIO21  SCL->GPIO22
 *
 *    BMP280 ou BME280 (remplacement provisoire, facultatif) :
 *               VCC->3V3 (jamais 5V)  GND->GND  SDA->GPIO32  SCL->GPIO33  CSB->3V3  SDO->GND
 *               Bus séparé du LCD, dont les lignes peuvent être tirées au 5 V.
 *               Utilisé seulement si le DS18B20 est absent au démarrage : il donne alors la
 *               température de l'AIR, pas celle des grains. Un BME280 donne aussi l'humidité
 *               tant qu'aucun DHT22 n'a répondu.
 *
 *    MQ-2 (fumée / gaz, facultatif) :
 *               VCC->5V  GND->GND  DO non branché
 *               AO->10 kΩ->GPIO34 et GPIO34->20 kΩ->GND (AO peut monter à 5 V)
 *               Préchauffage de 2 min à l'air propre après chaque démarrage.
 *
 *  MESSAGES MQTT PUBLIÉS :
 *    silo/capteurs        {"temperature":23.4,"humidite":56.1,"niveau":62,"distance":76.0,"gaz":12.0,"fumee":false}
 *    silo/capteurs/status "online" / "offline" (Last Will)
 *
 *  MESSAGE MQTT ÉCOUTÉ (envoyé par Node-RED) :
 *    silo/lcd             "ligne 1|ligne 2" : mode de contrôle affiché sur le LCD (3e page)
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <DHT.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "bmx280.h"
#include "mq2.h"
#include "ecran.h"

/* ===================== CONFIGURATION ===================== */
const char* WIFI_SSID     = "Wajed";
const char* WIFI_PASSWORD = "wajed2003";

const char* MQTT_SERVER = "10.81.210.93"; // IP de la Raspberry Pi
const int   MQTT_PORT     = 1883;
const char* MQTT_USER     = "";                // laisser vide si pas d'authentification
const char* MQTT_PASS     = "";
const char* MQTT_CLIENT   = "esp32-capteurs";

const char* TOPIC_DATA    = "silo/capteurs";
const char* TOPIC_STATUS  = "silo/capteurs/status";
const char* TOPIC_LCD     = "silo/lcd";

// Géométrie du silo (le HC-SR04 est fixé au plafond, orienté vers le bas)
const float DIST_SILO_VIDE  = 30.0;   // cm : distance capteur -> fond quand le silo est vide
const float DIST_SILO_PLEIN = 5.0;    // cm : distance capteur -> grains quand le silo est plein

const unsigned long PERIODE_MESURE = 5000;  // ms entre deux publications
const unsigned long PERIODE_LCD    = 3000;  // ms entre deux pages LCD

// MQ-2 : à ajuster selon le capteur, en regardant la valeur « gaz » dans le moniteur série
const unsigned long MQ2_PRECHAUFFE = 120000; // ms
const float MQ2_HAUSSE = 15.0;               // alerte si gaz dépasse l'air propre de 15 points
const float MQ2_RETOUR = 8.0;                // fin d'alerte sous 8 points

/* ===================== BROCHES ===================== */
#define PIN_DS18B20  4
#define PIN_DHT      15
#define DHT_TYPE     DHT22
#define PIN_TRIG     5
#define PIN_ECHO     18
#define PIN_BMX_SDA  32
#define PIN_BMX_SCL  33
#define PIN_MQ2      34     // ADC1 : l'ADC2 ne fonctionne pas avec le Wi-Fi
#define PIN_LCD_SDA  21
#define PIN_LCD_SCL  22

/* ===================== OBJETS ===================== */
WiFiClient        espClient;
PubSubClient      mqtt(espClient);
OneWire           oneWire(PIN_DS18B20);
DallasTemperature ds18b20(&oneWire);
DHT               dht(PIN_DHT, DHT_TYPE);
Ecran             lcd;   // modèle et adresse trouvés automatiquement
Bmx280            bmx;
DetecteurFumee    mq2(MQ2_PRECHAUFFE, MQ2_HAUSSE, MQ2_RETOUR);

/* ===================== DONNÉES ===================== */
float temperature = NAN;
float humidite    = NAN;
float distanceCm  = NAN;
int   niveau      = -1;
bool  ds18b20Present = false;   // vu au démarrage : sa panne n'est alors jamais masquée par le BMP280
bool  dhtVu       = false;
bool  temperatureAir = false;   // vrai si la température vient du BMP280/BME280

unsigned long tMesure = 0, tLcd = 0, tReconnect = 0, tMq2 = 0;
uint8_t pageLcd = 0;
String lcdLigne1 = "", lcdLigne2 = "";   // message reçu de Node-RED

/* ================================================================ */

/* ---------- LCD : modèle, adresse, sens SDA/SCL et rebranchement gérés automatiquement ---------- */
bool lcdInverse = false;

void ouvrirBusLCD() {
  Wire.begin(lcdInverse ? PIN_LCD_SCL : PIN_LCD_SDA, lcdInverse ? PIN_LCD_SDA : PIN_LCD_SCL);
  Wire.setTimeOut(20);
}

// Vrai si l'écran répond ; l'initialise s'il vient d'être trouvé ou rebranché
bool preparerLCD() {
  if (lcd.adresse && lcd.repond(lcd.adresse)) return true;
  if (lcd.adresse) Serial.println("LCD : ne répond plus");
  if (!lcd.chercher()) {      // prochain essai avec SDA et SCL inversés
    lcdInverse = !lcdInverse;
    Wire.end();
    ouvrirBusLCD();
    return false;
  }
  Serial.printf("LCD trouvé à 0x%02X (%s)%s\n", lcd.adresse, lcd.grove ? "Grove RGB" : "PCF8574",
                lcdInverse ? ", SDA et SCL inversés" : "");
  lcd.demarrer();
  return true;
}

void connecterWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lcd.clear(); lcd.print("Connexion WiFi");
  Serial.print("WiFi");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(500); Serial.print("."); lcd.setCursor((millis() / 500) % 16, 1); lcd.print(".");
  }
  lcd.clear();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\nWiFi OK, IP : %s\n", WiFi.localIP().toString().c_str());
    lcd.print("WiFi OK"); lcd.setCursor(0, 1); lcd.print(WiFi.localIP());
  } else {
    Serial.println("\nWiFi : échec, nouvel essai plus tard");
    lcd.print("WiFi : echec");
  }
  delay(1500);
}

bool connecterMQTT() {
  Serial.print("MQTT... ");
  // Last Will : la Raspberry saura si le nœud tombe
  bool ok = mqtt.connect(MQTT_CLIENT,
                         strlen(MQTT_USER) ? MQTT_USER : nullptr,
                         strlen(MQTT_PASS) ? MQTT_PASS : nullptr,
                         TOPIC_STATUS, 1, true, "offline");
  if (ok) {
    Serial.println("connecté");
    mqtt.publish(TOPIC_STATUS, "online", true);
    mqtt.subscribe(TOPIC_LCD);
  } else {
    Serial.printf("échec (rc=%d)\n", mqtt.state());
  }
  return ok;
}

/* ---------- Lecture HC-SR04 : médiane de 5 mesures ---------- */
float mesurerDistance() {
  float m[5];
  int n = 0;
  for (int i = 0; i < 5; i++) {
    digitalWrite(PIN_TRIG, LOW);  delayMicroseconds(2);
    digitalWrite(PIN_TRIG, HIGH); delayMicroseconds(10);
    digitalWrite(PIN_TRIG, LOW);
    unsigned long duree = pulseIn(PIN_ECHO, HIGH, 30000);   // timeout ≈ 5 m
    if (duree > 0) m[n++] = duree * 0.0343 / 2.0;
    delay(30);
  }
  if (n == 0) return NAN;
  // tri simple puis médiane
  for (int i = 0; i < n - 1; i++)
    for (int j = i + 1; j < n; j++)
      if (m[j] < m[i]) { float t = m[i]; m[i] = m[j]; m[j] = t; }
  return m[n / 2];
}

int calculerNiveau(float d) {
  if (isnan(d)) return -1;
  float pct = (DIST_SILO_VIDE - d) / (DIST_SILO_VIDE - DIST_SILO_PLEIN) * 100.0;
  return constrain((int)round(pct), 0, 100);
}

/* ---------- Lecture MQ-2 : moyenne sur 20 ms ---------- */
bool surveillerFumee() {
  const int N = 40;
  int v[N];
  long somme = 0;
  for (int i = 0; i < N; i++) { v[i] = analogRead(PIN_MQ2); somme += v[i]; delayMicroseconds(500); }
  float moyenne = (float)somme / N;
  int ecartes = 0;
  for (int i = 0; i < N; i++) if (fabsf(v[i] - moyenne) > 300) ecartes++;
  // Broche en l'air : signal nul ou très agité
  bool valide = moyenne >= 20 && ecartes <= N / 4;
  bool change = mq2.traiter(moyenne * 100.0f / 4095.0f, valide, millis());
  if (change) Serial.printf("MQ-2 : %s\n", mq2.fumee == 1 ? "FUMÉE OU GAZ" : "fin d'alerte");
  return change;
}

/* ---------- Lecture de tous les capteurs ---------- */
void lireCapteurs() {
  // DS18B20 : la conversion a été lancée au cycle précédent (non bloquant)
  float t = ds18b20.getTempCByIndex(0);
  temperature = (t == DEVICE_DISCONNECTED_C || t == 85.0) ? NAN : t;

  if (!bmx.present() && bmx.chercher(Wire1)) Serial.printf("%s détecté\n", bmx.nom());
  bmx.mesurer();
  temperatureAir = !ds18b20Present && !isnan(bmx.temperature);
  if (temperatureAir) temperature = bmx.temperature;
  ds18b20.requestTemperatures();          // lance la prochaine conversion

  float h = dht.readHumidity();
  if (!isnan(h)) dhtVu = true;
  humidite = (isnan(h) && !dhtVu) ? bmx.humidite : h;

  distanceCm = mesurerDistance();
  niveau = calculerNiveau(distanceCm);

  Serial.printf("T=%.2f°C (%s)  H=%.1f%%  dist=%.1fcm  niveau=%d%%\n",
                temperature, temperatureAir ? bmx.nom() : "DS18B20", humidite, distanceCm, niveau);
}

/* ---------- Envoi MQTT (JSON) ---------- */
void publierMesures() {
  if (!mqtt.connected()) return;
  char payload[200];
  // les valeurs invalides sont envoyées en null pour que la Raspberry les ignore
  char sT[12], sH[12], sN[8], sD[12], sG[12];
  if (isnan(temperature)) strcpy(sT, "null"); else dtostrf(temperature, 0, 2, sT);
  if (isnan(humidite))    strcpy(sH, "null"); else dtostrf(humidite, 0, 1, sH);
  if (niveau < 0)         strcpy(sN, "null"); else snprintf(sN, sizeof(sN), "%d", niveau);
  if (isnan(distanceCm))  strcpy(sD, "null"); else dtostrf(distanceCm, 0, 1, sD);
  if (isnan(mq2.gaz))     strcpy(sG, "null"); else dtostrf(mq2.gaz, 0, 1, sG);   // gaz connu et fumee null = préchauffage

  snprintf(payload, sizeof(payload),
           "{\"temperature\":%s,\"humidite\":%s,\"niveau\":%s,\"distance\":%s,\"gaz\":%s,\"fumee\":%s}",
           sT, sH, sN, sD, sG, mq2.fumee < 0 ? "null" : (mq2.fumee ? "true" : "false"));

  bool ok = mqtt.publish(TOPIC_DATA, payload);
  Serial.printf("MQTT %s -> %s [%s]\n", TOPIC_DATA, payload, ok ? "OK" : "ERREUR");
}

void afficherLCD();   // déclarée plus bas

/* ---------- Message LCD reçu de Node-RED ("ligne 1|ligne 2") ---------- */
void callback(char* topic, byte* payload, unsigned int len) {
  String msg;
  for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];
  int sep = msg.indexOf('|');
  lcdLigne1 = (sep < 0 ? msg : msg.substring(0, sep)).substring(0, 16);
  lcdLigne2 = (sep < 0 ? String("") : msg.substring(sep + 1)).substring(0, 16);
  Serial.printf("LCD <- %s / %s\n", lcdLigne1.c_str(), lcdLigne2.c_str());
  pageLcd = 2;            // affiche le nouveau message tout de suite
  afficherLCD();
}

/* ---------- Affichage LCD (pages en alternance) ---------- */
void afficherLCD() {
  if (!preparerLCD()) return;
  char l1[17], l2[17];
  if (mq2.fumee == 1) {          // prioritaire, même sans réseau
    snprintf(l1, 17, "%-16s", "!! ALERTE !!");
    snprintf(l2, 17, "%-16s", "FUMEE OU GAZ");
  } else if (pageLcd == 0) {
    if (isnan(temperature)) snprintf(l1, 17, "Temp : ERREUR   ");
    else                    snprintf(l1, 17, "%s%5.1f %cC ", temperatureAir ? "T.air: " : "Temp : ", temperature, (char)223);
    if (isnan(humidite))    snprintf(l2, 17, "Hum  : ERREUR   ");
    else                    snprintf(l2, 17, "Hum  : %5.1f %%  ", humidite);
  } else if (pageLcd == 2) {
    snprintf(l1, 17, "%-16s", lcdLigne1.c_str());
    snprintf(l2, 17, "%-16s", lcdLigne2.c_str());
  } else {
    if (niveau < 0) snprintf(l1, 17, "Niveau : ERREUR ");
    else            snprintf(l1, 17, "Niveau : %3d %%  ", niveau);
    snprintf(l2, 17, "%-8s %s",
             WiFi.status() == WL_CONNECTED ? "WiFi:OK" : "WiFi:--",
             mqtt.connected() ? "MQTT:OK" : "MQTT:--");
  }
  lcd.setCursor(0, 0); lcd.print(l1);
  lcd.setCursor(0, 1); lcd.print(l2);
  // 3 pages si un message Node-RED est présent, sinon 2
  pageLcd = (pageLcd + 1) % (lcdLigne1.length() ? 3 : 2);
}

/* ---------- Diagnostic : modules I2C qui répondent ---------- */
void listerI2C(const char* nom, TwoWire& bus) {
  Serial.printf("I2C %s :", nom);
  int n = 0;
  for (uint8_t a = 8; a < 120; a++) {
    bus.beginTransmission(a);
    if (bus.endTransmission() == 0) { Serial.printf(" 0x%02X", a); n++; }
  }
  Serial.println(n ? "" : " aucun module");
}

/* ================================================================ */

void setup() {
  Serial.begin(115200);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);

  ouvrirBusLCD();
  if (!preparerLCD() && !preparerLCD()) Serial.println("LCD : aucun écran ne répond (vérifier SDA, SCL, VCC, GND)");
  lcd.print("Smart Grain Silo"); lcd.setCursor(0, 1); lcd.print("Noeud capteurs");
  delay(1500);

  Wire1.begin(PIN_BMX_SDA, PIN_BMX_SCL);
  Wire1.setTimeOut(20);                  // ms : un module absent ne doit pas bloquer la boucle
  listerI2C("LCD, GPIO21/22", Wire);
  listerI2C("BMP, GPIO32/33", Wire1);
  if (!bmx.chercher(Wire1)) {            // SDA et SCL inversés ? on essaie dans l'autre sens
    Wire1.end();
    Wire1.begin(PIN_BMX_SCL, PIN_BMX_SDA);
    Wire1.setTimeOut(20);
    if (bmx.chercher(Wire1)) Serial.println("SDA et SCL du module sont inversés : corrigé par le programme");
    else { Wire1.end(); Wire1.begin(PIN_BMX_SDA, PIN_BMX_SCL); Wire1.setTimeOut(20); }
  }
  Serial.printf("Module température : %s\n", bmx.nom());

  ds18b20.begin();
  ds18b20Present = ds18b20.getDeviceCount() > 0;
  Serial.printf("DS18B20 : %s\n", ds18b20Present ? "présent" : "absent");
  ds18b20.setResolution(12);
  ds18b20.setWaitForConversion(false);   // lecture non bloquante
  ds18b20.requestTemperatures();
  dht.begin();

  connecterWiFi();
  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setCallback(callback);
  connecterMQTT();
  lcd.clear();
}

void loop() {
  unsigned long now = millis();

  // Reconnexions automatiques (sans bloquer la boucle)
  if (WiFi.status() != WL_CONNECTED) {
    if (now - tReconnect > 10000) { tReconnect = now; WiFi.disconnect(); WiFi.reconnect(); }
  } else if (!mqtt.connected()) {
    if (now - tReconnect > 5000) { tReconnect = now; connecterMQTT(); }
  }
  mqtt.loop();

  if (now - tMq2 >= 500) {
    tMq2 = now;
    if (surveillerFumee()) {               // publie et affiche le changement tout de suite
      tMesure = now - PERIODE_MESURE;
      tLcd = now - PERIODE_LCD;
    }
  }

  if (now - tMesure >= PERIODE_MESURE) {
    tMesure = now;
    lireCapteurs();
    publierMesures();
  }

  if (now - tLcd >= PERIODE_LCD) {
    tLcd = now;
    afficherLCD();
  }
}
