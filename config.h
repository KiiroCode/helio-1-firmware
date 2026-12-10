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
constexpr int SERVO_PULSE_MIN_US = 500;   // largeur d'impulsion pour 0°  (SG90 typique)
constexpr int SERVO_PULSE_MAX_US = 2400;  // largeur d'impulsion pour 180°
constexpr int ANGLE_REPLIE       = 0;     // panneau plaqué contre la face
constexpr int ANGLE_DEPLOYE      = 90;    // panneau à l'horizontale
constexpr int ANGLE_SUIVI_MIN    = 30;    // limites du suivi de la lumière
constexpr int ANGLE_SUIVI_MAX    = 150;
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
constexpr uint32_t DELAI_AUTHENTIFICATION_MS = 60000; // connecté sans s'authentifier : coupé au bout de 60 s
constexpr uint32_t JOURNAL_REFUS_INTERVALLE_MS = 60000; // au plus 1 « appairage refusé (sans code) » journalisé par minute
constexpr uint8_t  APPAREILS_MAX         = 2;     // stations sol appairées au maximum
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
