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
- **Un code à chaque connexion** (pas de bonding) : aucune clé n'est
  mémorisée. Après une déconnexion ou une perte de signal, il faut un
  nouveau code. Les deux ordres marchent : BOOT puis connexion, ou
  connexion puis BOOT (l'écran affiche « Appui BOOT » ; 25 s pour appuyer). Les clés d'un ancien firmware sont
  effacées au démarrage : sur l'iPhone, Réglages › Bluetooth › CubeSat ›
  « Oublier cet appareil », une seule fois après la mise à jour.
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
  `r` balayage, `v` lumière / soleil virtuel, `x` sortir du safe mode (essais uniquement),
  `c` calibration des servos (voir ci-dessous).

## Servos : réglage par servo et calibration
Constantes de `config.h` :
- `SERVO1_US_MIN` / `SERVO1_US_MAX` (GPIO7, roulis) et `SERVO2_US_MIN` /
  `SERVO2_US_MAX` (GPIO10, tangage) : impulsion pour 0° et pour 180°.
  Par défaut 500 / 2400 µs. Plage permise : 500 à 2500 µs.
- `SERVO1_INVERSE` / `SERVO2_INVERSE` : `true` pour un servo monté en miroir.
  0° veut toujours dire « panneau replié » et 90° « horizontal ».
- `CALIBRATION_PAS_US` (10 µs) et `SERVO_DETACHE_APRES_MS` (0,5 s).

Comportement : au démarrage, chaque servo reçoit seulement la position
repliée (l'un après l'autre), puis il est détaché. Un servo replié (REPLIÉ,
SAFE) est détaché au bout de 0,5 s : il ne force plus. Il est rattaché à
sa position avant tout mouvement.

**Calibration (MODE_DEV 1, moniteur série, une touche puis Entrée) :**
1. `c` : entrée en calibration. Les panneaux se replient, le suivi s'arrête,
   les ordres de la station sol sont refusés. Le servo 1 est choisi.
2. `1` ou `2` : choisir le servo. Il se met à 0° et garde son signal 3 s
   (`CALIBRATION_TENUE_MS`), puis il est coupé : il ne force jamais plus de
   3 s d'affilée. Chaque touche `1`, `2`, `+`, `-` ou `h` le réalimente pour 3 s.
   L'autre servo se replie et reste coupé.
3. S'il bourdonne, il force contre sa butée : `+` (ou `-`) déplace 0° de 10 µs.
   Recommencer jusqu'à ce qu'il se taise, panneau plaqué contre la face.
4. `h` : le servo choisi va à 90°. Le panneau doit être horizontal. Sinon,
   ajuster `SERVOx_US_MAX` à la main (90° bouge de la moitié du changement).
5. Recopier dans `config.h` la ligne affichée (`constexpr int SERVO1_US_MIN = …;`),
   puis `q` pour quitter et recompiler. Rien n'est gardé en flash.

L'impulsion réelle avance par crans de 19,5 µs (PWM 10 bits) : un appui sur
deux peut ne rien changer. Le moniteur affiche « demandée » et « envoyée ».

**La calibration est liée à la broche, pas au servo.** Après un échange de
connecteurs GPIO7 / GPIO10, ou le remplacement d'un servo (MG90S plus tard),
refaire `c`.

## Capteurs de lumière absents, lumière simulée
- Au démarrage, le moniteur série indique pour chaque BH1750 (0x23 panneau 1,
  0x5C panneau 2) : `present` ou `ABSENT`.
- Panneau sans capteur : il reste en soleil virtuel. « Nouveau balayage » et
  « Mode lumière » (station sol, ou `r` / `v` au clavier) sont refusés pour
  lui : `... panneau N refusee : capteur lumiere absent` au moniteur, et
  événement « Commande refusée » au journal. La station sol affiche
  « capteur absent ». Si un seul capteur manque, l'autre panneau obéit.
- Format inchangé : les bits 5 et 6 (jusque-là inutilisés) de l'octet
  `drapeaux` de la télémétrie signalent le panneau 1 / 2 sans capteur ;
  dans le journal, le détail de « Commande refusée » prend le bit 7
  (capteur absent) et les bits 5 / 6 (panneau concerné).
- `SIMULER_LUMIERE = true` dans `config.h` (accepté seulement avec `MODE_DEV 1`,
  sinon erreur de compilation) : fausse lampe dont la lumière culmine à
  `SIMU_PIC_DEG` (110° panneau 1, 60° panneau 2), avec ±3 % de bruit. Sert à
  tester le balayage 30°–150°, le positionnement et le suivi fin sans les
  BH1750. Écran : `[SIM]` ; moniteur : `lux SIM`. Remettre à `false` ensuite.

## Avant la démo
- `MODE_DEV 0` : l'ouverture du boîtier efface alors les appairages, et les
  commandes clavier de test disparaissent.
- `SURVEILLER_BATTERIE = true`.
- `SIMULER_LUMIERE = false`.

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
