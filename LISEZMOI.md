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

## État au 16 décembre 2026 (pour reprendre)
Plaque d'essai alimentée par l'USB du PC, **sans batterie** (ni TP4056, ni MT3608, ni 1N5819).

| Élément | Branchement actuel | État |
|---|---|---|
| Écran OLED (0x3C), MPU6050 GY-521 (0x68) | I2C SDA = GPIO5, SCL = GPIO6, VCC = 3V3 | OK |
| BH1750 GY-302 gauche (0x23, ADDR → GND) | même bus | répond, **barrettes non soudées** |
| BH1750 GY-302 avant (0x5C, ADDR → 3V3) | même bus | **ne répond pas : barrettes non soudées** |
| Servo 1 MG90S | signal GPIO7, alimentation broche 5V (USB) | OK (essais `t1`, `l1`) |
| Servo 2 MG90S | signal GPIO10 (était sur GPIO8 par erreur, corrigé le 16/12) | OK (essai `t2`) |
| Condensateur 1000 µF 10 V | en parallèle sur l'alimentation des servos | en place |
| Couvercle | GPIO1 relié à GND par un cavalier (pas de bouton) | OK, pas de safe mode |
| INT du MPU | non câblé (le code ne l'utilise pas) | écart au dossier, sans effet |
| Buzzer, LED, pont de mesure batterie | non câblés | — |

Points ouverts : souder les deux GY-302 ; GPIO2 mesurée tirée vers une alimentation
alors que rien n'y est branché (à vérifier) ; défaut du bus I2C après un silence (voir
plus bas). Tableau complet des essais : `TESTS.md`.

## Sécurité des servos pendant les essais sur USB
Règles : un seul servo à la fois, mouvements courts, jamais 0° ni 180°, signal coupé
après chaque mouvement. Dans `config.h` :
- `SERVO_ANGLE_MIN = 60`, `SERVO_ANGLE_MAX = 120` : bornes appliquées à la cible
  (`viser()`) ET à l'impulsion (`impulsionPour()`). « Replié » vaut donc 60°.
- `VERROU_SERVOS = true` : **aucune impulsion au démarrage**. Les modes s'enchaînent
  avec des angles virtuels (`servo ... verrou` sur le moniteur). Seule une commande
  d'essai autorise UN servo, quelques secondes. À remettre à `false` seulement avec la
  batterie et le MT3608.
- `SERVO_DETACHE_APRES_MS = 500` : signal coupé 0,5 s après chaque arrivée
  (par `ledcWrite(broche, 0)`, jamais `detach()` : voir `panneaux.h`).

Commandes du moniteur série (115200 bauds, lettre puis chiffre, puis Entrée) :
- `t1` / `t2` : essai bref du servo 1 / 2 : 90° → 70° → 110° → 90° (≈ 2 s, 3 s maximum) ;
- `l1` / `l2` : ce servo seul suit la lumière pendant 10 s (mode NOMINAL, pointage
  lumière, capteur présent) ;
- `k` : coupure immédiate des deux servos ;
- `c` (calibration) est refusée tant que les bornes interdisent 0°.

## Défaut du bus I2C et `bus_i2c.h`
Sur la plaque actuelle, après plus de ~5 ms sans échange, aucun module n'acquitte les
premiers échanges pendant ~1 ms. Ce n'est ni le MPU, ni le code, ni le contrôleur de
l'ESP32 (mesures dans `TESTS.md`). Sans précaution, la bibliothèque du MPU échouait à
chaque démarrage (« MPU6050 introuvable »).
`bus_i2c.h` réveille le bus avant un échange qui suit un silence, et le MPU relit ses
réglages pour les vérifier. Les appels ratés sont comptés : `i2c N` à la fin de la ligne
d'état. **Sur un bus sain, N reste à 0** : c'est le critère pour valider la réparation
matérielle (soudure des GY-302, câblage).

## Procédure de test sur la plaque
1. Compiler et téléverser (Arduino IDE : « ESP32C3 Dev Module », USB CDC On Boot
   Enabled ; ou `arduino-cli` avec le FQBN `esp32:esp32:esp32c3:CDCOnBoot=cdc`).
2. Moniteur série à 115200 bauds. Au démarrage, vérifier : `MPU6050 pret, reglages
   verifies`, `capteur lumiere panneau 1/2 : present`, `VERROU actif`.
3. Ligne d'état chaque seconde : mode, roulis/tangage, rotation, lux, angles, verrou,
   `i2c N`.
4. Écran : bandeau du mode, roulis/tangage, P1/P2, code d'appairage après `a`.
5. MPU : au repos, valeurs stables ; tourner la plaque dans un seul sens à plus de
   150 °/s pendant plus de 2 s (≈ 1 tour en 2 s, câble USB tenu) → `[mode] SAFE` ; `x`
   pour en sortir.
6. BH1750 : la lampe du téléphone sur un capteur fait monter SA valeur.
7. Servos (bras libres, un à la fois) : `t1`, `t2`, puis `l1` / `l2` ; `k` en cas de doute.
8. Commandes `s`, `a`, `r`, `v`, `x` ; reset usine (BOOT 10 s puis cube retourné 3 s).
9. BLE avec l'iPhone : appairage avec le code de l'OLED, puis lecture sans appairage,
   hors fenêtre, mauvais code, rejeu (nRF Connect).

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
- Avec la batterie et le MT3608 seulement : `VERROU_SERVOS = false`, puis élargir
  `SERVO_ANGLE_MIN/MAX` après une calibration (`c`) des MG90S.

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
