/*
 * Lecture minimale d'un BMP280 (température) ou d'un BME280 (température + humidité) en I2C.
 * Le modèle est reconnu par son numéro interne. Formules de compensation : documentation Bosch.
 */
#pragma once
#include <Arduino.h>
#include <Wire.h>

class Bmx280 {
public:
  float temperature = NAN;   // °C, air
  float humidite = NAN;      // %, BME280 seulement

  bool present() const { return adresse != 0; }
  const char* nom() const { return !adresse ? "absent" : (bme ? "BME280" : "BMP280"); }

  // Cherche le module aux deux adresses possibles
  bool chercher(TwoWire& bus) {
    i2c = &bus;
    const uint8_t possibles[] = {0x76, 0x77};
    for (uint8_t a : possibles) {
      uint8_t id;
      adresse = a;
      if (lire(0xD0, &id, 1) && (id == 0x58 || id == 0x60)) {
        bme = (id == 0x60);
        if (lireCalibration() && configurer()) return true;
      }
    }
    adresse = 0;
    return false;
  }

  // Met à jour temperature et humidite ; faux (et NAN) si le module ne répond plus
  bool mesurer() {
    temperature = humidite = NAN;
    if (!adresse) return false;
    uint8_t d[5];
    if (!lire(0xFA, d, bme ? 5 : 3)) { adresse = 0; return false; }
    int32_t brutT = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | (d[2] >> 4);
    if (brutT == 0x80000) {            // aucune mesure : le module a redémarré, on le réinitialise
      adresse = 0;
      return false;
    }
    float v1 = (brutT / 16384.0f - T1 / 1024.0f) * T2;
    float v2 = brutT / 131072.0f - T1 / 8192.0f;
    float fin = v1 + v2 * v2 * T3;
    float t = fin / 5120.0f;
    if (t < -40 || t > 85) return false;
    temperature = t;
    if (bme) {
      float brutH = ((uint16_t)d[3] << 8) | d[4];
      float x = fin - 76800.0f;
      x = (brutH - (H4 * 64.0f + H5 / 16384.0f * x)) *
          (H2 / 65536.0f * (1.0f + H6 / 67108864.0f * x * (1.0f + H3 / 67108864.0f * x)));
      x *= 1.0f - H1 * x / 524288.0f;
      humidite = constrain(x, 0.0f, 100.0f);
    }
    return true;
  }

private:
  TwoWire* i2c = nullptr;
  uint8_t adresse = 0;
  bool bme = false;
  uint16_t T1 = 0; int16_t T2 = 0, T3 = 0;
  uint8_t H1 = 0, H3 = 0; int16_t H2 = 0, H4 = 0, H5 = 0; int8_t H6 = 0;

  bool lire(uint8_t registre, uint8_t* d, uint8_t n) {
    i2c->beginTransmission(adresse);
    i2c->write(registre);
    if (i2c->endTransmission(false) != 0) return false;
    if (i2c->requestFrom(adresse, n) != n) return false;
    for (uint8_t i = 0; i < n; i++) d[i] = i2c->read();
    return true;
  }
  bool ecrire(uint8_t registre, uint8_t valeur) {
    i2c->beginTransmission(adresse);
    i2c->write(registre); i2c->write(valeur);
    return i2c->endTransmission() == 0;
  }
  bool lireCalibration() {
    uint8_t c[7];
    if (!lire(0x88, c, 6)) return false;
    T1 = c[0] | (c[1] << 8); T2 = c[2] | (c[3] << 8); T3 = c[4] | (c[5] << 8);
    if (T1 == 0 || T1 == 0xFFFF) return false;
    if (!bme) return true;
    if (!lire(0xA1, &H1, 1) || !lire(0xE1, c, 7)) return false;
    H2 = c[0] | (c[1] << 8); H3 = c[2];
    H4 = (int16_t)((int8_t)c[3] * 16) | (c[4] & 0x0F);
    H5 = (int16_t)((int8_t)c[5] * 16) | (c[4] >> 4);
    H6 = (int8_t)c[6];
    return true;
  }
  bool configurer() {
    if (bme && !ecrire(0xF2, 0x01)) return false;   // humidité x1
    if (!ecrire(0xF5, 0xA0)) return false;          // une mesure par seconde
    if (!ecrire(0xF4, 0x23)) return false;          // température x1, pression ignorée, mode continu
    delay(20);                                      // première mesure
    return true;
  }
};
