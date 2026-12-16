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
//     Chaque servo a sa propre plage d'impulsion (SERVOx_US_MIN/MAX) et
//     peut être inversé (SERVOx_INVERSE) : voir impulsionPour().
//     Un servo arrivé à sa cible est DÉTACHÉ (plus de signal) au bout de
//     0,5 s, quelle que soit sa position : il ne force plus et ne
//     consomme presque plus.
//
//  1 bis) PROTÉGER LES SERVOS PENDANT LES ESSAIS SUR USB (voir config.h)
//     - BORNES : tout angle est ramené dans [SERVO_ANGLE_MIN ; MAX]
//       (60°–120°) par borner(), sur la cible ET sur l'impulsion.
//     - VERROU : au démarrage, aucun servo n'a le droit de recevoir une
//       impulsion. Une commande d'essai (t1, t2, l1, l2) en autorise UN
//       pendant quelques secondes (servosAutoriser), puis tout est coupé
//       (servosVerrouiller). « k » coupe tout immédiatement.
//       Un servo verrouillé bouge seulement « sur le papier » : son angle
//       (etat.angleServo) prend directement la valeur de sa cible.
//
//  2) CHERCHER LA LUMIÈRE (balayage)
//     Le panneau parcourt 30° -> 150° par pas de 10° (60° -> 120° tant
//     que les bornes de sécurité des essais sont actives). À chaque arrêt, il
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
#include "bus_i2c.h"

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

  // --- réglage du servo (copié de config.h, modifiable par la calibration « c ») ---
  int      usMin = 500;              // impulsion pour 0°
  int      usMax = 2400;             // impulsion pour 180°
  bool     inverse = false;          // servo monté en miroir

  // --- état du signal ---
  bool     canalOuvert = false;      // canal PWM ouvert (attach() fait une fois, jamais de detach())
  bool     attache = false;          // true : le servo reçoit des impulsions et tient sa position
  bool     aConfirmer = false;       // démarrage : envoyer une fois la position repliée
  uint32_t arriveA = 0;              // instant (millis) où le servo a atteint sa cible
  int      anglePhysique = -1;       // dernier angle VRAIMENT envoyé au servo (-1 : inconnu,
                                     // rien envoyé depuis le démarrage). Sert à reprendre
                                     // en douceur après un verrouillage (voir servosAutoriser)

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
  inline uint32_t occupeJusqua = 0;       // démarrage : l'autre servo attend jusqu'à cet instant
}

// Mode calibration (commande « c » du moniteur série, MODE_DEV) : la
// machine à états est figée, on ne fait que régler la position repliée.
namespace calibration {
  inline bool actif = false;
  inline int  servo = 0;                  // servo choisi : 0 = servo 1, 1 = servo 2
}

// Garde des servos (VERROU_SERVOS, config.h) : qui a le droit de recevoir
// des impulsions, et jusqu'à quand.
namespace garde {
  inline int      autorise = -1;          // servo autorisé : 0, 1, ou -1 = aucun
  inline uint32_t autoriseJusqua = 0;     // fin de l'autorisation (millis)
  inline int      panneauSeul = -1;       // essai l1/l2 : seul ce panneau suit la lumière
}

// Essai bref d'un servo (commandes t1 / t2) : il parcourt ESSAI_ANGLES.
// Pendant l'essai, la machine à états est figée (comme en calibration).
namespace essai {
  inline bool     actif = false;
  inline int      servo = 0;              // servo essayé : 0 ou 1
  inline size_t   etape = 0;              // indice dans ESSAI_ANGLES
  inline uint32_t finPause = 0;           // 0 : pas encore arrivé à l'angle de l'étape
  constexpr size_t NB_ETAPES = sizeof(ESSAI_ANGLES) / sizeof(ESSAI_ANGLES[0]);
}

// Vérification à la compilation : tous les angles de l'essai bref sont
// dans les bornes (sinon borner() les ramènerait quand même dedans, mais
// l'essai ne ferait pas ce qu'on croit).
constexpr bool essaiDansLesBornes(size_t k = 0) {
  return k >= essai::NB_ETAPES ||
         (ESSAI_ANGLES[k] >= SERVO_ANGLE_MIN && ESSAI_ANGLES[k] <= SERVO_ANGLE_MAX &&
          essaiDansLesBornes(k + 1));
}
static_assert(essaiDansLesBornes(), "ESSAI_ANGLES doit rester entre SERVO_ANGLE_MIN et SERVO_ANGLE_MAX");

// Ramène un angle dans les bornes de sécurité (60°–120° pendant les essais).
inline int borner(int angle) {
  return constrain(angle, SERVO_ANGLE_MIN, SERVO_ANGLE_MAX);
}

// Le servo i a-t-il le droit de recevoir des impulsions EN CE MOMENT ?
//  - sans verrou (VERROU_SERVOS = false) : toujours ;
//  - avec verrou : seulement le servo autorisé, et avant la fin de son
//    autorisation. La soustraction en int32_t reste juste même quand
//    millis() repasse par 0 (au bout de 49 jours).
inline bool servoAutorise(int i) {
  if (!VERROU_SERVOS) return true;
  return garde::autorise == i && static_cast<int32_t>(garde::autoriseJusqua - millis()) > 0;
}

// Plage d'impulsion acceptée par ESP32Servo (MIN_PULSE_WIDTH / MAX_PULSE_WIDTH).
constexpr int US_BIBLIOTHEQUE_MIN = 500;
constexpr int US_BIBLIOTHEQUE_MAX = 2500;
static_assert(SERVO1_US_MIN >= US_BIBLIOTHEQUE_MIN && SERVO1_US_MAX <= US_BIBLIOTHEQUE_MAX &&
              SERVO2_US_MIN >= US_BIBLIOTHEQUE_MIN && SERVO2_US_MAX <= US_BIBLIOTHEQUE_MAX,
              "SERVOx_US_MIN/MAX doivent rester entre 500 et 2500 us");
static_assert(SERVO1_US_MIN < SERVO1_US_MAX && SERVO2_US_MIN < SERVO2_US_MAX,
              "SERVOx_US_MIN doit etre plus petit que SERVOx_US_MAX");

// ---------------------------------------------------------------------
//  Angle -> impulsion
// ---------------------------------------------------------------------
//  Tout le reste du programme parle en DEGRÉS (0° = replié, 90° =
//  horizontal). C'est ici, et seulement ici, que l'angle devient une
//  largeur d'impulsion propre à CE servo :
//    0) l'angle est ramené dans les bornes de sécurité (borner()) :
//       c'est le DERNIER garde-fou, juste avant le matériel ;
//    1) conversion en ligne droite entre usMin (0°) et usMax (180°) ;
//    2) si le servo est monté en miroir, on retourne l'impulsion dans
//       sa plage : usMin + usMax − impulsion (0° envoie alors usMax).
//  L'inversion vient APRÈS les limites : elle ne peut jamais faire
//  sortir l'impulsion de la plage réglée.
//  Exemple (500–2400 µs) : 60° -> 1133 µs, 90° -> 1450 µs, 120° -> 1766 µs.
inline int impulsionPour(int i, int angle) {
  const Panneau& pn = panneaux::p[i];
  angle = borner(angle);
  int us = map(angle, 0, 180, pn.usMin, pn.usMax);
  if (pn.inverse) us = pn.usMin + pn.usMax - us;
  return us;
}

// Impulsion que le matériel produit VRAIMENT. La bibliothèque découpe la
// période de 20 ms en 1024 crans (10 bits) et arrondit au cran inférieur :
// un cran = 20000 / 1024 ≈ 19,5 µs. Exemple : 500 µs -> 25 crans -> 488 µs.
// (Même calcul que Servo::usToTicks() puis ticksToUs().)
inline int impulsionEnvoyee(int us) {
  int crans = static_cast<int>(us / (20000.0 / 1024));
  return static_cast<int>(crans * (20000.0 / 1024));
}

// ---------------------------------------------------------------------
//  Attacher / détacher un servo
// ---------------------------------------------------------------------
//  « Attacher » = le servo reçoit une impulsion toutes les 20 ms et tient
//  sa position (il force si on le contrarie). « Détacher » = plus aucune
//  impulsion : le servo n'a plus de couple, il ne bourdonne plus contre
//  une butée. (pn.attache dit dans quel cas on est.)
//
//  POURQUOI ON N'APPELLE PAS servo.detach() :
//  dans le paquet esp32 3.3.x, détacher le dernier canal d'un timer PWM
//  met ce timer EN PAUSE (ledc_timer_pause dans esp32-hal-ledc.c) et
//  rien ne le relance au rattachement. Le signal restait alors figé :
//  le servo partait vers une extrémité et y forçait en continu (essai
//  du 11/12/2026, au redéploiement). On garde donc le canal PWM ouvert
//  en permanence, et on « détache » en mettant le rapport cyclique à 0 :
//  la broche reste à 0 V, plus aucune impulsion, le timer tourne toujours.
//
//  Ordre des opérations à la toute première attache (canal pas encore ouvert) :
//   - attach() ouvre le canal PWM avec un rapport cyclique de 0 : la
//     broche reste à 0 V, AUCUNE impulsion n'est encore partie ;
//   - writeMicroseconds() juste après fixe la première impulsion à la
//     position que le programme croit être la bonne (etat.angleServo).
//  Le servo ne reçoit donc jamais d'impulsion « par défaut » (1500 µs,
//  soit ~95°) : la première impulsion est déjà la bonne position.
//
//  On donne à attach() la plage la plus large (500–2500 µs), pas
//  usMin/usMax : la bibliothèque ramène toute impulsion dans la plage
//  donnée à attach(), et nos bornes à nous sont déjà appliquées par
//  impulsionPour() (y compris après une calibration qui les change).
inline void servoAttacher(int i) {
  Panneau& pn = panneaux::p[i];
  // Verrou : un servo non autorisé ne reçoit JAMAIS d'impulsion, même si
  // une fonction le demande par erreur.
  if (!servoAutorise(i)) {
    LOG("[servos] servo %d verrouille : impulsion refusee\n", i + 1);
    return;
  }
  if (!pn.canalOuvert) {                                     // une seule fois par démarrage
    pn.servo.setPeriodHertz(50);                             // signal servo standard : 50 Hz
    pn.servo.attach(pn.broche, US_BIBLIOTHEQUE_MIN, US_BIBLIOTHEQUE_MAX);
    pn.canalOuvert = true;
  }
  pn.servo.writeMicroseconds(impulsionPour(i, etat.angleServo[i]));   // les impulsions reprennent
  pn.attache = true;
  pn.anglePhysique = borner(etat.angleServo[i]);             // là où le servo va vraiment
  LOG("[panneaux] servo %d attache a %u deg (%d us)\n", i + 1, etat.angleServo[i],
      impulsionPour(i, etat.angleServo[i]));
}

inline void servoDetacher(int i) {
  Panneau& pn = panneaux::p[i];
  if (!pn.attache) return;
  // Rapport cyclique 0 : la broche reste à 0 V, plus aucune impulsion.
  // ledcWrite() directement : servo.writeMicroseconds(0) serait ramené
  // à 500 µs par la bibliothèque (et le servo forcerait de nouveau).
  ledcWrite(pn.broche, 0);
  pn.attache = false;
  LOG("[panneaux] servo %d detache a %u deg (plus d'impulsions)\n", i + 1, etat.angleServo[i]);
}

// Envoie au servo l'impulsion correspondant à son angle actuel (après un
// pas de mouvement, ou après un changement de réglage en calibration).
inline void servoEcrire(int i) {
  Panneau& pn = panneaux::p[i];
  if (!pn.attache) { servoAttacher(i); return; }   // attacher écrit déjà la position (ou refuse)
  if (!servoAutorise(i)) { servoDetacher(i); return; }  // autorisation finie entre-temps : on coupe
  pn.servo.writeMicroseconds(impulsionPour(i, etat.angleServo[i]));
  pn.anglePhysique = borner(etat.angleServo[i]);
}

// ---------------------------------------------------------------------
//  Autoriser / verrouiller les servos (VERROU_SERVOS, essais sur USB)
// ---------------------------------------------------------------------
// Coupe le signal des DEUX servos et retire toute autorisation. Appelée à
// la fin d'un essai, à la fin de la durée autorisée, et par « k ».
inline void servosVerrouiller() {
  for (int i = 0; i < 2; i++) servoDetacher(i);
  garde::autorise = -1;
  garde::panneauSeul = -1;
}

// Autorise le servo i (et lui seul) pendant `dureeMs`. L'autre servo est
// coupé d'abord : jamais deux servos alimentés en signal en même temps.
// Point de départ du mouvement :
//  - si on a déjà envoyé une position à ce servo, il y est encore
//    (personne ne l'a bougé depuis) : on repart de là, aucun saut ;
//  - sinon (premier essai depuis le démarrage), on ne sait pas où il est :
//    on part de 90°, le centre de la plage. Le premier signal peut donc
//    faire un petit saut, mais toujours vers le milieu, loin des butées.
inline void servosAutoriser(int i, uint32_t dureeMs) {
  servoDetacher(1 - i);
  garde::autorise = i;
  garde::autoriseJusqua = millis() + dureeMs;
  Panneau& pn = panneaux::p[i];
  pn.aConfirmer = false;            // l'impulsion « replié » du démarrage n'a plus lieu d'être
  etat.angleServo[i] = (pn.anglePhysique >= 0) ? pn.anglePhysique : borner(ANGLE_DEPLOYE);
  LOG("[servos] servo %d autorise %lu ms, depart a %u deg (bornes %d-%d deg)\n", i + 1,
      (unsigned long)dureeMs, etat.angleServo[i], SERVO_ANGLE_MIN, SERVO_ANGLE_MAX);
}

// ---------------------------------------------------------------------
//  Démarrage
// ---------------------------------------------------------------------
//  Au démarrage, le programme ne SAIT PAS où sont les panneaux (un servo
//  ne renvoie pas sa position). On suppose qu'ils sont repliés, puisque
//  le CubeSat les replie avant de s'arrêter normalement (REPLIÉ, SAFE).
//
//  Rien n'est attaché dans cette fonction. C'est servosAvancer() qui,
//  pendant l'écran de démarrage, envoie à chaque servo, L'UN APRÈS
//  L'AUTRE, la seule impulsion « position repliée » pendant 0,5 s, puis le
//  détache :
//   - panneau déjà replié : rien ne bouge ;
//   - panneau resté ouvert (coupure pendant le suivi) : il se replie ;
//     c'est le seul mouvement possible au démarrage, et il va vers la
//     position sûre. Jamais d'impulsion vers 90° ou vers 180°.
//  Ensuite :
//   - démarrage normal : DÉPLOIEMENT, le servo est rattaché à 0° et
//     monte progressivement à 90° ;
//   - reprise du safe mode : la cible est déjà 0°, le servo reste
//     détaché, rien ne bouge.
inline void panneauxDemarrer() {
  // ESP32Servo a besoin qu'on lui réserve des « timers » matériels pour
  // générer les signaux PWM. On en réserve deux pour les deux servos.
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);

  panneaux::p[0].broche = PIN_SERVO_1;  panneaux::p[0].adresse = ADDR_LUMIERE_1;
  panneaux::p[1].broche = PIN_SERVO_2;  panneaux::p[1].adresse = ADDR_LUMIERE_2;
  panneaux::p[0].usMin = SERVO1_US_MIN; panneaux::p[0].usMax = SERVO1_US_MAX; panneaux::p[0].inverse = SERVO1_INVERSE;
  panneaux::p[1].usMin = SERVO2_US_MIN; panneaux::p[1].usMax = SERVO2_US_MAX; panneaux::p[1].inverse = SERVO2_INVERSE;

  for (int i = 0; i < 2; i++) {
    Panneau& pn = panneaux::p[i];
    pinMode(pn.broche, OUTPUT);                                // pas de signal tant que rien n'est attaché
    digitalWrite(pn.broche, LOW);
    etat.angleServo[i] = borner(ANGLE_REPLIE);                 // « replié » dans les bornes (60° en essai)
    pn.cible = borner(ANGLE_REPLIE);
    pn.attache = false;
    pn.anglePhysique = -1;                                     // position réelle inconnue au démarrage
    // Avec le verrou, cette impulsion « replié » n'est envoyée que si le
    // servo est autorisé : au démarrage il ne l'est jamais, donc rien ne part.
    pn.aConfirmer = true;
    LOG("[panneaux] servo %d (GPIO%u) : bornes %d-%d deg = %d-%d us, 90 deg = %d us%s\n", i + 1, pn.broche,
        SERVO_ANGLE_MIN, SERVO_ANGLE_MAX, impulsionPour(i, SERVO_ANGLE_MIN), impulsionPour(i, SERVO_ANGLE_MAX),
        impulsionPour(i, 90), pn.inverse ? " (inverse)" : "");

    // Mesure continue haute résolution : une nouvelle valeur ~toutes les 120 ms.
    // S'il n'y a personne à cette adresse, l'écriture n'est pas acquittée :
    // capteurOk reste alors false pour toute la session (pas de nouvelle
    // détection : brancher un capteur = redémarrer).
    //
    // Défaut du bus (bus_i2c.h) : begin() de la bibliothèque écrit le mode,
    // attend 10 ms, PUIS écrit le réglage MTreg... qui tombe dans la zone
    // d'échec : begin() renverrait false même avec un capteur présent.
    // Donc :
    //  1) le capteur répond-il à son adresse (bus réveillé) ? sinon : absent ;
    //  2) begin() enregistre l'adresse et le bus (son résultat est ignoré,
    //     ses éventuels messages « [BH1750] ERROR » aussi) ;
    //  3) configure() réécrit le mode juste après un réveil : c'est CETTE
    //     écriture acquittée qui prouve que le capteur est là. Le MTreg garde
    //     sa valeur de mise sous tension (69), celle que suppose la bibliothèque.
    pn.capteurOk = false;
    if (busI2CReveiller(pn.adresse) >= 0) {
      pn.capteur.begin(BH1750::CONTINUOUS_HIGH_RES_MODE, pn.adresse, &Wire);
      busI2CReveiller(pn.adresse);
      pn.capteurOk = pn.capteur.configure(BH1750::CONTINUOUS_HIGH_RES_MODE);
    }
    LOG("[panneaux] capteur lumiere panneau %d (0x%02X) : %s\n", i + 1, pn.adresse,
        pn.capteurOk ? "present" : "ABSENT (balayage et mode lumiere refuses pour ce panneau)");
    if (SIMULER_LUMIERE) {
      LOG("[panneaux] panneau %d : lumiere SIMULEE, pic a %d deg (capteur reel ignore)\n",
          i + 1, SIMU_PIC_DEG[i]);
    }
  }
  if (VERROU_SERVOS) {
    LOG("[servos] VERROU actif : aucune impulsion sans commande d'essai (t1 t2 l1 l2, k = coupure)\n");
  }
}

// Le panneau i a-t-il une lumière à suivre ? Vrai capteur présent, ou
// lumière simulée (essais).
inline bool lumiereDisponible(int i) {
  return SIMULER_LUMIERE || panneaux::p[i].capteurOk;
}

// Panneaux SANS lumière exploitable, sous forme de drapeaux :
// bit 0 = panneau 1, bit 1 = panneau 2. 0 = les deux ont un capteur.
constexpr uint8_t TOUS_LES_PANNEAUX = 0b11;
inline uint8_t panneauxSansCapteur() {
  uint8_t m = 0;
  for (int i = 0; i < 2; i++) if (!lumiereDisponible(i)) m |= 1 << i;
  return m;
}

// ---------------------------------------------------------------------
//  1) Mouvement des servos
// ---------------------------------------------------------------------
inline bool servoArrive(int i) {
  return etat.angleServo[i] == panneaux::p[i].cible;
}

// Fixe une nouvelle cible en ignorant les tout petits changements (< 3°)
// qui feraient trembler le servo en permanence. La cible est d'abord
// ramenée dans les bornes de sécurité (premier garde-fou).
inline void viser(int i, int angle, bool forcer = false) {
  angle = borner(angle);
  if (forcer || abs(angle - panneaux::p[i].cible) >= 3) panneaux::p[i].cible = angle;
}

// Appelée à chaque tour de loop(), agit toutes les 20 ms, dans cet ordre :
//  0) fin de l'autorisation d'essai : tout est coupé ;
//  a) détacher les servos arrivés à leur cible depuis plus de 0,5 s
//     (et, par sécurité, tout servo qui n'est plus autorisé) ;
//  b) au démarrage : envoyer la position repliée, un servo après l'autre
//     (seulement sans verrou : avec le verrou, aucun servo n'est autorisé
//     au démarrage) ;
//  c) faire avancer d'un pas le premier servo autorisé qui n'est pas
//     arrivé ; un servo verrouillé « arrive » d'un coup, sans impulsion.
inline void servosAvancer() {
  uint32_t maintenant = millis();
  if (maintenant < panneaux::prochainPasServo) return;
  panneaux::prochainPasServo = maintenant + SERVO_PERIODE_MS;

  // 0) La durée autorisée est écoulée : on coupe tout, tout de suite.
  if (VERROU_SERVOS && garde::autorise >= 0 && !servoAutorise(garde::autorise)) {
    LOG("[servos] fin de l'autorisation du servo %d : signal coupe\n", garde::autorise + 1);
    servosVerrouiller();
  }

  // a) Servo arrivé à sa cible : on coupe son signal au bout de 0,5 s,
  //    QUELLE QUE SOIT la position (règle des essais : il ne doit jamais
  //    forcer à l'arrêt). Il sera rattaché au prochain mouvement.
  //    Exception : le servo en cours de calibration garde son signal plus
  //    longtemps, pour qu'on voie (et entende) s'il force encore, mais
  //    3 s au plus (CALIBRATION_TENUE_MS), à 0° comme à 90°.
  for (int i = 0; i < 2; i++) {
    Panneau& pn = panneaux::p[i];
    if (pn.attache && !servoAutorise(i)) { servoDetacher(i); continue; }   // filet de sécurité
    if (!pn.attache || !servoArrive(i)) continue;     // coupé, ou encore en mouvement
    uint32_t depuis = maintenant - pn.arriveA;        // temps passé à l'arrivée
    bool enCalibration = calibration::actif && calibration::servo == i;
    if (enCalibration) {
      if (depuis >= CALIBRATION_TENUE_MS) {
        servoDetacher(i);
        LOG("[calib] servo %d coupe au bout de %lu s : 1, 2, +, - ou h pour le realimenter\n",
            i + 1, (unsigned long)(CALIBRATION_TENUE_MS / 1000));
      }
    } else if (depuis >= SERVO_DETACHE_APRES_MS) {
      servoDetacher(i);
    }
  }

  // b) Démarrage : un servo vient de recevoir la position repliée, l'autre
  //    attend 0,5 s (si les deux panneaux étaient restés ouverts, ils ne se
  //    replient pas en même temps).
  if (maintenant < panneaux::occupeJusqua) return;
  for (int i = 0; i < 2; i++) {
    Panneau& pn = panneaux::p[i];
    if (!pn.aConfirmer || !servoAutorise(i)) continue;
    pn.aConfirmer = false;
    servoAttacher(i);                       // première et seule impulsion : position repliée
    pn.arriveA = maintenant;                // détaché en a) dans 0,5 s si la cible reste 0°
    panneaux::occupeJusqua = maintenant + SERVO_DETACHE_APRES_MS;
    return;
  }

  // c) Mouvement progressif : 2° par pas, UN SEUL servo bouge par pas.
  for (int i = 0; i < 2; i++) {
    if (servoArrive(i)) continue;
    Panneau& pn = panneaux::p[i];
    // Servo verrouillé : mouvement « sur le papier ». L'angle prend la
    // valeur de la cible, aucune impulsion ne part. La machine à états
    // (déploiement, balayage...) avance comme si le servo avait bougé.
    if (!servoAutorise(i)) {
      etat.angleServo[i] = pn.cible;
      pn.arriveA = maintenant;
      continue;
    }
    // Servo détaché : on le rattache D'ABORD à l'angle où il est (aucun
    // saut), le premier pas part au tour suivant.
    if (!pn.attache) { servoAttacher(i); return; }
    int a = etat.angleServo[i];
    int c = pn.cible;
    if (abs(c - a) <= SERVO_PAS_DEG) a = c;
    else a += (c > a) ? SERVO_PAS_DEG : -SERVO_PAS_DEG;
    etat.angleServo[i] = a;
    servoEcrire(i);
    if (a == c) pn.arriveA = maintenant;    // point de départ du délai avant detach
    return;   // l'autre servo attendra son tour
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
// changement de mode, fin du déploiement...). Un panneau sans capteur
// n'est pas concerné : il reste (ou passe, via panneauxPiloter) en
// soleil virtuel. Le refus explicite d'un ORDRE (station sol, clavier)
// est fait dans cubesat_v2.ino, qui sait d'où vient l'ordre.
inline void panneauxRelancerBalayage() {
  for (int i = 0; i < 2; i++) {
    if (lumiereDisponible(i)) panneaux::p[i].phase = Phase::ATTENTE_TOUR;
  }
  panneaux::enBalayage = -1;
}

// ---------------------------------------------------------------------
//  Calibration de la position repliée (commande « c », MODE_DEV)
// ---------------------------------------------------------------------
//  Le principe : le servo choisi est mis à 0° et garde son signal 3 s. S'il
//  bourdonne, il force contre sa butée : « + » ou « - » déplace
//  l'impulsion de 0° de 10 µs jusqu'à ce qu'il se taise, panneau plaqué.
//  « h » le met à 90° pour vérifier que le panneau est horizontal.
//  Au bout de 3 s sans touche, le signal est coupé (le servo ne force
//  jamais plus de 3 s d'affilée) ; chaque touche le réalimente pour 3 s.
//  Rien n'est enregistré en flash : on recopie la ligne affichée dans
//  config.h, puis on recompile.

// Le réglage qui correspond à la position repliée : usMin, ou usMax si
// le servo est inversé (0° envoie alors usMax).
inline int& calibrationReglage(int i) {
  Panneau& pn = panneaux::p[i];
  return pn.inverse ? pn.usMax : pn.usMin;
}

inline void calibrationAfficher() {
  int i = calibration::servo;
  const Panneau& pn = panneaux::p[i];
  int repli = impulsionPour(i, 0);
  int horizontal = impulsionPour(i, 90);
  LOG("[calib] servo %d (GPIO%u, %s) a %u deg | 0 deg = %d us (envoye %d us) | 90 deg = %d us (envoye %d us)\n",
      i + 1, pn.broche, i == 0 ? "roulis" : "tangage", etat.angleServo[i],
      repli, impulsionEnvoyee(repli), horizontal, impulsionEnvoyee(horizontal));
  LOG("[calib] ligne a recopier dans config.h :  constexpr int SERVO%d_US_%s = %d;\n",
      i + 1, pn.inverse ? "MAX" : "MIN", calibrationReglage(i));
}

// Met le servo choisi à `angle` AVEC son signal, pour 3 s au plus. S'il
// y est déjà (et peut-être coupé), on lui redonne le signal tout de suite :
// sans signal, on ne pourrait pas entendre s'il force contre la butée.
// Les 3 s repartent de maintenant.
inline void calibrationTenir(int i, int angle) {
  viser(i, angle, true);
  if (servoArrive(i)) {
    servoEcrire(i);
    panneaux::p[i].arriveA = millis();
  }
  // Sinon il est en route : servosAvancer() l'amène progressivement, et
  // les 3 s partent de son arrivée.
}

inline void calibrationTenirRepli(int i) { calibrationTenir(i, ANGLE_REPLIE); }

// Entrée : les deux panneaux se replient (un à la fois, comme toujours),
// toute recherche de lumière s'arrête. Le servo 1 est choisi.
inline void calibrationEntrer() {
  calibration::actif = true;
  calibration::servo = 0;
  panneauxReplier();                      // phases REPOS, cibles 0°, plus de balayage
  calibrationTenirRepli(0);
  LOG("[calib] CALIBRATION : 1 / 2 choisir le servo, + / - deplacer 0 deg de %d us, "
      "h 90 deg, q quitter\n", CALIBRATION_PAS_US);
  calibrationAfficher();
}

// L'autre servo se replie (s'il était à 90° après « h ») et sera coupé
// par servosAvancer() : un seul servo garde son signal en calibration.
inline void calibrationChoisir(int i) {
  calibration::servo = i;
  viser(1 - i, ANGLE_REPLIE, true);
  calibrationTenirRepli(i);
  calibrationAfficher();
}

// sens = +1 ou -1 : déplace l'impulsion de la position repliée.
inline void calibrationAjuster(int sens) {
  int i = calibration::servo;
  Panneau& pn = panneaux::p[i];
  int& reglage = calibrationReglage(i);
  // Garde-fous : rester dans la plage de la bibliothèque, et garder au
  // moins 1000 µs entre MIN et MAX (sinon les angles n'ont plus de sens).
  if (pn.inverse) reglage = constrain(reglage + sens * CALIBRATION_PAS_US, pn.usMin + 1000, US_BIBLIOTHEQUE_MAX);
  else            reglage = constrain(reglage + sens * CALIBRATION_PAS_US, US_BIBLIOTHEQUE_MIN, pn.usMax - 1000);

  // Déjà à 0° : la nouvelle impulsion part tout de suite (10 µs ≈ 1°,
  // pas de saut). À 90° après « h » : il redescend à 0° progressivement.
  calibrationTenirRepli(i);
  calibrationAfficher();
}

inline void calibrationHorizontale() {
  calibrationTenir(calibration::servo, ANGLE_DEPLOYE);
  LOG("[calib] servo %d vers 90 deg : le panneau doit etre horizontal\n", calibration::servo + 1);
  calibrationAfficher();
}

// Sortie : le programme principal remet les cibles du mode en cours.
inline void calibrationQuitter() {
  calibration::actif = false;
  LOG("[calib] fin de la calibration (reglages gardes jusqu'au prochain redemarrage)\n");
}

// ---------------------------------------------------------------------
//  Essais des servos sur USB (commandes t1, t2, l1, l2, k, MODE_DEV)
// ---------------------------------------------------------------------
//  ESSAI BREF (t1 / t2) : le servo choisi, et lui seul, passe par les
//  angles de ESSAI_ANGLES (90° -> 70° -> 110° -> 90°), en douceur, avec
//  une pause de 0,3 s à chaque arrêt. Puis son signal est coupé. Durée
//  ≈ 2 s ; au-delà de ESSAI_DUREE_MAX_MS (3 s), coupure quoi qu'il arrive
//  (c'est servosAvancer() qui le fait, à la fin de l'autorisation).
//  Pendant l'essai, la machine à états est figée (cubesat_v2.ino) : ni le
//  déploiement ni le suivi ne peuvent changer la cible du servo.

inline void essaiTerminer(const char* raison) {
  servosVerrouiller();
  essai::actif = false;
  LOG("[essai] servo %d : %s, signal coupe\n", essai::servo + 1, raison);
}

inline void essaiCommencer(int i) {
  essai::actif = true;
  essai::servo = i;
  essai::etape = 0;
  essai::finPause = 0;
  // On arrête toute recherche de lumière : seul l'essai pilote le servo.
  panneaux::enBalayage = -1;
  for (int k = 0; k < 2; k++) panneaux::p[k].phase = Phase::REPOS;
  servosAutoriser(i, ESSAI_DUREE_MAX_MS);
  LOG("[essai] servo %d (GPIO%u) : essai bref, %u etapes\n", i + 1, panneaux::p[i].broche,
      (unsigned)essai::NB_ETAPES);
  // Premier signal tout de suite, à l'angle de départ : le servo se cale
  // (s'il n'y était pas déjà) avant de commencer les étapes.
  servoEcrire(i);
  panneaux::p[i].arriveA = millis();
  viser(i, ESSAI_ANGLES[0], true);
}

// À appeler à chaque tour de loop(). Renvoie true au tour où l'essai se
// termine (le programme principal redonne alors leurs cibles aux panneaux).
inline bool essaiAvancer() {
  if (!essai::actif) return false;
  int i = essai::servo;
  if (!servoAutorise(i)) {                                  // durée maximale écoulée
    essaiTerminer("duree maximale atteinte");
    return true;
  }
  if (!servoArrive(i)) return false;                        // encore en route
  if (essai::finPause == 0) {                               // vient d'arriver
    essai::finPause = millis() + ESSAI_PAUSE_MS;
    LOG("[essai] servo %d a %u deg (%d us)\n", i + 1, etat.angleServo[i],
        impulsionPour(i, etat.angleServo[i]));
    return false;
  }
  if (millis() < essai::finPause) return false;             // pause
  essai::finPause = 0;
  if (++essai::etape >= essai::NB_ETAPES) {                 // dernière étape faite
    essaiTerminer("essai termine");
    return true;
  }
  viser(i, ESSAI_ANGLES[essai::etape], true);
  return false;
}

//  ESSAI DE SUIVI (l1 / l2) : le panneau choisi refait un balayage puis
//  suit la lumière, avec son servo autorisé pendant SUIVI_ESSAI_MS
//  (10 s). L'autre panneau ne cherche plus rien pendant ce temps
//  (garde::panneauSeul). À la fin, servosAvancer() coupe tout et
//  servosVerrouiller() rend la main aux deux panneaux (servos verrouillés).
//  Les conditions (mode NOMINAL, pointage lumière, capteur présent) sont
//  vérifiées par cubesat_v2.ino avant l'appel.
inline void suiviEssaiCommencer(int i) {
  panneaux::enBalayage = -1;                     // un balayage en cours de l'autre panneau est abandonné
  panneaux::p[1 - i].phase = Phase::REPOS;
  panneaux::p[i].phase = Phase::ATTENTE_TOUR;    // panneauxPiloter() lance son balayage au tour suivant
  garde::panneauSeul = i;
  servosAutoriser(i, SUIVI_ESSAI_MS);
  LOG("[essai] servo %d : suivi de la lumiere pendant %lu s\n", i + 1,
      (unsigned long)(SUIVI_ESSAI_MS / 1000));
}

// ---------------------------------------------------------------------
//  Lecture de la lumière
// ---------------------------------------------------------------------
// Fausse lumière (SIMULER_LUMIERE) : une « tache » en cloche autour de
// l'angle SIMU_PIC_DEG du panneau, calculée à partir de l'angle actuel du
// servo :   lux = fond + pic × exp(−(écart / largeur)²)
// Exemple pour le panneau 1 (pic à 110°) : 820 lux à 110°, ~620 lux à
// 100° ou 120°, ~20 lux à 30°. On ajoute ±3 % de bruit, comme les
// variations d'une vraie lampe : moins que les 5 % exigés par le suivi
// fin pour changer d'angle, donc le panneau ne tremble pas au pic.
inline float luxSimule(int i) {
  float ecart = (etat.angleServo[i] - SIMU_PIC_DEG[i]) / SIMU_LARGEUR_DEG;
  float lux = SIMU_LUX_FOND + SIMU_LUX_PIC * expf(-ecart * ecart);
  float bruit = (static_cast<int>(esp_random() % 61) - 30) / 1000.0f;   // −0,030 à +0,030
  return lux * (1.0f + bruit);
}

inline void lumieresLire() {
  for (int i = 0; i < 2; i++) {
    if (SIMULER_LUMIERE) { etat.lux[i] = luxSimule(i); continue; }
    if (!panneaux::p[i].capteurOk) { etat.lux[i] = 0; continue; }
    busI2CReveiller(panneaux::p[i].adresse);              // bus peut-être endormi (bus_i2c.h)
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

    // Essai de suivi l1 / l2 : seul le panneau choisi travaille.
    if (garde::panneauSeul >= 0 && i != garde::panneauSeul) continue;

    // Mode « soleil virtuel » imposé par la station sol, ou capteur absent.
    // C'est ICI qu'un panneau sans BH1750 est détourné : quelle que soit
    // sa phase (ATTENTE_TOUR après un « Nouveau balayage »...), il passe
    // en soleil virtuel avant d'avoir pu commencer un balayage. Cube posé
    // à plat, le soleil virtuel vise ~90°, où le panneau est déjà : il ne
    // bouge donc pas (viser() ignore les écarts de moins de 3°).
    if (etat.pointage == Pointage::SOLEIL_VIRTUEL || !lumiereDisponible(i)) {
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
