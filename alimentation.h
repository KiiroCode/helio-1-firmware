// =====================================================================
//  alimentation.h — Mesure de la tension de la batterie
// ---------------------------------------------------------------------
//  La batterie (3,0 à 4,2 V) est trop haute pour l'entrée analogique de
//  l'ESP32. Un pont diviseur 100 kΩ / 100 kΩ divise la tension par 2 :
//  la broche GPIO4 voit 1,5 à 2,1 V, ce que l'ESP32 sait mesurer.
//
//  analogReadMilliVolts() (fournie par le paquet esp32) renvoie
//  directement des millivolts, en utilisant l'étalonnage d'usine de la
//  puce. On fait la moyenne de 16 mesures pour lisser le bruit, puis on
//  multiplie par 2 pour retrouver la tension réelle de la batterie.
// =====================================================================
#pragma once
#include <Arduino.h>
#include "config.h"
#include "etat.h"

inline void alimentationDemarrer() {
  pinMode(PIN_VBAT, INPUT);
  // Pas de réglage supplémentaire : par défaut, le paquet esp32 utilise
  // l'atténuation maximale de l'ADC, qui permet de mesurer jusqu'à
  // environ 2,5 V sur la broche. Notre maximum est 2,1 V : ça passe.
}

// Met à jour etat.vbat_mV. Appelée environ une fois par seconde.
inline void alimentationMesurer() {
  uint32_t somme = 0;
  for (int i = 0; i < 16; i++) somme += analogReadMilliVolts(PIN_VBAT);
  etat.vbat_mV = static_cast<uint16_t>((somme / 16) * PONT_DIVISEUR);
}

// Vrai si la batterie est trop faible pour continuer normalement.
inline bool batterieFaible() {
  return etat.vbat_mV > 0 && etat.vbat_mV < VBAT_FAIBLE_MV;
}

// Vrai si la tension n'a pas de sens pour une LiPo 1S : fil coupé,
// pont mal soudé, ou alimentation injectée par quelqu'un d'autre.
inline bool tensionAnormale() {
  return etat.vbat_mV < VBAT_MIN_PLAUSIBLE_MV || etat.vbat_mV > VBAT_MAX_PLAUSIBLE_MV;
}
