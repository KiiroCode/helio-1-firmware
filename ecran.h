// =====================================================================
//  ecran.h — Affichage sur l'écran OLED 128 × 64
// ---------------------------------------------------------------------
//  L'écran est bicolore : les 16 lignes du haut sont jaunes, le reste
//  est bleu. On s'en sert comme d'un bandeau : en haut le MODE, en bas
//  les détails.
//
//  La bibliothèque Adafruit_SSD1306 dessine d'abord dans une mémoire
//  tampon, puis display() envoie tout d'un coup à l'écran. On redessine
//  5 fois par seconde : assez pour un affichage vivant, sans encombrer
//  le bus I2C partagé avec le MPU et les capteurs de lumière.
//
//  La police par défaut ne connaît pas les accents : les textes à
//  l'écran sont écrits sans accents.
// =====================================================================
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "config.h"
#include "etat.h"
#include "panneaux.h"   // calibration des servos, capteurs de lumière
#include "bus_i2c.h"    // réveil du bus avant d'écrire (défaut de la plaque d'essai)

namespace ecran {
  inline Adafruit_SSD1306 oled(128, 64, &Wire, -1);  // -1 : pas de broche de reset
  inline bool present = false;
  inline uint32_t prochainRafraichissement = 0;
  // Message prioritaire temporaire (ex. : consignes du reset usine).
  inline const char* titreMessage = nullptr;
  inline const char* texteMessage = nullptr;
  inline uint32_t finMessage = 0;
}

inline bool ecranDemarrer() {
  // Premier échange depuis la mise sous tension : le bus sort d'un long
  // silence, les premières commandes d'initialisation seraient perdues.
  busI2CReveiller(ADDR_ECRAN);
  ecran::present = ecran::oled.begin(SSD1306_SWITCHCAPVCC, ADDR_ECRAN);
  if (!ecran::present) { LOG("[ecran] introuvable en 0x%02X\n", ADDR_ECRAN); return false; }
  ecran::oled.clearDisplay();
  ecran::oled.setTextColor(SSD1306_WHITE);
  ecran::oled.display();
  return true;
}

// Affiche un message prioritaire pendant `dureeMs`.
inline void ecranMessage(const char* titre, const char* texte, uint32_t dureeMs) {
  ecran::titreMessage = titre;
  ecran::texteMessage = texte;
  ecran::finMessage = millis() + dureeMs;
}

// Bandeau jaune du haut : un titre, et « BLE » si une station de
// confiance est connectée, « BLE? » si un appareil est connecté mais pas
// (encore) authentifié.
inline void dessinerBandeau(const char* titre) {
  Adafruit_SSD1306& d = ecran::oled;
  d.setTextSize(1);
  d.setCursor(0, 4);
  d.print(titre);
  if (etat.stationAuthentifiee)   { d.setCursor(110, 4); d.print("BLE"); }
  else if (etat.stationConnectee) { d.setCursor(104, 4); d.print("BLE?"); }
}

inline void dessinerDemarrage() {
  Adafruit_SSD1306& d = ecran::oled;
  dessinerBandeau("DEMARRAGE");
  d.setTextSize(2);
  d.setCursor(0, 22);  d.print("HELIO-1");
  d.setTextSize(1);
  d.setCursor(0, 44);  d.printf("Demarrage n%u", etat.nbDemarrages);
  d.setCursor(0, 54);  d.printf("Cause reset : %u", etat.causeReset);
}

inline void dessinerAppairage() {
  Adafruit_SSD1306& d = ecran::oled;
  dessinerBandeau("APPAIRAGE");
  d.setTextSize(1);
  d.setCursor(0, 18);  d.print("Code a saisir :");
  d.setTextSize(3);                               // 6 chiffres de 18 px = 108 px
  d.setCursor(10, 30); d.printf("%06lu", (unsigned long)etat.codeAppairage);
  d.setTextSize(1);
  uint32_t reste = (etat.finFenetreMs > millis()) ? (etat.finFenetreMs - millis()) / 1000 : 0;
  d.setCursor(0, 56);  d.printf("Fin dans %lu s", (unsigned long)reste);
}

// Un appareil demande un code alors que la fenêtre est fermée : un appui
// sur BOOT affichera le code qu'il attend (voir liaison.h).
inline void dessinerDemandeAppairage() {
  Adafruit_SSD1306& d = ecran::oled;
  dessinerBandeau("APPAIRAGE");
  d.setTextSize(1);
  d.setCursor(0, 18);  d.print("Un appareil demande");
  d.setCursor(0, 28);  d.print("un code.");
  d.setTextSize(2);
  d.setCursor(0, 44);  d.print("Appui BOOT");
}

inline void dessinerSafe() {
  Adafruit_SSD1306& d = ecran::oled;
  dessinerBandeau("SAFE MODE");
  d.setTextSize(1);
  int y = 18;
  uint8_t c = etat.causesSafe;
  if (c & Cause::ROTATION)  { d.setCursor(0, y); d.print("- rotation"); y += 9; }
  if (c & Cause::BATTERIE)  { d.setCursor(0, y); d.print("- batterie faible"); y += 9; }
  if (c & Cause::COUVERCLE) { d.setCursor(0, y); d.print("- boitier ouvert"); y += 9; }
  if (c & Cause::TENSION)   { d.setCursor(0, y); d.print("- tension anormale"); y += 9; }
  if (c & Cause::DEMARRAGE) { d.setCursor(0, y); d.print("- plantage"); y += 9; }
  d.setCursor(0, 56); d.print("Attente station sol");
}

inline void dessinerNominal() {
  Adafruit_SSD1306& d = ecran::oled;
  dessinerBandeau(nomMode(etat.mode));
  d.setTextSize(1);
  d.setCursor(0, 18);
  d.printf("Roulis %+4.0f Tang %+4.0f", etat.roulis, etat.tangage);
  for (int i = 0; i < 2; i++) {
    d.setCursor(0, 28 + 10 * i);
    if (!lumiereDisponible(i))    d.printf("P%d %3u deg sans capt", i + 1, etat.angleServo[i]);
    else if (etat.suitLumiere[i]) d.printf("P%d %3u deg %5.0f lx", i + 1, etat.angleServo[i], etat.lux[i]);
    else                          d.printf("P%d %3u deg  virtuel", i + 1, etat.angleServo[i]);
  }
  d.setCursor(0, 56);
  d.printf("Bat %.2f V", etat.vbat_mV / 1000.0f);
  // [SIM] : lumière simulée (SIMULER_LUMIERE), les « lx » ne sont pas mesurés.
  if (etat.pointage == Pointage::SOLEIL_VIRTUEL) { d.setCursor(80, 56); d.print("[VIRT]"); }
  else if (SIMULER_LUMIERE)                      { d.setCursor(86, 56); d.print("[SIM]"); }
}

// Calibration des servos (commande « c ») : le servo choisi, son angle,
// l'impulsion de la position repliée (demandée / réellement envoyée).
inline void dessinerCalibration() {
  Adafruit_SSD1306& d = ecran::oled;
  int i = calibration::servo;
  int repli = impulsionPour(i, 0);
  dessinerBandeau("CALIBRATION");
  d.setTextSize(1);
  d.setCursor(0, 18); d.printf("Servo %d (GPIO%u) %s", i + 1, panneaux::p[i].broche, i == 0 ? "roul" : "tang");
  d.setCursor(0, 28); d.printf("Angle %3u deg", etat.angleServo[i]);
  d.setCursor(0, 38); d.printf("0 deg = %d us", repli);
  d.setCursor(0, 47); d.printf("envoye  %d us", impulsionEnvoyee(repli));
  d.setCursor(0, 56); d.print("1 2 + - h q");
}

// À appeler à chaque tour de loop() : ne redessine que 5 fois par seconde.
inline void ecranMettreAJour() {
  if (!ecran::present || millis() < ecran::prochainRafraichissement) return;
  ecran::prochainRafraichissement = millis() + 200;

  Adafruit_SSD1306& d = ecran::oled;
  d.clearDisplay();

  if (ecran::titreMessage && millis() < ecran::finMessage) {   // message prioritaire
    dessinerBandeau(ecran::titreMessage);
    d.setTextSize(1);
    d.setCursor(0, 24);
    d.print(ecran::texteMessage);
  } else if (calibration::actif) {
    dessinerCalibration();
  } else if (etat.appairageDemande && !etat.fenetreAppairage) {
    dessinerDemandeAppairage();
  } else if (etat.fenetreAppairage) {
    dessinerAppairage();
  } else if (etat.mode == Mode::DEMARRAGE) {
    dessinerDemarrage();
  } else if (etat.mode == Mode::SAFE) {
    dessinerSafe();
  } else {
    dessinerNominal();
  }
  // Sans MPU (lu à chaque tour), le bus reste muet 200 ms entre deux
  // images : on le réveille, sinon le début de l'image serait perdu.
  busI2CReveiller(ADDR_ECRAN);
  d.display();
}
