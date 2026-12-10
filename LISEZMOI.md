# CubeSat — firmware Arduino

## Installer
1. Arduino IDE 2 + paquet **esp32 by Espressif Systems** (version 3.x).
2. Outils › Carte › esp32 › **ESP32C3 Dev Module**, puis Outils › **USB CDC On Boot › Enabled**.
3. Bibliothèques (Croquis › Inclure une bibliothèque › Gérer les bibliothèques) :
   NimBLE-Arduino **2.x** (h2zero), Adafruit SSD1306, Adafruit GFX Library,
   Adafruit MPU6050, Adafruit Unified Sensor, ESP32Servo, BH1750 (Christopher Laws).
4. Ouvrir `cubesat_v2.ino` : les autres fichiers `.h` apparaissent en onglets.

## Premier essai sur table, sans batterie
- Dans `config.h` : `SURVEILLER_BATTERIE = false` (sinon : safe mode immédiat).
- Garder `MODE_DEV 1` : moniteur série à 115200 bauds, une ligne d'état par seconde.
- Commandes clavier dans le moniteur série : `s` buzzer, `a` appairage,
  `r` balayage, `v` lumière / soleil virtuel, `x` sortir du safe mode (essais uniquement).

## Avant la démo
- `MODE_DEV 0` : l'ouverture du boîtier efface alors les appairages, et les
  commandes clavier de test disparaissent.
- `SURVEILLER_BATTERIE = true`.

## Ce qui n'a pas pu être testé
Le code a été écrit et vérifié sans le matériel ni les vraies bibliothèques
(contrôle de syntaxe uniquement). Points à surveiller à la première compilation :
- **NimBLE-Arduino** : le code suit l'API de la version 2.x (rappels avec
  `NimBLEConnInfo&`). Avec une version 1.x, les signatures diffèrent.
- **ESP32Servo + buzzer** : les deux utilisent le périphérique LEDC. Le buzzer
  a maintenant son propre canal (`CANAL_LEDC_BUZZER = 5` dans `config.h`),
  que ESP32Servo ne prend pas. Si le buzzer ou un servo ne marche pas,
  c'est quand même la première piste.
- **Sens des axes** : selon la position du GY-521 dans le boîtier, inverser
  `SENS_ROULIS` / `SENS_TANGAGE` dans `config.h`, ou les formules d'`attitude.h`.

## Format des échanges avec la station sol
- Télémétrie : 24 octets (`struct Telemetrie`, `liaison.h`).
- Commande : 4 octets `[code][compteur, 2 octets little endian][paramètre]`.
- Journal : 129 octets (`struct Journal`, `journal.h`).
