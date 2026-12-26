/*
 * Détection de fumée / gaz inflammable avec un MQ-2 (sortie analogique AO).
 * Le MQ-2 n'est pas étalonné : on compare sa sortie à son niveau dans l'air propre,
 * relevé à la fin du préchauffage. Le résultat n'est donc pas une concentration.
 */
#pragma once
#include <math.h>

class DetecteurFumee {
public:
  float gaz = NAN;     // % de la pleine échelle ; NAN = capteur absent ou lecture instable
  int   fumee = -1;    // 1 = fumée ou gaz, 0 = normal, -1 = inconnu (absent ou préchauffage)

  DetecteurFumee(unsigned long prechauffe_ms, float hausse, float retour)
    : prechauffe(prechauffe_ms), hausse(hausse), retour(retour) {}

  // Appelée toutes les 500 ms. Vrai si l'état de fumée vient de changer (à publier tout de suite).
  bool traiter(float valeur, bool valide, unsigned long ms) {
    int avant = fumee;
    if (!valide) {
      if (rates < 6) rates++;                       // un raté isolé est ignoré
      if (rates >= 6) { gaz = NAN; fumee = -1; present = false; suite = 0; }
      return avant == 1 && fumee != 1;
    }
    rates = 0;
    gaz = valeur;
    if (!present) { present = true; debut = ms; chauffe = true; }
    if (chauffe) {
      reference = valeur;
      if (ms - debut < prechauffe) return false;
      chauffe = false;
    }
    if (fumee < 0) fumee = 0;
    if (valeur < reference) reference = valeur;     // le capteur finit de se stabiliser vers le bas
    bool alerte = valeur >= reference + (fumee == 1 ? retour : hausse);
    suite = (alerte != (fumee == 1)) ? suite + 1 : 0;
    if (suite >= 3) { fumee = alerte ? 1 : 0; suite = 0; }   // 3 lectures de suite = 1,5 s
    return (avant == 1) != (fumee == 1);
  }

private:
  unsigned long prechauffe, debut = 0;
  float hausse, retour, reference = 0;
  int rates = 6, suite = 0;
  bool present = false, chauffe = false;
};
