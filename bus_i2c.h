// =====================================================================
//  bus_i2c.h — Réveil du bus I2C après un silence
// ---------------------------------------------------------------------
//  DÉFAUT CONSTATÉ SUR LA PLAQUE D'ESSAI (16/12/2026, voir TESTS.md) :
//  quand le bus I2C reste silencieux plus de ~5 à 10 ms, les premiers
//  échanges qui suivent ne sont acquittés par AUCUN module (ni l'écran,
//  ni le MPU) pendant environ 1 ms, puis tout redevient normal.
//    - silence de 0 à 2 ms : aucun échec ;
//    - silence de 10 ms à 1 s : 3 à 9 échanges refusés à 400 kHz.
//  Mesures faites : bus au repos parfaitement à 1 (aucun module ne parle
//  tout seul), bits d'adresse exacts sur le fil, même défaut avec un I2C
//  logiciel (le contrôleur de l'ESP32 n'y est pour rien), même défaut
//  que le processeur dorme ou non. La cause était donc matérielle.
//
//  CAUSE TROUVÉE (20/12/2026) : les barrettes des deux GY-302 (BH1750)
//  n'étaient pas soudées. Un module mal alimenté, relié au bus par ses
//  seules broches SDA/SCL, perturbait tous les échanges. Après soudure :
//  0 échange raté, même après 300 ms de silence, et 0 erreur sur 1 466
//  lectures des BH1750. Le réveil ci-dessous est gardé comme filet de
//  sécurité (il ne coûte presque rien sur un bus sain) ; le compteur
//  « i2c N » doit maintenant rester à 0.
//
//  Conséquence sans ce fichier : la bibliothèque du MPU réessaie 5 fois
//  avec 10 ms de pause entre les essais... chaque essai tombe dans la
//  zone d'échec : « MPU6050 introuvable » à chaque démarrage.
//
//  Ce que fait ce fichier : avant un échange qui suit un silence, on
//  « réveille » le bus en appelant l'adresse d'un module présent (appel
//  vide, sans aucune donnée : le module ne fait rien) jusqu'à ce qu'il
//  réponde. Coût : ~0,1 ms si le bus est déjà actif, ~1 ms après un
//  silence. Les appels ratés sont COMPTÉS (busI2C::echecs) et affichés
//  chaque seconde sur le moniteur : le défaut reste visible. Une fois la
//  cause matérielle corrigée, ce compteur doit rester à 0.
// =====================================================================
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "config.h"

namespace busI2C {
  inline uint32_t echecs = 0;          // appels ratés AVANT une réponse, depuis le démarrage
  constexpr int ESSAIS_MAX = 30;       // ~3 ms au plus : largement plus que la zone d'échec
}

// Appelle `adresse` jusqu'à ce qu'elle réponde. Renvoie le nombre
// d'appels ratés avant la réponse, ou -1 si elle n'a jamais répondu
// (module absent : inutile d'insister). Seuls les ratés suivis d'une
// réponse sont comptés : un module absent ne fausse pas le compteur.
inline int busI2CReveiller(uint8_t adresse) {
  for (int k = 0; k < busI2C::ESSAIS_MAX; k++) {
    Wire.beginTransmission(adresse);
    if (Wire.endTransmission() == 0) {
      busI2C::echecs += k;
      return k;
    }
  }
  return -1;
}
