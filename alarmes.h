// =====================================================================
//  alarmes.h — LED d'état et buzzer
// ---------------------------------------------------------------------
//  Signaux visuels et sonores, choisis selon le mode :
//    DEMARRAGE    : les deux LED allumées
//    DEPLOIEMENT  : LED verte qui clignote vite
//    NOMINAL      : LED verte fixe
//    REPLIE       : LED verte qui clignote lentement
//    SAFE         : LED rouge fixe + bip de balise toutes les 2 s
//                   (bips rapprochés si le boîtier est ouvert : alarme)
//    Appairage    : les deux LED clignotent ensemble pendant la fenêtre
//
//  Le buzzer est « passif » : il ne sonne que si on lui envoie un signal
//  qui oscille. On utilise le périphérique LEDC de l'ESP32 (le même qui
//  génère les signaux des servos) pour produire une note de 2700 Hz,
//  fréquence où ce type de buzzer est le plus fort.
//  Le buzzer a son propre canal LEDC (CANAL_LEDC_BUZZER, voir config.h),
//  pour ne jamais partager celui d'un servo.
//
//  Tout est « non bloquant » : on ne fait jamais delay(). À chaque tour,
//  on regarde l'heure (millis) et on décide si la LED doit être allumée.
// =====================================================================
#pragma once
#include <Arduino.h>
#include "config.h"
#include "etat.h"

namespace alarmes {
  constexpr uint32_t NOTE_HZ = 2700;
  inline bool buzzerActif = false;
  inline bool silence = false;   // pour couper la balise pendant les essais (voir moniteur série)
}

inline void alarmesDemarrer() {
  pinMode(PIN_LED_VERTE, OUTPUT);
  pinMode(PIN_LED_ROUGE, OUTPUT);
  // Associe la broche du buzzer à SON canal LEDC (API du paquet esp32 3.x).
  // On impose le canal au lieu de laisser ledcAttach() prendre le premier
  // libre (le 0), que ESP32Servo donnerait ensuite aussi au servo 1.
  ledcAttachChannel(PIN_BUZZER, alarmes::NOTE_HZ, 8, CANAL_LEDC_BUZZER);
  ledcWriteTone(PIN_BUZZER, 0);   // 0 Hz = silence
}

inline void buzzer(bool actif) {
  if (alarmes::silence) actif = false;
  if (actif == alarmes::buzzerActif) return;   // rien à changer
  alarmes::buzzerActif = actif;
  ledcWriteTone(PIN_BUZZER, actif ? alarmes::NOTE_HZ : 0);
}

// Renvoie true pendant `allume` ms au début de chaque période de `periode` ms.
inline bool clignote(uint32_t periode, uint32_t allume) {
  return (millis() % periode) < allume;
}

// À appeler à chaque tour de loop().
inline void alarmesMettreAJour() {
  bool verte = false, rouge = false, son = false;

  switch (etat.mode) {
    case Mode::DEMARRAGE:   verte = true; rouge = true; break;
    case Mode::DEPLOIEMENT: verte = clignote(250, 125); break;
    case Mode::NOMINAL:     verte = true; break;
    case Mode::REPLIE:      verte = clignote(1000, 100); break;
    case Mode::SAFE:
      rouge = true;
      if (etat.couvercleOuvert) son = clignote(500, 200);   // alarme d'intrusion
      else                      son = clignote(2000, 100);  // balise de détresse
      break;
  }

  // La fenêtre d'appairage prend le dessus sur l'affichage des LED.
  if (etat.fenetreAppairage) { verte = rouge = clignote(400, 200); }

  digitalWrite(PIN_LED_VERTE, verte ? HIGH : LOW);
  digitalWrite(PIN_LED_ROUGE, rouge ? HIGH : LOW);
  buzzer(son);
}
