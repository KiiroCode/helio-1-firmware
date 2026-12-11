// =====================================================================
//  etat.h — L'état partagé du CubeSat
// ---------------------------------------------------------------------
//  Tous les modules (écran, Bluetooth, panneaux...) ont besoin de savoir
//  dans quel mode est le CubeSat, ce que mesurent les capteurs, etc.
//  Plutôt que de passer ces informations de fonction en fonction, on les
//  range dans UNE structure globale : `etat`.
//
//  Règle de lecture du code : chaque module MET À JOUR ses propres champs
//  (le module attitude écrit roulis/tangage, le module alimentation écrit
//  vbat_mV...) et LIT les champs des autres.
// =====================================================================
#pragma once
#include <Arduino.h>

// Les modes de fonctionnement (voir le tableau « Comment il fonctionne »
// du dossier). Le CubeSat est toujours dans UN seul de ces modes.
enum class Mode : uint8_t {
  DEMARRAGE = 0,  // écran de démarrage, vérifications
  DEPLOIEMENT = 1,// les panneaux s'ouvrent l'un après l'autre
  NOMINAL = 2,    // fonctionnement normal : suivi de la lumière
  REPLIE = 3,     // panneaux repliés sur ordre de la station sol
  SAFE = 4        // anomalie : panneaux repliés, balise, attente du sol
};

// Pourquoi le CubeSat est passé en safe mode. Ce sont des « drapeaux » :
// plusieurs causes peuvent être vraies en même temps, chacune occupe un
// bit d'un octet (1, 2, 4, 8...). On les combine avec | et on teste avec &.
namespace Cause {
  constexpr uint8_t ROTATION   = 1 << 0;  // rotation incontrôlée
  constexpr uint8_t BATTERIE   = 1 << 1;  // batterie faible
  constexpr uint8_t COUVERCLE  = 1 << 2;  // boîtier ouvert
  constexpr uint8_t TENSION    = 1 << 3;  // tension mesurée anormale
  constexpr uint8_t DEMARRAGE  = 1 << 4;  // redémarrage après un plantage
}

// Mode de pointage des panneaux, choisi depuis la station sol.
enum class Pointage : uint8_t {
  LUMIERE = 0,        // suivre la lampe (avec le soleil virtuel en secours)
  SOLEIL_VIRTUEL = 1  // ignorer la lumière, compenser seulement l'inclinaison
};

struct EtatCubeSat {
  Mode     mode = Mode::DEMARRAGE;
  uint8_t  causesSafe = 0;        // drapeaux Cause:: actifs au moment de l'entrée en safe mode
  Pointage pointage = Pointage::LUMIERE;

  // Attitude, mise à jour par attitude.h
  float roulis = 0;               // degrés, + quand le cube penche vers la droite
  float tangage = 0;              // degrés, + quand le cube penche vers l'avant
  float rotationDegS = 0;         // vitesse de rotation totale mesurée par le gyroscope
  bool  retourne = false;         // vrai si le cube est à l'envers (sert au reset usine)

  // Lumière et panneaux, mis à jour par panneaux.h
  float   lux[2] = {0, 0};        // lumière reçue par chaque panneau
  uint8_t angleServo[2] = {0, 0}; // angle actuel de chaque servo
  bool    suitLumiere[2] = {false, false}; // vrai si le panneau suit une vraie lumière

  // Alimentation, mise à jour par alimentation.h
  uint16_t vbat_mV = 0;

  // Boîtier
  bool couvercleOuvert = false;

  // Bluetooth, mis à jour par liaison.h
  bool     fenetreAppairage = false; // fenêtre de 60 s ouverte ?
  bool     appairageDemande = false; // un appareil attend un code : l'écran demande d'appuyer sur BOOT
  uint32_t codeAppairage = 0;        // code à 6 chiffres affiché pendant la fenêtre
  uint32_t finFenetreMs = 0;         // quand la fenêtre se referme (millis)
  bool     stationConnectee = false;   // un appareil est connecté (pas forcément de confiance)
  bool     stationAuthentifiee = false;// ...et sa liaison est chiffrée ET authentifiée

  // Compteurs persistants (gardés en mémoire non volatile)
  uint16_t nbDemarrages = 0;
  uint16_t dernierCompteur = 0;      // compteur de la dernière commande acceptée (anti-rejeu)
  uint8_t  causeReset = 0;           // valeur de esp_reset_reason() au démarrage
};

// La variable globale elle-même. « inline » permet de la déclarer dans
// un .h inclus par plusieurs fichiers sans créer de doublon.
inline EtatCubeSat etat;

// Petit utilitaire : nom lisible d'un mode, pour l'écran et les logs.
inline const char* nomMode(Mode m) {
  switch (m) {
    case Mode::DEMARRAGE:   return "DEMARRAGE";
    case Mode::DEPLOIEMENT: return "DEPLOIEMENT";
    case Mode::NOMINAL:     return "NOMINAL";
    case Mode::REPLIE:      return "REPLIE";
    case Mode::SAFE:        return "SAFE MODE";
  }
  return "?";
}
