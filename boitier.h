// =====================================================================
//  boitier.h — Bouton du couvercle et bouton BOOT
// ---------------------------------------------------------------------
//  Deux entrées « boutons » :
//
//  1) Le bouton du couvercle (GPIO1). Couvercle fermé = le couvercle
//     appuie sur le bouton = la broche est reliée à la masse = LOW.
//     Couvercle ouvert = bouton relâché = la résistance de tirage interne
//     ramène la broche à HIGH. Si quelqu'un coupe le fil, la broche passe
//     aussi à HIGH : une coupure du fil déclenche l'alarme (« sûr par
//     défaut »).
//
//  2) Le bouton BOOT de la carte (GPIO9), qu'on réutilise une fois le
//     programme lancé :
//       - appui court (< 1 s)    -> ouvre la fenêtre d'appairage ;
//       - appui très long (10 s) -> arme le reset usine.
//     Attention : maintenir BOOT PENDANT la mise sous tension fait
//     démarrer la puce en mode téléchargement. Le reset usine se fait
//     donc pendant que le programme tourne.
//
//  Un bouton mécanique « rebondit » : pendant quelques millisecondes il
//  oscille entre ouvert et fermé. On ignore les changements qui ne
//  durent pas au moins 50 ms (anti-rebond).
// =====================================================================
#pragma once
#include <Arduino.h>
#include "config.h"
#include "etat.h"

// Ce que le bouton BOOT a produit depuis le dernier appel.
enum class ActionBoot : uint8_t { AUCUNE, APPUI_COURT, APPUI_RESET };

namespace boitier {
  // Couvercle
  inline bool     couvercleLu = false;       // dernière lecture brute
  inline uint32_t couvercleDepuis = 0;       // depuis quand cette lecture est stable

  // Bouton BOOT
  inline bool     bootAppuye = false;
  inline uint32_t bootDebutAppui = 0;
  inline bool     bootResetSignale = false;  // pour ne signaler le reset qu'une fois par appui
}

inline void boitierDemarrer() {
  pinMode(PIN_COUVERCLE, INPUT_PULLUP);
  pinMode(PIN_BOUTON_BOOT, INPUT_PULLUP);
  // État de départ : on ne se fie pas à une seule lecture (un rebond au
  // démarrage effacerait les clés pour rien). « Ouvert » seulement si
  // 10 lectures sur 50 ms le disent toutes. Si le couvercle est en train
  // de bouger, on part de « fermé » et l'anti-rebond de loop() verra
  // l'ouverture comme une transition normale.
  bool ouvert = true;
  for (int i = 0; i < 10; i++) {
    if (digitalRead(PIN_COUVERCLE) == LOW) ouvert = false;
    delay(5);                                    // setup() seulement : pas dans loop()
  }
  etat.couvercleOuvert = ouvert;
  boitier::couvercleLu = etat.couvercleOuvert;
  boitier::couvercleDepuis = millis();
}

// Met à jour etat.couvercleOuvert avec anti-rebond.
// Renvoie true au moment précis où le couvercle vient de s'ouvrir.
inline bool couvercleSurveiller() {
  bool lu = digitalRead(PIN_COUVERCLE) == HIGH;
  uint32_t maintenant = millis();
  if (lu != boitier::couvercleLu) {          // la lecture vient de changer :
    boitier::couvercleLu = lu;               // on note quand,
    boitier::couvercleDepuis = maintenant;   // et on attend qu'elle se stabilise
    return false;
  }
  bool stable = maintenant - boitier::couvercleDepuis > 50;
  if (stable && lu != etat.couvercleOuvert) {
    etat.couvercleOuvert = lu;
    return lu;  // true seulement pour la transition fermé -> ouvert
  }
  return false;
}

// Analyse le bouton BOOT. À appeler à chaque tour de loop().
inline ActionBoot boutonBootSurveiller() {
  bool appuye = digitalRead(PIN_BOUTON_BOOT) == LOW;
  uint32_t maintenant = millis();

  if (appuye && !boitier::bootAppuye) {          // début d'un appui
    boitier::bootAppuye = true;
    boitier::bootDebutAppui = maintenant;
    boitier::bootResetSignale = false;
    return ActionBoot::AUCUNE;
  }

  if (appuye && boitier::bootAppuye) {           // appui en cours
    uint32_t duree = maintenant - boitier::bootDebutAppui;
    if (duree >= APPUI_RESET_MS && !boitier::bootResetSignale) {
      boitier::bootResetSignale = true;          // on prévient une seule fois
      return ActionBoot::APPUI_RESET;
    }
    return ActionBoot::AUCUNE;
  }

  if (!appuye && boitier::bootAppuye) {          // fin de l'appui
    boitier::bootAppuye = false;
    uint32_t duree = maintenant - boitier::bootDebutAppui;
    if (duree > 50 && duree < APPUI_COURT_MAX_MS) return ActionBoot::APPUI_COURT;
  }
  return ActionBoot::AUCUNE;
}
