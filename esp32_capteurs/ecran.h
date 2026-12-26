/*
 * Écran 16x2 I2C, deux familles reconnues automatiquement :
 *   - module PCF8574 (0x20-0x27, 0x38-0x3F) : bibliothèque LiquidCrystal_I2C ;
 *   - Grove LCD RGB Backlight : texte à 0x3E, rétroéclairage à 0x62.
 */
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

class Ecran : public Print {
public:
  uint8_t adresse = 0;     // 0 = aucun écran
  bool grove = false;

  bool repond(uint8_t a) {
    Wire.beginTransmission(a);
    return Wire.endTransmission() == 0;
  }

  bool chercher() {
    adresse = 0;
    grove = repond(0x3E) && repond(0x62);
    if (grove) adresse = 0x3E;
    for (int i = 7; i >= 0 && !adresse; i--) {
      if (repond(0x20 + i)) adresse = 0x20 + i;
      else if (repond(0x38 + i)) adresse = 0x38 + i;
    }
    return adresse != 0;
  }

  void demarrer() {
    if (!grove) {
      pcf = LiquidCrystal_I2C(adresse, 16, 2);
      pcf.init(); pcf.backlight();
      return;
    }
    delay(50);
    for (int i = 0; i < 3; i++) { commande(0x28); delay(5); }   // 2 lignes
    commande(0x0C);                                              // affichage actif, sans curseur
    clear();
    commande(0x06);                                              // écriture de gauche à droite
    registre(0x62, 0x00, 0x00); registre(0x62, 0x01, 0x00);
    registre(0x62, 0x08, 0xAA);                                  // intensité réglée par couleur
    for (uint8_t r = 0x02; r <= 0x04; r++) registre(0x62, r, 0xFF);   // blanc
  }

  void clear() {
    if (!adresse) return;
    if (grove) { commande(0x01); delay(2); } else pcf.clear();
  }
  void setCursor(uint8_t colonne, uint8_t ligne) {
    if (!adresse) return;
    if (grove) commande((ligne ? 0xC0 : 0x80) | colonne); else pcf.setCursor(colonne, ligne);
  }
  size_t write(uint8_t c) override {
    if (!adresse) return 1;
    if (grove) registre(0x3E, 0x40, c); else pcf.write(c);
    return 1;
  }
  using Print::write;

private:
  LiquidCrystal_I2C pcf{0x27, 16, 2};
  void commande(uint8_t c) { registre(0x3E, 0x80, c); delayMicroseconds(50); }
  void registre(uint8_t a, uint8_t r, uint8_t v) {
    Wire.beginTransmission(a);
    Wire.write(r); Wire.write(v);
    Wire.endTransmission();
  }
};
