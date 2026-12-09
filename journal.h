// =====================================================================
//  journal.h — Journal des événements et mémoire non volatile
// ---------------------------------------------------------------------
//  Le CubeSat note les événements importants (démarrage, safe mode,
//  ouverture du boîtier, commande refusée...) dans un journal.
//  Ce journal est sauvegardé dans la mémoire NVS de l'ESP32 (une petite
//  zone de la flash prévue pour ça) grâce à la bibliothèque Preferences :
//  il survit donc aux coupures d'alimentation. C'est ce qui permet de
//  « détecter » une coupure : on la voit au redémarrage suivant.
//
//  Il n'y a pas d'horloge réelle dans le CubeSat. Un événement est donc
//  daté par (numéro de démarrage, secondes depuis ce démarrage).
//
//  Le journal est circulaire : 16 cases, la plus ancienne est écrasée
//  quand il est plein.
// =====================================================================
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "config.h"
#include "etat.h"

// Codes d'événements. La station sol connaît la même liste pour les
// afficher en clair. NE PAS changer les numéros existants (les journaux
// déjà enregistrés deviendraient faux) : ajouter à la fin.
enum class Evt : uint8_t {
  DEMARRAGE         = 1,  // détail = cause du reset (esp_reset_reason)
  DEPLOIEMENT_FINI  = 2,
  SAFE_ENTREE       = 3,  // détail = drapeaux Cause::
  SAFE_SORTIE       = 4,
  COUVERCLE_OUVERT  = 5,
  COUVERCLE_FERME   = 6,
  APPAIRAGE_OUVERT  = 7,
  APPAIRAGE_REUSSI  = 8,
  APPAIRAGE_REFUSE  = 9,  // détail : 1 = hors fenêtre, 2 = trop d'appareils, 3 = non authentifié
  COMMANDE_OK       = 10, // détail = code de la commande
  COMMANDE_REFUSEE  = 11, // détail = code de la commande
  COMMANDE_REJOUEE  = 12, // compteur déjà utilisé : tentative de rejeu
  CLES_EFFACEES     = 13, // appairages effacés (ouverture du boîtier)
  RESET_USINE       = 14,
  BATTERIE_FAIBLE   = 15,
  TENSION_ANORMALE  = 16,
  MODE_POINTAGE     = 17  // détail = 0 lumière, 1 soleil virtuel
};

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

// Ouvre l'espace de stockage "cubesat" et recharge ce qui y était.
inline void journalDemarrer() {
  prefs.begin("cubesat", false);  // false = lecture ET écriture

  // Compteur de démarrages : +1 à chaque mise sous tension ou reset.
  etat.nbDemarrages = prefs.getUShort("boots", 0) + 1;
  prefs.putUShort("boots", etat.nbDemarrages);

  // Dernier compteur de commande accepté (protection anti-rejeu).
  etat.dernierCompteur = prefs.getUShort("cpt", 0);

  // Le journal est stocké comme un bloc d'octets ("blob").
  journal = Journal{};   // remet tout à zéro avant de relire la flash
  prefs.getBytes("log", &journal, sizeof(journal));
  if (journal.prochaine >= TAILLE_JOURNAL) journal.prochaine = 0; // garde-fou
}

// Ajoute un événement et le sauvegarde tout de suite en flash.
inline void journaliser(Evt code, uint8_t detail = 0) {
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
  etat.dernierCompteur = c;
  prefs.putUShort("cpt", c);
}

// Efface TOUT ce que le CubeSat a mémorisé (reset usine).
inline void effacerMemoire() {
  prefs.clear();
  // La flash est vide, mais la copie du journal en RAM contient encore
  // l'ancien historique : le prochain journaliser() la réécrirait en
  // entier dans la flash. On la remet donc à zéro elle aussi.
  journal = Journal{};
}
