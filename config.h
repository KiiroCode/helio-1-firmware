// =====================================================================
//  config.h — Tous les réglages du CubeSat au même endroit
// ---------------------------------------------------------------------
//  Ce fichier ne contient QUE des constantes : numéros de broches,
//  adresses I2C, seuils, durées, identifiants Bluetooth.
//  Si un réglage doit changer (câblage, seuil de batterie...), c'est ici
//  et nulle part ailleurs. Les autres fichiers lisent ces valeurs.
// =====================================================================
#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------------
//  Mode développement
// ---------------------------------------------------------------------
//  1 = mode développement :
//      - les messages de debug sont envoyés sur le moniteur série ;
//      - l'ouverture du couvercle N'EFFACE PAS les appairages Bluetooth
//        (sinon on perdrait l'appairage à chaque fois qu'on ouvre le
//        boîtier pour bricoler).
//  0 = mode final (démo) : effacement des clés à l'ouverture activé.
#define MODE_DEV 1

// Petite macro de debug : LOG("x=%d", x) écrit sur le port série
// uniquement en mode développement. En mode final, elle ne fait rien.
#if MODE_DEV
  #define LOG(...) Serial.printf(__VA_ARGS__)
#else
  #define LOG(...) do {} while (0)
#endif

// ---------------------------------------------------------------------
//  Brochage de l'ESP32-C3 SuperMini (voir le tableau du dossier)
// ---------------------------------------------------------------------
constexpr uint8_t PIN_I2C_SDA     = 5;   // bus I2C : écran, MPU, 2 capteurs de lumière
constexpr uint8_t PIN_I2C_SCL     = 6;
constexpr uint8_t PIN_MPU_INT     = 0;   // câblé mais pas utilisé : on lit le MPU en continu
constexpr uint8_t PIN_SERVO_1     = 7;   // panneau de la face gauche (compense le roulis)
constexpr uint8_t PIN_SERVO_2     = 10;  // panneau de la face avant (compense le tangage)
constexpr uint8_t PIN_BUZZER      = 21;  // via transistor S8050 + 1 kΩ
constexpr uint8_t PIN_LED_VERTE   = 20;  // via 220 Ω
constexpr uint8_t PIN_LED_ROUGE   = 3;   // via 220 Ω
constexpr uint8_t PIN_COUVERCLE   = 1;   // bouton vers GND, pull-up interne
constexpr uint8_t PIN_VBAT        = 4;   // pont 100 kΩ / 100 kΩ sur la batterie
constexpr uint8_t PIN_BOUTON_BOOT = 9;   // bouton BOOT de la carte (appui = niveau bas)

// Canal du périphérique LEDC (générateur de signaux PWM) réservé au buzzer.
// ESP32Servo choisit SES canaux sans savoir qui d'autre utilise le LEDC :
// sur l'ESP32-C3 il prend 0 et 1 pour les deux premiers servos. Si le
// buzzer prenait aussi le canal 0, le servo 1 recevrait la note du buzzer.
// Le canal 5 n'est jamais pris par ESP32Servo avec moins de 6 servos.
constexpr uint8_t CANAL_LEDC_BUZZER = 5;

// ---------------------------------------------------------------------
//  Adresses I2C
// ---------------------------------------------------------------------
constexpr uint8_t ADDR_ECRAN      = 0x3C;
constexpr uint8_t ADDR_MPU        = 0x68;
constexpr uint8_t ADDR_LUMIERE_1  = 0x23;  // capteur du panneau 1 (ADDR à la masse)
constexpr uint8_t ADDR_LUMIERE_2  = 0x5C;  // capteur du panneau 2 (ADDR au 3V3)

// ---------------------------------------------------------------------
//  Servos et panneaux
// ---------------------------------------------------------------------
// Largeur d'impulsion envoyée pour 0° (MIN) et pour 180° (MAX), PAR SERVO.
// Entre les deux, l'angle est converti en ligne droite :
//     impulsion = MIN + angle × (MAX − MIN) / 180
// Deux exemplaires du même modèle de servo n'ont pas exactement la même
// plage : celui du roulis arrive en butée vers 12–14° quand on lui envoie
// 500 µs (il force et bourdonne). On règle donc chaque servo séparément.
//
// ATTENTION : le réglage est lié à la BROCHE (SERVO1 = GPIO7, SERVO2 =
// GPIO10), pas au servo physique. Après un échange de connecteurs ou un
// remplacement de servo, refaire la calibration (commande « c »).
//
// Valeur de départ proposée pour le servo du roulis (SERVO1) : 650 µs.
//   Dans la plage actuelle 500–2400 µs, 1° vaut (2400 − 500) / 180 ≈ 10,6 µs.
//   Butée vers 14° : 500 + 14 × 10,6 ≈ 648 µs, arrondi à 650 µs.
//   À affiner avec la commande « c » puis « + » / « - ».
//   Si on monte MIN sans toucher MAX, 90° monte de la moitié : avec 650,
//   90° = (650 + 2400) / 2 = 1525 µs au lieu de 1450 µs (≈ +7°). La
//   commande « h » sert à vérifier l'horizontale ; si elle est fausse,
//   monter MAX d'autant (90° se décale de la moitié du changement de MAX).
//
// Limites acceptées par la bibliothèque ESP32Servo : 500 à 2500 µs.
constexpr int SERVO1_US_MIN = 500;    // servo 1, GPIO7, roulis : 0° = panneau replié
constexpr int SERVO1_US_MAX = 2400;   //                          180°
constexpr int SERVO2_US_MIN = 500;    // servo 2, GPIO10, tangage
constexpr int SERVO2_US_MAX = 2400;

// Servo monté en miroir dans le boîtier : true inverse son impulsion
// (0° envoie MAX, 180° envoie MIN). Le reste du programme continue de
// raisonner en « 0° = replié, 90° = horizontal » sans voir la différence.
// Avec l'inversion, la position repliée correspond à MAX : c'est alors
// MAX que la calibration « c » ajuste.
constexpr bool SERVO1_INVERSE = false;
constexpr bool SERVO2_INVERSE = false;

// Commande « c » (calibration, MODE_DEV) : pas de réglage de la position repliée.
// Le générateur PWM de l'ESP32-C3 ne sait produire des impulsions que par
// crans de 19,5 µs (période de 20 ms découpée en 1024) : un appui sur 10 µs
// sur deux ne change donc pas l'impulsion réellement envoyée. C'est normal :
// le moniteur série affiche l'impulsion demandée ET l'impulsion envoyée.
constexpr int CALIBRATION_PAS_US = 10;

// Calibration : le servo choisi garde son signal au plus 3 s après être
// arrivé (à 0° ou à 90°), puis il est coupé. S'il force contre une butée,
// il ne force donc jamais plus de 3 s d'affilée (règle : jamais plus de 5 s).
// Chaque touche 1, 2, +, - ou h le réalimente pour 3 s.
constexpr uint32_t CALIBRATION_TENUE_MS = 3000;

// Délai entre l'arrivée d'un servo à sa cible (QUELLE QU'ELLE SOIT) et la
// coupure des impulsions (« détaché ») : le temps que le palonnier finisse
// sa course. Ensuite le servo ne force plus : il tient sa position par le
// seul frottement de ses engrenages (suffisant pour un panneau léger).
constexpr uint32_t SERVO_DETACHE_APRES_MS = 500;

// ---------------------------------------------------------------------
//  Sécurité des servos pendant les essais sur USB (MG90S, pas de rechange)
// ---------------------------------------------------------------------
//  1) BORNES : aucun servo ne reçoit jamais d'ordre hors de
//     [SERVO_ANGLE_MIN ; SERVO_ANGLE_MAX]. 0° et 180° sont les butées
//     mécaniques : un servo qui y force chauffe et use ses engrenages.
//     Les bornes sont appliquées DEUX fois (voir panneaux.h) :
//       - sur la cible demandée (viser()) : le programme ne « croit »
//         jamais qu'un panneau est au-delà ;
//       - sur l'impulsion envoyée (impulsionPour()) : dernier garde-fou,
//         même si un futur morceau de code oubliait la première.
//     Conséquence : pendant les essais, « replié » (ANGLE_REPLIE = 0°)
//     devient 60° et le balayage se fait de 60° à 120°.
constexpr int SERVO_ANGLE_MIN = 60;
constexpr int SERVO_ANGLE_MAX = 120;
static_assert(SERVO_ANGLE_MIN >= 0 && SERVO_ANGLE_MAX <= 180 && SERVO_ANGLE_MIN < SERVO_ANGLE_MAX,
              "SERVO_ANGLE_MIN/MAX : bornes entre 0 et 180, MIN < MAX");

//  2) VERROU : true = AUCUNE impulsion n'est envoyée aux servos, sauf au
//     servo autorisé par une commande d'essai du moniteur série (t1, t2,
//     l1, l2), et seulement pendant la durée de cet essai. Un seul servo
//     est autorisé à la fois : sur l'USB, les pics de courant de deux
//     MG90S ensemble peuvent faire chuter le 5 V et redémarrer la carte.
//     Les servos verrouillés bougent « virtuellement » : le programme fait
//     comme s'ils avaient atteint leur cible (les modes DÉPLOIEMENT,
//     NOMINAL... s'enchaînent normalement), mais rien ne bouge en vrai.
//     false = fonctionnement normal du CubeSat (servos libres), à remettre
//     seulement avec la batterie et le MT3608.
constexpr bool VERROU_SERVOS = true;

//  3) Essai bref (commandes t1 / t2) : le servo passe par ces angles, en
//     douceur (2° toutes les 20 ms), avec une courte pause à chaque arrêt,
//     puis son signal est coupé. Environ 2 s en tout.
constexpr int      ESSAI_ANGLES[]       = { 90, 70, 110, 90 };
constexpr uint32_t ESSAI_PAUSE_MS       = 300;   // pause à chaque angle (< SERVO_DETACHE_APRES_MS)
constexpr uint32_t ESSAI_DUREE_MAX_MS   = 3000;  // au-delà, coupure quoi qu'il arrive
//  4) Essai de suivi de la lumière (commandes l1 / l2) : le servo choisi
//     est autorisé pendant cette durée seulement (balayage ≈ 5 s, puis un
//     ou deux ajustements), puis coupé.
constexpr uint32_t SUIVI_ESSAI_MS       = 10000;

constexpr int ANGLE_REPLIE       = 0;     // panneau plaqué contre la face (borné à SERVO_ANGLE_MIN)
constexpr int ANGLE_DEPLOYE      = 90;    // panneau à l'horizontale
// Limites du suivi de la lumière : 30° à 150° dans le CubeSat final,
// resserrées automatiquement aux bornes de sécurité si elles sont plus
// étroites (60° à 120° pendant les essais). Sans cela, le balayage
// mesurerait 4 fois de suite à 60° (30, 40, 50, 60 ramenés à 60).
constexpr int ANGLE_SUIVI_MIN    = (30  > SERVO_ANGLE_MIN) ? 30  : SERVO_ANGLE_MIN;
constexpr int ANGLE_SUIVI_MAX    = (150 < SERVO_ANGLE_MAX) ? 150 : SERVO_ANGLE_MAX;
static_assert(ANGLE_DEPLOYE >= SERVO_ANGLE_MIN && ANGLE_DEPLOYE <= SERVO_ANGLE_MAX,
              "ANGLE_DEPLOYE doit etre dans les bornes de securite");
constexpr int SERVO_PAS_DEG      = 2;     // un servo avance de 2° à chaque pas...
constexpr uint32_t SERVO_PERIODE_MS = 20; // ...toutes les 20 ms (≈ 100°/s, mouvement doux)

// Sens de compensation : si un panneau part dans le mauvais sens quand
// on penche le cube, passer la valeur correspondante de +1 à -1.
constexpr int SENS_ROULIS  = +1;
constexpr int SENS_TANGAGE = +1;

// ---------------------------------------------------------------------
//  Suivi de la lumière
// ---------------------------------------------------------------------
constexpr int      BALAYAGE_PAS_DEG      = 10;   // écart entre deux mesures pendant le balayage
constexpr uint32_t BALAYAGE_ATTENTE_MS   = 250;  // temps laissé au servo et au capteur
constexpr int      MESURES_PAR_POSITION  = 3;    // moyenne contre le scintillement des LED
constexpr int      AJUSTEMENT_DEG        = 5;    // petit pas du suivi fin
constexpr uint32_t AJUSTEMENT_PERIODE_MS = 1500; // un essai de suivi fin toutes les 1,5 s
constexpr float    LUX_MIN_UTILE         = 5.0f; // en dessous : trop sombre pour suivre
constexpr float    ECART_MIN_RELATIF     = 0.25f;// (max-min)/max en dessous : lumière uniforme
constexpr float    CHUTE_RELATIVE        = 0.5f; // la lumière perd 50 % : on refait un balayage

// Lumière SIMULÉE, pour tester le balayage et le suivi sans les BH1750.
// true : chaque panneau « voit » une fausse lampe dont la lumière culmine
// quand son servo est à SIMU_PIC_DEG (110° pour le panneau 1, 60° pour le
// panneau 2), avec un peu de bruit. Les vrais capteurs sont ignorés.
// Réservé aux essais : refusé à la compilation si MODE_DEV vaut 0.
constexpr bool  SIMULER_LUMIERE  = false;
constexpr int   SIMU_PIC_DEG[2]  = { 110, 60 };  // angle le plus éclairé de chaque panneau
constexpr float SIMU_LUX_PIC     = 800.0f;       // lumière au pic, en plus du fond
constexpr float SIMU_LUX_FOND    = 20.0f;        // lumière loin du pic
constexpr float SIMU_LARGEUR_DEG = 25.0f;        // largeur de la tache de lumière
static_assert(!SIMULER_LUMIERE || MODE_DEV, "SIMULER_LUMIERE exige MODE_DEV 1 (essais uniquement)");

// ---------------------------------------------------------------------
//  Attitude (MPU6050)
// ---------------------------------------------------------------------
constexpr float    FILTRE_ALPHA          = 0.96f; // poids du gyroscope dans le filtre complémentaire
constexpr float    ROTATION_MAX_DEG_S    = 150.0f;// au-delà : rotation jugée incontrôlée
constexpr uint32_t ROTATION_DUREE_MS     = 2000;  // pendant plus de 2 s : safe mode
constexpr float    MOUVEMENT_DEG         = 15.0f; // le cube a bougé de plus de 15° : nouveau balayage

// ---------------------------------------------------------------------
//  Alimentation
// ---------------------------------------------------------------------
// Mettre à false pour les essais sur table SANS batterie (carte alimentée
// par l'USB de l'ordinateur) : sinon la tension mesurée (~0 V) serait
// jugée anormale et le CubeSat partirait aussitôt en safe mode.
constexpr bool     SURVEILLER_BATTERIE   = false; // essai sur plaque sans batterie : remettre à true avec la LiPo
constexpr float    PONT_DIVISEUR         = 2.0f;  // 100 kΩ / 100 kΩ : la broche voit Vbat / 2
constexpr uint16_t VBAT_FAIBLE_MV        = 3400;  // batterie faible : safe mode
constexpr uint16_t VBAT_MIN_PLAUSIBLE_MV = 2800;  // en dessous ou au-dessus : mesure anormale
constexpr uint16_t VBAT_MAX_PLAUSIBLE_MV = 4350;

// ---------------------------------------------------------------------
//  Interface (boutons, appairage, reset usine)
// ---------------------------------------------------------------------
constexpr uint32_t APPUI_COURT_MAX_MS    = 1000;  // appui BOOT < 1 s : ouvre l'appairage
constexpr uint32_t APPUI_RESET_MS        = 10000; // appui BOOT ≥ 10 s : arme le reset usine
constexpr uint32_t RESET_RETOURNEMENT_MS = 3000;  // puis cube retourné pendant 3 s
constexpr uint32_t RESET_DELAI_MAX_MS    = 8000;  // délai pour retourner le cube
constexpr uint32_t FENETRE_APPAIRAGE_MS  = 60000; // fenêtre d'appairage : 60 s
// Connexion AVANT l'appui sur BOOT : le code attendu par l'appareil reste
// révélable par BOOT pendant 25 s (le téléphone abandonne vers 30 s).
constexpr uint32_t ATTENTE_BOOT_MS       = 25000;
constexpr uint32_t DELAI_AUTHENTIFICATION_MS = 60000; // connecté sans s'authentifier : coupé au bout de 60 s
constexpr uint32_t JOURNAL_REFUS_INTERVALLE_MS = 60000; // au plus 1 « appairage refusé (sans code) » journalisé par minute
constexpr uint32_t ECRAN_DEMARRAGE_MS    = 2000;  // durée de l'écran de démarrage

// ---------------------------------------------------------------------
//  Bluetooth : identifiants du service et des caractéristiques
// ---------------------------------------------------------------------
//  UUID 128 bits tirés au hasard pour ce projet. La station sol utilise
//  EXACTEMENT les mêmes valeurs (fichier index.html).
#define BLE_NOM            "CubeSat"
#define UUID_SERVICE       "c178b83b-1c79-453b-98c0-b962552136d4"
#define UUID_TELEMETRIE    "18c0d646-934a-4259-bf4a-9c1dd7317164"
#define UUID_COMMANDE      "e7984ffd-ae08-4fde-891f-b31027903f93"
#define UUID_JOURNAL       "d43ff9c1-1147-4182-9ba2-d22b8d992181"
constexpr uint32_t TELEMETRIE_PERIODE_MS = 500;   // envoi de la télémétrie : 2 fois par seconde
