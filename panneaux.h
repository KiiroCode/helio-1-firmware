// =====================================================================
//  panneaux.h — Servos des panneaux et suivi de la lumière
// ---------------------------------------------------------------------
//  Chaque panneau = 1 servo (la charnière) + 1 capteur de lumière BH1750
//  collé sur le panneau.
//    panneau 0 : face gauche, compense le ROULIS,  capteur en 0x23
//    panneau 1 : face avant,  compense le TANGAGE, capteur en 0x5C
//
//  Ce fichier fait trois choses :
//
//  1) BOUGER LES SERVOS EN DOUCEUR, UN SEUL À LA FOIS
//     On ne donne jamais un grand saut d'angle au servo : on avance de
//     2° toutes les 20 ms vers « l'angle cible ». Et tant qu'un servo
//     n'a pas atteint sa cible, l'autre attend : les pics de courant des
//     deux moteurs ne s'additionnent jamais (le MT3608 ne tient pas).
//
//  2) CHERCHER LA LUMIÈRE (balayage)
//     Le panneau parcourt 30° -> 150° par pas de 10°. À chaque arrêt, il
//     attend que le servo soit stable, fait la moyenne de 3 mesures de
//     lumière, et retient l'angle le plus éclairé. Les deux panneaux
//     balaient l'un après l'autre, jamais en même temps.
//
//  3) SUIVRE LA LUMIÈRE (suivi fin), OU SE RABATTRE SUR LE SOLEIL VIRTUEL
//     Une fois l'angle trouvé, toutes les 1,5 s le panneau essaie +5° puis
//     -5° et garde la meilleure position. Si la lumière est trop faible
//     ou trop uniforme pour choisir (plafond d'une salle), le panneau
//     passe en « soleil virtuel » : il reste horizontal en compensant
//     l'inclinaison mesurée par le MPU.
// =====================================================================
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <ESP32Servo.h>
#include <BH1750.h>
#include "config.h"
#include "etat.h"

// Où en est un panneau dans la recherche de lumière.
enum class Phase : uint8_t {
  REPOS,           // ne cherche rien (panneaux repliés, safe mode...)
  ATTENTE_TOUR,    // veut balayer, attend que l'autre panneau ait fini
  BALAYAGE,        // parcourt sa plage et mesure
  SUIVI,           // a trouvé la lumière, fait du suivi fin
  SOLEIL_VIRTUEL   // pas de lumière exploitable : compense l'inclinaison
};

// Étapes du suivi fin.
enum class Ajust : uint8_t { AUCUN, ESSAI_PLUS, ESSAI_MOINS };

struct Panneau {
  Servo    servo;
  uint8_t  broche;
  BH1750   capteur;
  uint8_t  adresse;
  bool     capteurOk = false;

  int      cible = ANGLE_REPLIE;     // angle vers lequel le servo se dirige
  Phase    phase = Phase::REPOS;

  // --- balayage ---
  int      angleEssai = ANGLE_SUIVI_MIN;
  int      meilleurAngle = ANGLE_DEPLOYE;
  float    meilleurLux = 0;
  float    pireLux = 0;
  float    sommeMesures = 0;
  int      nbMesures = 0;
  uint32_t prochaineAction = 0;      // instant (millis) de la prochaine étape

  // --- suivi fin ---
  float    luxReference = 0;         // lumière à la position retenue
  int      angleReference = ANGLE_DEPLOYE;
  Ajust    ajust = Ajust::AUCUN;
  uint32_t prochainAjustement = 0;
  float    roulisVerrou = 0, tangageVerrou = 0; // attitude au moment du verrouillage

  // --- soleil virtuel ---
  float    luxRepli = 0;             // lumière au moment du repli (détecte une lampe qu'on allume)
  uint32_t prochainNouvelEssai = 0;
};

namespace panneaux {
  inline Panneau p[2];
  inline int      enBalayage = -1;        // quel panneau balaie (-1 : aucun)
  inline uint32_t prochainPasServo = 0;
}

// ---------------------------------------------------------------------
//  Démarrage
// ---------------------------------------------------------------------
inline void panneauxDemarrer() {
  // ESP32Servo a besoin qu'on lui réserve des « timers » matériels pour
  // générer les signaux PWM. On en réserve deux pour les deux servos.
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);

  panneaux::p[0].broche = PIN_SERVO_1;  panneaux::p[0].adresse = ADDR_LUMIERE_1;
  panneaux::p[1].broche = PIN_SERVO_2;  panneaux::p[1].adresse = ADDR_LUMIERE_2;

  for (int i = 0; i < 2; i++) {
    Panneau& pn = panneaux::p[i];
    pn.servo.setPeriodHertz(50);                               // signal servo standard : 50 Hz
    pn.servo.attach(pn.broche, SERVO_PULSE_MIN_US, SERVO_PULSE_MAX_US);
    pn.servo.write(ANGLE_REPLIE);                              // on part replié
    etat.angleServo[i] = ANGLE_REPLIE;
    pn.cible = ANGLE_REPLIE;

    // Mesure continue haute résolution : une nouvelle valeur ~toutes les 120 ms.
    pn.capteurOk = pn.capteur.begin(BH1750::CONTINUOUS_HIGH_RES_MODE, pn.adresse, &Wire);
    LOG("[panneaux] capteur %d (0x%02X) : %s\n", i, pn.adresse, pn.capteurOk ? "OK" : "ABSENT");
  }
}

// ---------------------------------------------------------------------
//  1) Mouvement des servos
// ---------------------------------------------------------------------
inline bool servoArrive(int i) {
  return etat.angleServo[i] == panneaux::p[i].cible;
}

// Fixe une nouvelle cible en ignorant les tout petits changements (< 3°)
// qui feraient trembler le servo en permanence.
inline void viser(int i, int angle, bool forcer = false) {
  if (forcer || abs(angle - panneaux::p[i].cible) >= 3) panneaux::p[i].cible = angle;
}

// Fait avancer d'un pas le premier servo qui n'est pas arrivé.
inline void servosAvancer() {
  if (millis() < panneaux::prochainPasServo) return;
  panneaux::prochainPasServo = millis() + SERVO_PERIODE_MS;

  for (int i = 0; i < 2; i++) {
    if (servoArrive(i)) continue;
    int a = etat.angleServo[i];
    int c = panneaux::p[i].cible;
    if (abs(c - a) <= SERVO_PAS_DEG) a = c;
    else a += (c > a) ? SERVO_PAS_DEG : -SERVO_PAS_DEG;
    etat.angleServo[i] = a;
    panneaux::p[i].servo.write(a);
    return;   // UN SEUL servo bouge par pas : l'autre attendra son tour
  }
}

inline bool servosTousArrives() { return servoArrive(0) && servoArrive(1); }

// Ordres simples utilisés par le programme principal.
inline void panneauxReplier() {
  for (int i = 0; i < 2; i++) {
    panneaux::p[i].phase = Phase::REPOS;
    viser(i, ANGLE_REPLIE, true);
  }
  panneaux::enBalayage = -1;
}

inline void panneauxDeployer() {
  for (int i = 0; i < 2; i++) {
    panneaux::p[i].phase = Phase::REPOS;
    viser(i, ANGLE_DEPLOYE, true);
  }
  panneaux::enBalayage = -1;
}

// Demande un nouveau balayage pour les deux panneaux (commande du sol,
// changement de mode, fin du déploiement...).
inline void panneauxRelancerBalayage() {
  for (int i = 0; i < 2; i++) panneaux::p[i].phase = Phase::ATTENTE_TOUR;
  panneaux::enBalayage = -1;
}

// ---------------------------------------------------------------------
//  Lecture de la lumière
// ---------------------------------------------------------------------
inline void lumieresLire() {
  for (int i = 0; i < 2; i++) {
    if (!panneaux::p[i].capteurOk) { etat.lux[i] = 0; continue; }
    float l = panneaux::p[i].capteur.readLightLevel();  // valeur négative = erreur
    if (l >= 0) etat.lux[i] = l;
  }
}

// ---------------------------------------------------------------------
//  Soleil virtuel : angle qui garde le panneau horizontal
// ---------------------------------------------------------------------
//  Si le cube penche de 20° à droite, le panneau gauche doit tourner de
//  20° dans l'autre sens pour rester horizontal : angle = 90° - 20°.
inline int angleSoleilVirtuel(int i) {
  float inclinaison = (i == 0) ? SENS_ROULIS * etat.roulis : SENS_TANGAGE * etat.tangage;
  int a = ANGLE_DEPLOYE - static_cast<int>(lroundf(inclinaison));
  return constrain(a, ANGLE_SUIVI_MIN, ANGLE_SUIVI_MAX);
}

inline void passerEnSoleilVirtuel(int i) {
  Panneau& pn = panneaux::p[i];
  pn.phase = Phase::SOLEIL_VIRTUEL;
  pn.luxRepli = etat.lux[i];
  pn.prochainNouvelEssai = millis() + 30000;  // on retentera un balayage dans 30 s
  etat.suitLumiere[i] = false;
  LOG("[panneaux] %d -> soleil virtuel\n", i);
}

// ---------------------------------------------------------------------
//  2) Balayage d'un panneau
// ---------------------------------------------------------------------
inline void balayageCommencer(int i) {
  Panneau& pn = panneaux::p[i];
  panneaux::enBalayage = i;
  pn.phase = Phase::BALAYAGE;
  pn.angleEssai = ANGLE_SUIVI_MIN;
  pn.meilleurLux = -1;
  pn.pireLux = 1e9;
  pn.sommeMesures = 0;
  pn.nbMesures = 0;
  pn.prochaineAction = 0;
  viser(i, pn.angleEssai, true);
  LOG("[panneaux] %d : debut du balayage\n", i);
}

inline void balayageFinir(int i) {
  Panneau& pn = panneaux::p[i];
  panneaux::enBalayage = -1;

  // La lumière est-elle exploitable ?
  //  - assez forte (sinon : obscurité) ;
  //  - assez différente d'un angle à l'autre (sinon : lumière diffuse,
  //    comme le plafond d'une salle, impossible de choisir un angle).
  bool assezForte = pn.meilleurLux >= LUX_MIN_UTILE;
  bool assezContrastee = (pn.meilleurLux - pn.pireLux) >= ECART_MIN_RELATIF * pn.meilleurLux;

  if (assezForte && assezContrastee) {
    pn.phase = Phase::SUIVI;
    pn.angleReference = pn.meilleurAngle;
    pn.luxReference = pn.meilleurLux;
    pn.ajust = Ajust::AUCUN;
    pn.prochainAjustement = millis() + AJUSTEMENT_PERIODE_MS;
    pn.roulisVerrou = etat.roulis;
    pn.tangageVerrou = etat.tangage;
    etat.suitLumiere[i] = true;
    viser(i, pn.meilleurAngle, true);
    LOG("[panneaux] %d : lumiere trouvee a %d deg (%.0f lux)\n", i, pn.meilleurAngle, pn.meilleurLux);
  } else {
    passerEnSoleilVirtuel(i);
  }
}

inline void balayageAvancer(int i) {
  Panneau& pn = panneaux::p[i];
  if (!servoArrive(i)) return;                       // le servo roule encore

  uint32_t maintenant = millis();
  if (pn.prochaineAction == 0) {                     // il vient d'arriver :
    pn.prochaineAction = maintenant + BALAYAGE_ATTENTE_MS;  // on le laisse se stabiliser
    return;
  }
  if (maintenant < pn.prochaineAction) return;

  // Une mesure de plus à cette position (une toutes les 130 ms, le
  // temps que le capteur en produise une nouvelle).
  pn.sommeMesures += etat.lux[i];
  pn.nbMesures++;
  pn.prochaineAction = maintenant + 130;
  if (pn.nbMesures < MESURES_PAR_POSITION) return;

  // Assez de mesures : on retient la moyenne pour cet angle.
  float moyenne = pn.sommeMesures / pn.nbMesures;
  if (moyenne > pn.meilleurLux) { pn.meilleurLux = moyenne; pn.meilleurAngle = pn.angleEssai; }
  if (moyenne < pn.pireLux)     { pn.pireLux = moyenne; }
  pn.sommeMesures = 0;
  pn.nbMesures = 0;
  pn.prochaineAction = 0;

  // Position suivante, ou fin du balayage.
  pn.angleEssai += BALAYAGE_PAS_DEG;
  if (pn.angleEssai > ANGLE_SUIVI_MAX) balayageFinir(i);
  else viser(i, pn.angleEssai, true);
}

// ---------------------------------------------------------------------
//  3) Suivi fin d'un panneau verrouillé sur la lumière
// ---------------------------------------------------------------------
inline void suiviAvancer(int i) {
  Panneau& pn = panneaux::p[i];
  uint32_t maintenant = millis();

  // a) Faut-il tout recommencer ?
  float bougeRoulis  = fabsf(etat.roulis  - pn.roulisVerrou);
  float bougeTangage = fabsf(etat.tangage - pn.tangageVerrou);
  bool cubeDeplace   = bougeRoulis > MOUVEMENT_DEG || bougeTangage > MOUVEMENT_DEG;
  bool lumiereChute  = pn.ajust == Ajust::AUCUN && servoArrive(i)
                       && etat.lux[i] < (1 - CHUTE_RELATIVE) * pn.luxReference;
  if (cubeDeplace || lumiereChute) {
    LOG("[panneaux] %d : %s, nouveau balayage\n", i, cubeDeplace ? "cube deplace" : "lumiere perdue");
    pn.phase = Phase::ATTENTE_TOUR;
    etat.suitLumiere[i] = false;
    return;
  }

  // b) Petit essai de +5° / -5° toutes les 1,5 s.
  if (!servoArrive(i)) return;
  switch (pn.ajust) {
    case Ajust::AUCUN:
      if (maintenant < pn.prochainAjustement) return;
      pn.luxReference = etat.lux[i];                 // lumière actuelle = référence
      pn.ajust = Ajust::ESSAI_PLUS;
      viser(i, constrain(pn.angleReference + AJUSTEMENT_DEG, ANGLE_SUIVI_MIN, ANGLE_SUIVI_MAX), true);
      pn.prochaineAction = maintenant + BALAYAGE_ATTENTE_MS + 150;
      return;

    case Ajust::ESSAI_PLUS:
      if (maintenant < pn.prochaineAction) return;
      if (etat.lux[i] > pn.luxReference * 1.05f) {   // mieux d'au moins 5 % : on garde
        pn.angleReference = pn.cible;
        pn.luxReference = etat.lux[i];
        pn.ajust = Ajust::AUCUN;
        pn.prochainAjustement = maintenant + AJUSTEMENT_PERIODE_MS;
        return;
      }
      pn.ajust = Ajust::ESSAI_MOINS;                 // sinon on essaie de l'autre côté
      viser(i, constrain(pn.angleReference - AJUSTEMENT_DEG, ANGLE_SUIVI_MIN, ANGLE_SUIVI_MAX), true);
      pn.prochaineAction = maintenant + BALAYAGE_ATTENTE_MS + 300;
      return;

    case Ajust::ESSAI_MOINS:
      if (maintenant < pn.prochaineAction) return;
      if (etat.lux[i] > pn.luxReference * 1.05f) {
        pn.angleReference = pn.cible;
        pn.luxReference = etat.lux[i];
      } else {
        viser(i, pn.angleReference, true);           // aucun essai meilleur : on revient
      }
      pn.ajust = Ajust::AUCUN;
      pn.prochainAjustement = maintenant + AJUSTEMENT_PERIODE_MS;
      return;
  }
}

// ---------------------------------------------------------------------
//  Boucle principale des panneaux en mode NOMINAL
// ---------------------------------------------------------------------
inline void panneauxPiloter() {
  for (int i = 0; i < 2; i++) {
    Panneau& pn = panneaux::p[i];

    // Mode « soleil virtuel » imposé par la station sol, ou capteur absent.
    if (etat.pointage == Pointage::SOLEIL_VIRTUEL || !pn.capteurOk) {
      if (pn.phase != Phase::SOLEIL_VIRTUEL) passerEnSoleilVirtuel(i);
      viser(i, angleSoleilVirtuel(i));
      continue;
    }

    switch (pn.phase) {
      case Phase::REPOS:
        pn.phase = Phase::ATTENTE_TOUR;
        break;

      case Phase::ATTENTE_TOUR:
        if (panneaux::enBalayage == -1) balayageCommencer(i);  // à nous de balayer
        break;

      case Phase::BALAYAGE:
        balayageAvancer(i);
        break;

      case Phase::SUIVI:
        if (panneaux::enBalayage == -1) suiviAvancer(i);  // pas de suivi fin pendant le balayage de l'autre
        break;

      case Phase::SOLEIL_VIRTUEL:
        viser(i, angleSoleilVirtuel(i));
        // Une lampe vient de s'allumer (lumière x2), ou c'est l'heure de
        // réessayer : on refait un balayage.
        if (etat.lux[i] > 2 * pn.luxRepli + LUX_MIN_UTILE || millis() > pn.prochainNouvelEssai) {
          pn.phase = Phase::ATTENTE_TOUR;
        }
        break;
    }
  }
}
