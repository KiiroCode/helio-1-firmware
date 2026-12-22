// =====================================================================
//  journal.h — Journal des événements et mémoire non volatile
// ---------------------------------------------------------------------
//  HELIO-1 note les événements importants (démarrage, safe mode,
//  ouverture du boîtier, commande refusée...) dans un journal.
//  Ce journal est sauvegardé dans la mémoire NVS de l'ESP32 (une petite
//  zone de la flash prévue pour ça) grâce à la bibliothèque Preferences :
//  il survit donc aux coupures d'alimentation. C'est ce qui permet de
//  « détecter » une coupure : on la voit au redémarrage suivant.
//
//  Il n'y a pas d'horloge réelle dans HELIO-1. Un événement est donc
//  daté par (numéro de démarrage, secondes depuis ce démarrage).
//
//  Le journal est circulaire : 16 cases, la plus ancienne est écrasée
//  quand il est plein.
// =====================================================================
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "config.h"
#include "etat.h"

// Codes d'événements. La station sol connaît la même liste pour les
// afficher en clair. NE PAS changer les numéros existants (les journaux
// déjà enregistrés deviendraient faux) : ajouter à la fin.
enum class Evt : uint8_t {
  DEMARRAGE         = 1,  // détail = cause du reset (esp_reset_reason)
  DEPLOIEMENT_FINI  = 2,
  SAFE_ENTREE       = 3,  // détail = drapeaux Cause::
  SAFE_SORTIE       = 4,  // détail : 0 = ordre de la station sol, 1 = moniteur série (essais)
  COUVERCLE_OUVERT  = 5,
  COUVERCLE_FERME   = 6,
  APPAIRAGE_OUVERT  = 7,
  APPAIRAGE_REUSSI  = 8,
  APPAIRAGE_REFUSE  = 9,  // détail : 1 = hors fenêtre, 2 = trop d'appareils, 3 = non authentifié
  COMMANDE_OK       = 10, // détail = code de la commande
  COMMANDE_REFUSEE  = 11, // détail = code de la commande (+ bits REFUS_CAPTEUR_ABSENT, voir plus bas)
  COMMANDE_REJOUEE  = 12, // compteur déjà utilisé : tentative de rejeu
  CLES_EFFACEES     = 13, // appairages effacés (ouverture du boîtier)
  RESET_USINE       = 14,
  BATTERIE_FAIBLE   = 15,
  TENSION_ANORMALE  = 16,
  MODE_POINTAGE     = 17  // détail = 0 lumière, 1 soleil virtuel
};

// Détail de COMMANDE_REFUSEE quand le refus vient d'un capteur de lumière
// absent (Nouveau balayage, Mode lumière). Les codes de commande vont de
// 1 à 5 et n'occupent que les bits 0 à 4 : on se sert des 3 bits du haut,
// sans rien changer à la taille du journal.
//   bit 7       : refus pour capteur absent
//   bit 5 / 6   : panneau 1 / panneau 2 concerné
//   bits 0 à 4  : code de la commande
// Exemple : 0x80 | 0x40 | 5 = 0xC5 -> « Balayage refusé, panneau 2 sans capteur ».
constexpr uint8_t REFUS_CAPTEUR_ABSENT = 0x80;
constexpr uint8_t REFUS_PANNEAU_DECALAGE = 5;   // bit 0 des panneaux -> bit 5 du détail

// Une entrée du journal. __attribute__((packed)) interdit au compilateur
// d'ajouter des octets de remplissage : la structure fait exactement
// 8 octets, et la station sol peut la relire octet par octet.
struct __attribute__((packed)) Entree {
  uint16_t demarrage; // numéro du démarrage pendant lequel c'est arrivé
  uint32_t secondes;  // secondes écoulées depuis ce démarrage
  uint8_t  code;      // un Evt
  uint8_t  detail;    // information complémentaire selon le code
};

constexpr uint8_t TAILLE_JOURNAL = 16;

// Données du journal : 16 entrées + l'index de la prochaine case à écrire.
// Le tout est envoyé tel quel à la station sol (16 × 8 + 1 = 129 octets).
struct __attribute__((packed)) Journal {
  uint8_t prochaine = 0;
  Entree  entrees[TAILLE_JOURNAL];
};

inline Preferences prefs;   // accès à la mémoire non volatile
inline Journal journal;      // copie en RAM du journal
inline uint8_t safeSauve = 0; // causes de safe mode actuellement écrites en flash

// ---------------------------------------------------------------------
//  Verrou du journal et de la mémoire
// ---------------------------------------------------------------------
//  Les rappels Bluetooth (liaison.h) tournent dans une AUTRE tâche que
//  loop(), plus prioritaire : ils peuvent l'interrompre à tout moment,
//  même au milieu de journaliser(). Si les deux écrivent en même temps,
//  une entrée du journal est écrasée ou à moitié écrite (on pourrait
//  perdre la trace d'une ouverture du boîtier, par exemple).
//  Le verrou (un « mutex » FreeRTOS) garantit qu'une seule tâche à la
//  fois touche au journal, aux compteurs en flash et à la commande reçue.
//
//  Utilisation : `Verrou v;` au début d'un bloc { }. Le verrou est pris
//  là, et rendu automatiquement à la fin du bloc (même après un return).
//  Ne jamais appeler une fonction qui prend le verrou en le tenant déjà :
//  la tâche s'attendrait elle-même pour toujours.
inline SemaphoreHandle_t verrouMemoire = nullptr;

struct Verrou {
  Verrou()  { xSemaphoreTake(verrouMemoire, portMAX_DELAY); }
  ~Verrou() { xSemaphoreGive(verrouMemoire); }
};

// Ouvre l'espace de stockage "cubesat" (ancien nom du projet, gardé exprès : le changer
// ferait oublier le journal, le compteur anti-rejeu et le safe mode mémorisé) et recharge ce qui y était.
inline void journalDemarrer() {
  verrouMemoire = xSemaphoreCreateMutex();  // avant tout journaliser()
  prefs.begin("cubesat", false);  // false = lecture ET écriture

  // Compteur de démarrages : +1 à chaque mise sous tension ou reset.
  etat.nbDemarrages = prefs.getUShort("boots", 0) + 1;
  prefs.putUShort("boots", etat.nbDemarrages);

  // Dernier compteur de commande accepté (protection anti-rejeu).
  etat.dernierCompteur = prefs.getUShort("cpt", 0);

  // Causes de safe mode encore en cours au moment de la coupure. Sans
  // cela, il suffisait de débrancher HELIO-1 pour sortir du safe mode
  // sans passer par la station sol.
  safeSauve = prefs.getUChar("safe", 0);
  etat.causesSafe = safeSauve;
  if (safeSauve) LOG("[journal] safe mode en cours avant la coupure (causes 0x%02X)\n", safeSauve);

  // Le journal est stocké comme un bloc d'octets ("blob").
  journal = Journal{};   // remet tout à zéro avant de relire la flash
  prefs.getBytes("log", &journal, sizeof(journal));
  if (journal.prochaine >= TAILLE_JOURNAL) journal.prochaine = 0; // garde-fou
}

// Ajoute un événement et le sauvegarde tout de suite en flash.
inline void journaliser(Evt code, uint8_t detail = 0) {
  Verrou v;
  Entree& e = journal.entrees[journal.prochaine];
  e.demarrage = etat.nbDemarrages;
  e.secondes  = millis() / 1000;
  e.code      = static_cast<uint8_t>(code);
  e.detail    = detail;
  journal.prochaine = (journal.prochaine + 1) % TAILLE_JOURNAL;
  prefs.putBytes("log", &journal, sizeof(journal));
  LOG("[journal] evt=%u detail=%u\n", e.code, e.detail);
}

// Sauvegarde le compteur de la dernière commande acceptée.
inline void sauverCompteur(uint16_t c) {
  Verrou v;
  etat.dernierCompteur = c;
  prefs.putUShort("cpt", c);
}

// Sauvegarde les causes de safe mode (0 = plus en safe mode), pour
// qu'une coupure d'alimentation ne fasse pas sortir du safe mode.
inline void sauverSafe(uint8_t causes) {
  Verrou v;
  if (causes == safeSauve) return;   // déjà en flash : on n'use pas la mémoire pour rien
  safeSauve = causes;
  prefs.putUChar("safe", causes);
}

// Efface TOUT ce qu'HELIO-1 a mémorisé (reset usine).
inline void effacerMemoire() {
  Verrou v;
  prefs.clear();
  safeSauve = 0;
  // La flash est vide, mais la copie du journal en RAM contient encore
  // l'ancien historique : le prochain journaliser() la réécrirait en
  // entier dans la flash. On la remet donc à zéro elle aussi.
  journal = Journal{};
}
