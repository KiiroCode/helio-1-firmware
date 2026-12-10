# CubeSat — firmware Arduino (version 2)

## Installer
1. Arduino IDE 2 + paquet **esp32 by Espressif Systems** (version 3.x).
2. Outils › Carte › esp32 › **ESP32C3 Dev Module**, puis Outils › **USB CDC On Boot › Enabled**.
3. Bibliothèques (Croquis › Inclure une bibliothèque › Gérer les bibliothèques) :
   NimBLE-Arduino **2.x** (h2zero), Adafruit SSD1306, Adafruit GFX Library,
   Adafruit MPU6050, Adafruit Unified Sensor, ESP32Servo, BH1750 (Christopher Laws).
4. Ouvrir `cubesat_v2.ino` : les autres fichiers `.h` apparaissent en onglets.

## Version 2 : ce qui change à l'usage
La version 2 corrige les failles relevées par la revue du 10/12/2026
(un commit par correction, voir `git log`). Formats inchangés : la station
sol n'a pas besoin d'être modifiée.
- **Le safe mode survit à une coupure** : débrancher puis rebrancher ne
  suffit plus à en sortir. Il faut l'ordre « Sortir du safe mode » de la
  station sol (ou `x` sur le moniteur série en `MODE_DEV 1`).
- **Boîtier ouvert à la mise sous tension** : traité comme une ouverture
  (journal + effacement des clés en `MODE_DEV 0`), puis safe mode.
- **Un code d'appairage = un seul essai** : après une faute de frappe (ou
  un essai d'un autre appareil), la fenêtre se ferme. Rappuyer sur BOOT
  pour obtenir un nouveau code.
- **Écran** : « BLE » = station authentifiée ; « BLE? » = appareil connecté
  mais pas authentifié (il sera coupé au bout de 60 s).
- Les appairages ratés ne sont journalisés qu'une fois par minute au plus
  (les autres sont comptés sur le moniteur série).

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
