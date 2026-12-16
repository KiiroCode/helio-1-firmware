// =====================================================================
//  attitude.h — Inclinaison et rotation du cube (MPU6050)
// ---------------------------------------------------------------------
//  Le MPU6050 contient deux capteurs :
//   - un accéléromètre : il mesure la gravité. Au repos, il dit dans
//     quelle direction est le « bas », donc l'inclinaison du cube.
//     Défaut : il est perturbé dès que le cube bouge ou vibre.
//   - un gyroscope : il mesure la vitesse de rotation (degrés/seconde).
//     En additionnant ces vitesses au fil du temps, on suit l'angle.
//     Défaut : la petite erreur s'accumule, l'angle « dérive ».
//
//  Le filtre complémentaire combine les deux :
//     angle = 0,96 × (angle précédent + rotation mesurée par le gyro)
//           + 0,04 × (angle donné par l'accéléromètre)
//  Le gyroscope donne la réactivité, l'accéléromètre corrige la dérive.
//
//  Limite assumée : sans magnétomètre, on ne connaît pas le cap (la
//  rotation autour de l'axe vertical). On n'en a pas besoin ici.
//
//  ORIENTATION : les axes X/Y/Z dépendent de la façon dont le GY-521 est
//  fixé dans le boîtier. Le code suppose la puce à plat, axe Z vers le
//  haut. Si le roulis et le tangage sont inversés, échanger les formules
//  ou les signes ici, puis vérifier avec le moniteur série.
// =====================================================================
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include "config.h"
#include "etat.h"
#include "bus_i2c.h"

namespace attitude {
  inline Adafruit_MPU6050 mpu;
  inline bool     present = false;
  inline uint32_t dernierCalculUs = 0;
  inline uint32_t rotationRapideDepuis = 0;   // 0 = pas de rotation rapide en cours
  constexpr float RAD_EN_DEG = 57.29578f;
}

// Lit un registre du MPU directement (sans la bibliothèque), bus réveillé
// d'abord. Renvoie -1 si la lecture échoue.
inline int mpuLireRegistre(uint8_t reg) {
  busI2CReveiller(ADDR_MPU);
  Wire.beginTransmission(ADDR_MPU);
  Wire.write(reg);
  Wire.endTransmission(false);                 // pas de STOP : la lecture suit
  if (Wire.requestFrom(ADDR_MPU, (uint8_t)1) != 1) return -1;
  return Wire.read();
}

// Démarrage du MPU, robuste au défaut du bus (voir bus_i2c.h) :
//  1) jusqu'à 3 tentatives de mpu.begin(), le bus réveillé avant chacune ;
//  2) chaque réglage est écrit PUIS RELU, et réécrit s'il n'a pas pris :
//     la bibliothèque ne vérifie pas ses écritures, et celles qui suivent
//     ses pauses internes (delay(100)) peuvent être perdues sans bruit ;
//  3) on vérifie que le MPU est bien sorti de veille (registre 0x6B,
//     PWR_MGMT_1 : bit 6 = veille). En veille, il renverrait des zéros.
inline bool attitudeDemarrer() {
  for (int essai = 1; essai <= 3 && !attitude::present; essai++) {
    int rates = busI2CReveiller(ADDR_MPU);
    attitude::present = attitude::mpu.begin(ADDR_MPU, &Wire);
    LOG("[attitude] tentative %d : reveil du bus %d appel(s) rate(s), begin() %s\n",
        essai, rates, attitude::present ? "OK" : "echoue");
  }
  if (!attitude::present) {
    LOG("[attitude] MPU6050 introuvable en 0x%02X\n", ADDR_MPU);
    return false;
  }

  bool ok = false;
  for (int k = 0; k < 5 && !ok; k++) {
    // ±4 g suffit largement pour un objet manipulé à la main.
    busI2CReveiller(ADDR_MPU);
    attitude::mpu.setAccelerometerRange(MPU6050_RANGE_4_G);
    // ±500 °/s : on doit pouvoir mesurer au-delà du seuil de 150 °/s.
    busI2CReveiller(ADDR_MPU);
    attitude::mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    // Filtre interne à 21 Hz : élimine les vibrations des servos.
    busI2CReveiller(ADDR_MPU);
    attitude::mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
    // Sortie de veille, horloge sur le gyroscope X (comme la bibliothèque).
    busI2CReveiller(ADDR_MPU);
    attitude::mpu.enableSleep(false);

    busI2CReveiller(ADDR_MPU);
    ok = attitude::mpu.getAccelerometerRange() == MPU6050_RANGE_4_G &&
         attitude::mpu.getGyroRange() == MPU6050_RANGE_500_DEG &&
         attitude::mpu.getFilterBandwidth() == MPU6050_BAND_21_HZ &&
         (mpuLireRegistre(0x6B) & 0x40) == 0;
  }
  LOG("[attitude] MPU6050 pret, reglages %s (pwr_mgmt_1 = 0x%02X)\n",
      ok ? "verifies" : "NON CONFIRMES", mpuLireRegistre(0x6B) & 0xFF);
  attitude::dernierCalculUs = micros();
  return true;
}

// Lit le capteur et met à jour roulis, tangage, vitesse de rotation.
// Appelée à chaque tour de loop() (environ 100 fois par seconde).
inline void attitudeMettreAJour() {
  if (!attitude::present) return;

  // Plus de 4 ms depuis la dernière lecture (écriture en flash, Bluetooth,
  // écran...) : le bus a pu « s'endormir », on le réveille d'abord, sinon
  // la lecture échouerait et getEvent() rendrait des valeurs fausses.
  if (micros() - attitude::dernierCalculUs > 4000) busI2CReveiller(ADDR_MPU);

  sensors_event_t acc, gyro, temp;
  attitude::mpu.getEvent(&acc, &gyro, &temp);   // accélération en m/s², rotation en rad/s

  // Temps écoulé depuis le calcul précédent, en secondes.
  uint32_t maintenantUs = micros();
  float dt = (maintenantUs - attitude::dernierCalculUs) / 1e6f;
  attitude::dernierCalculUs = maintenantUs;
  if (dt <= 0 || dt > 0.5f) dt = 0.01f;         // garde-fou (premier tour, pause longue)

  float ax = acc.acceleration.x, ay = acc.acceleration.y, az = acc.acceleration.z;

  // Angles donnés par la gravité seule (formules classiques).
  float roulisAcc  = atan2f(ay, az) * attitude::RAD_EN_DEG;
  float tangageAcc = atan2f(-ax, sqrtf(ay * ay + az * az)) * attitude::RAD_EN_DEG;

  // Vitesses de rotation en degrés par seconde.
  float gx = gyro.gyro.x * attitude::RAD_EN_DEG;
  float gy = gyro.gyro.y * attitude::RAD_EN_DEG;
  float gz = gyro.gyro.z * attitude::RAD_EN_DEG;

  // Filtre complémentaire.
  etat.roulis  = FILTRE_ALPHA * (etat.roulis  + gx * dt) + (1 - FILTRE_ALPHA) * roulisAcc;
  etat.tangage = FILTRE_ALPHA * (etat.tangage + gy * dt) + (1 - FILTRE_ALPHA) * tangageAcc;

  // Vitesse de rotation totale, quel que soit l'axe.
  etat.rotationDegS = sqrtf(gx * gx + gy * gy + gz * gz);

  // Cube à l'envers : la gravité tire vers le haut de la puce (Z négatif).
  // 9,81 m/s² = 1 g ; on demande au moins 0,8 g pour être sûr.
  etat.retourne = az < -0.8f * 9.81f;
}

// Renvoie true si le cube tourne trop vite depuis trop longtemps.
inline bool rotationIncontrolee() {
  if (etat.rotationDegS > ROTATION_MAX_DEG_S) {
    if (attitude::rotationRapideDepuis == 0) attitude::rotationRapideDepuis = millis();
    return millis() - attitude::rotationRapideDepuis > ROTATION_DUREE_MS;
  }
  attitude::rotationRapideDepuis = 0;  // la rotation s'est calmée : on remet à zéro
  return false;
}
