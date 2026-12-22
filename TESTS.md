# Tests sur carte — HELIO-1, firmware v2

Le projet s'appelait « CubeSat » jusqu'au 21/12/2026 : les relevés antérieurs gardent l'ancien nom.

Règle : un test n'est marqué **OK** que si la preuve est dans la sortie série (ou dans la
sortie du script de test, pour le BLE côté PC). **EN ATTENTE** = demande une action
physique ou un choix reporté. **KO** = résultat mesuré différent de l'attendu.

# Session du 20 décembre 2026 (après soudure des GY-302)

Banc : ESP32-C3 SuperMini sur l'USB du PC (COM5), sans batterie (ni TP4056, MT3608,
interrupteur, 1N5819). I2C SDA = GPIO5, SCL = GPIO6, modules en 3V3 : écran OLED 0,96"
128×64 (0x3C), accéléromètre en 0x68, BH1750 gauche 0x23 (ADDR → GND) et avant 0x5C
(ADDR → 3V3), **barrettes soudées**. MG90S : signal GPIO7 (servo 1) et GPIO10 (servo 2),
broche 5V, 1000 µF 10 V en parallèle. GPIO1 relié à GND par un cavalier (couvercle fermé).
Firmware : `487a98b` + commentaire de `bus_i2c.h` mis à jour (cause du défaut trouvée).
Outils : arduino-cli 1.6.0, core esp32 3.3.12, FQBN `esp32:esp32:esp32c3:CDCOnBoot=cdc`.
Sketchs d'essai temporaires : hors du dépôt (dossier temporaire du PC), jamais commités.

## Soudures BH1750

| Mesure (sketch temporaire, 100 kHz) | Gauche 0x23 | Avant 0x5C | Critère | Statut |
|---|---|---|---|---|
| Scan I2C, 3 tours | présent | présent | 0x23, 0x3C, 0x5C, 0x68 distincts | OK |
| 500 lectures haute résolution, bus actif | 0 erreur I2C, 0 aberrante (0 / 65535) ; 46,7 lx | 0 erreur, 0 aberrante ; 45,0–46,7 lx | 0 erreur | OK |
| 500 lectures espacées de 25 ms | 0 erreur, 0 aberrante ; 46,7 lx | 0 erreur, 0 aberrante ; 45,8–47,5 lx | 0 erreur | OK |
| Tenue : modules bougés pendant la lecture continue (466 lectures) | 0 erreur | 0 erreur | 0 erreur | OK |
| Ombre (main sur les deux) | 7,5–16 lx | 7,5–17 lx | baisse nette | OK |
| Lampe de l'iPhone sur le gauche seul | **1 100–1 287 lx** | 44–804 lx (débord de la lampe) | le gauche monte le plus | OK |
| Lampe de l'iPhone sur l'avant seul | 15 lx | **830–851 lx** | l'avant monte, le gauche reste bas | OK |
| Pas d'inversion gauche / avant | 0x23 = panneau 1 (gauche) dans `config.h` | 0x5C = panneau 2 (avant) | correspondance | OK |

**Bus I2C après soudure** : 0 échange raté après 0, 5, 10, 50 et 300 ms de silence (contre
3 à 9 le 16/12). Le défaut du bus venait des GY-302 non soudés. Compteur `i2c` du firmware :
0 ou 1 au démarrage, puis stable.

## Récapitulatif du 20/12/2026

| Test | Résultat attendu | Résultat obtenu (preuve) | Statut | Date |
|---|---|---|---|---|
| Chaîne de compilation et port | outils, bibliothèques, carte détectés | arduino-cli 1.6.0, esp32 3.3.12, toutes les bibliothèques ; COM5 | OK | 20/12 |
| Accéléromètre : identité | WHO_AM_I accepté par la bibliothèque | **WHO_AM_I = 0x68** (3 lectures) : se comporte comme un MPU6050, accepté par Adafruit_MPU6050 sans modification (un MPU-9250 répondrait 0x71, un MPU-6500 0x70) | OK | 20/12 |
| Accéléromètre : démarrage | trouvé, réglages appliqués | `tentative 1 : reveil du bus 0 appel(s) rate(s), begin() OK`, `reglages verifies (pwr_mgmt_1 = 0x01)` | OK | 20/12 |
| Accéléromètre : repos | valeurs stables | roulis −0,2 à +0,4°, tangage +5,1 à +5,6°, rotation 2–3 °/s (dérive du gyroscope) | OK | 20/12 |
| Accéléromètre : rotation → SAFE | > 150 °/s pendant 2 s → `[mode] SAFE` | reporté : tourner la plaque assez vite la décâblerait ; à faire dans le boîtier | EN ATTENTE | — |
| Écran | affichage complet, non tronqué | vu par l'utilisateur : complet et lisible (0,96" 128×64, pas de troncature) | OK | 20/12 |
| BH1750 dans le firmware | les deux `present`, lux cohérents | `capteur lumiere panneau 1 (0x23) : present`, `panneau 2 (0x5C) : present` ; 26–56 lx dans la pièce | OK | 20/12 |
| Servo 1 `t1` | 90° → 70° → 110° → 90°, coupé | 1450 → 1238 → 1661 → 1450 µs, `essai termine, signal coupe` ; mouvement vu | OK | 20/12 |
| Servo 2 `t2` | idem sur GPIO10 | mêmes impulsions, coupé ; mouvement vu | OK | 20/12 |
| Suivi `l1` / `l2` | balayage 60–120°, coupure à 10 s | balayage complet, lumière uniforme → soleil virtuel (servo 1 à 90°, servo 2 à 85° pour un tangage de +5°), `fin de l'autorisation` à 10,0 s ; aucun redémarrage ; mouvements vus | OK | 20/12 |
| Couvercle ouvert → SAFE | SAFE cause couvercle | cavalier GPIO1 retiré : `evt=5`, `[mode] SAFE (causes 0x04)`, `couv 1` | OK | 20/12 |
| SAFE mémorisé après coupure | reprise du SAFE au démarrage | cavalier remis (`evt=6`), reset : `safe mode en cours avant la coupure (causes 0x04)` puis `[mode] SAFE` | OK | 20/12 |
| Commande `x` | sortie du SAFE | `evt=4 detail=1`, DEPLOIEMENT → NOMINAL | OK | 20/12 |
| Commandes `s`, `a`, `r`, `v` | effets attendus | `buzzer coupe` / `buzzer actif` ; `debut du balayage` ; `soleil virtuel` / `lumiere` ; `evt=7 fenetre d'appairage ouverte` | OK | 20/12 |
| Reset usine | BOOT 10 s + module retourné 3 s | `evt=13` (clés effacées), `evt=14`, redémarrage logiciel (cause 3) | OK | 20/12 |
| BLE : appairage iPhone (code OLED) | liaison chiffrée et authentifiée | nRF Connect : connexion, BOOT, code → `evt=8`, `liaison chiffree et authentifiee` | OK | 20/12 |
| BLE : commandes authentifiées | règles de mode respectées | compteurs 102–105 : « Déployer » refusé en NOMINAL (`evt=11`), « Replier » puis « Déployer » acceptés (`evt=10`) | OK | 20/12 |
| BLE : lecture sans appairage | refusée | iPhone, « Annuler » au code : `evt=9 detail=3`, déconnexion | OK | 20/12 |
| BLE : hors fenêtre | refusé | connexion sans BOOT : `demande d'appairage`, `evt=9 detail=3` | OK | 20/12 |
| BLE : mauvais code, fenêtre ouverte | refusé, fenêtre refermée | BOOT puis code faux : `appairage refuse`, déconnexion | OK | 20/12 |
| BLE : rejeu | 2e envoi identique refusé | PC (code OLED saisi) : `05E80300` → `evt=10 detail=5` (`compteur 1000 : OK`), même trame → **`evt=12 detail=5`** | OK | 20/12 |

Points ouverts (sans effet sur les tests) :
- GPIO2 : toujours ≥ 2,84 V quel que soit le tirage interne, rien n'y est branché d'après la
  plaque ; à mesurer au multimètre (et vérifier si c'est la carte elle-même).
- INT de l'accéléromètre : GPIO0 se comporte comme une broche libre (ne suit pas une sortie
  push-pull) ; à vérifier si le fil est bien sur GPIO0. Le code n'utilise pas INT.

# Session du 16 décembre 2026 (historique)

Banc du **16 décembre 2026** : ESP32-C3 SuperMini sur l'USB du PC (COM5), pas de
batterie, pas de TP4056 / MT3608 / 1N5819. Écran, MPU6050 et deux GY-302 (BH1750) sur
l'I2C (SDA = GPIO5, SCL = GPIO6). Deux MG90S sur GPIO7 / GPIO10, alimentés par la broche 5V
(USB), 1000 µF en parallèle. Couvercle : GPIO1 relié à GND (lu BAS = fermé).

Firmware : copie de travail basée sur `f4647b1`, avec :
- le verrou et les bornes des servos (`VERROU_SERVOS`, `SERVO_ANGLE_MIN/MAX`) ;
- le réveil du bus I2C (`bus_i2c.h`), voir « Défaut du bus I2C » plus bas.

Compilé avec arduino-cli 1.6.0, core esp32 3.3.12, FQBN `esp32:esp32:esp32c3:CDCOnBoot=cdc`.

## Récapitulatif (série 2, après le réveil du bus I2C)

| # | Test | Résultat attendu | Résultat obtenu (preuve) | Statut |
|---|------|------------------|--------------------------|--------|
| 1 | Chaîne de compilation | arduino-cli, core esp32, bibliothèques présents | arduino-cli 1.6.0, esp32 3.3.12, NimBLE 2.6.0, SSD1306 2.5.18, MPU6050 2.2.9, ESP32Servo 3.2.1, BH1750 1.3.0 | OK |
| 2 | Port série | carte détectée | `COM5 serial ESP32 Family Device` | OK |
| 3 | Scan I2C (4 adresses) | 0x3C, 0x68, 0x23, 0x5C répondent | 0x3C, 0x68 et 0x23 répondent ; **0x5C ne répond plus** (3 démarrages de suite). Le matin, c'était l'inverse : 0x5C par intermittence, 0x23 jamais | KO |
| 4 | Bus I2C sain | 0 appel raté | compteur `i2c` : 20 au démarrage, +18 en 35 s de fonctionnement (défaut absorbé par le réveil, voir plus bas) | KO |
| 5 | Compilation du firmware | sans erreur | 688 517 octets (52 %) ; seul avertissement : `NimBLEService::start()` obsolète (déjà présent avant) | OK |
| 6 | Démarrage sans impulsion servo | aucun servo alimenté en signal | `[servos] VERROU actif` ; `servo 60 60 verrou` ; aucune ligne `attache` avant la 1re commande d'essai | OK |
| 7 | Écran détecté | pas de message `[ecran] introuvable` | aucun message d'erreur écran | OK |
| 8 | Écran : affichage correct | textes lisibles, modes, code d'appairage | confirmé à l'œil : écran NOMINAL conforme. Réserve : une fois noir au démarrage avec le même firmware ; test forcé (blanc, damier, texte) parfait, 25 commandes d'allumage acquittées du 1er coup | OK (à revérifier) |
| 9 | MPU initialisé | MPU trouvé, réglages appliqués | `tentative 1 : reveil du bus 4 appel(s) rate(s), begin() OK` ; `reglages verifies (pwr_mgmt_1 = 0x01)` ; identique sur 4 démarrages | OK |
| 10 | MPU : valeurs cohérentes au repos | roulis / tangage stables, rotation ≈ 0 | sur 35 s, servos en mouvement compris : roulis −1,0 à −1,2°, tangage +5,8 à +6,0° (plaque pas tout à fait horizontale ?), rotation 3 °/s constante (dérive normale d'un gyroscope non calibré, seuil SAFE à 150 °/s) | OK |
| 11 | MPU : rotation → SAFE | > 150 °/s pendant 2 s → `[mode] SAFE` | 2 essais non concluants : rotation réelle mesurée 27 à 69 °/s (sous le seuil) ; câble USB déconnecté pendant les 2 essais (redémarrage, cause 1 = mise sous tension, pas de SAFE mémorisé) | EN ATTENTE |
| 12 | BH1750 : lecture des deux capteurs | valeurs en lux sur 0x23 et 0x5C | 0x23 : `present`, 29 à 45 lux (lumière de la pièce) ; 0x5C : `ABSENT` | KO |
| 13 | BH1750 : réaction à la lampe | la valeur du capteur éclairé monte | aucune montée ; pendant l'essai, les deux capteurs ont cessé de répondre (41 lectures sur 41 ratées), puis 0x5C ou 0x23 revient selon les manipulations ; un module est tombé de sa barrette | KO (souder) |
| 14 | Servo 1 : essai bref `t1` | 90° → 70° → 110° → 90°, < 3 s, puis signal coupé | après recâblage : 1450 → 1238 → 1661 → 1450 µs entre 1,2 et 3,0 s, `essai termine, signal coupe` à 3,3 s ; **mouvement vu par l'utilisateur**, sans grognement | OK |
| 15 | Servo 2 : essai bref `t2` | idem sur GPIO10 | fil bleu déplacé de GPIO8 vers GPIO10 ; mêmes impulsions entre 5,1 et 6,9 s, signal coupé à 7,1 s ; **mouvement vu par l'utilisateur** ; aucun redémarrage, compteur `i2c` inchangé | OK |
| 16 | Arrêt d'urgence `k` | coupure immédiate pendant un essai | séries 1 et 2 : coupure 0,1 s après `k` (`ARRET D'URGENCE (k), signal coupe`) | OK |
| 17 | Un seul servo à la fois | `t2` refusé pendant `t1` ; l'autre servo coupé | `[essai] refuse : un essai est deja en cours` | OK |
| 18 | Bornes 60°–120° | aucune impulsion hors 1133–1766 µs | impulsions envoyées : 1133 à 1766 µs uniquement ; calibration `c` refusée : `hors des bornes 60-120 deg` | OK |
| 19 | Pas de chute de tension pendant les essais servo | pas de redémarrage | temps continu, aucune ligne `=== CubeSat ===` en cours d'essai ; cause du démarrage = 11 (reset USB volontaire), jamais 9 (brownout). *Grognement / échauffement : à vérifier à l'oreille et au toucher* | OK |
| 20 | Suivi de la lumière `l1` | balayage puis suivi, servo 1 seul, coupé au bout de 10 s | autorisé à 5,1 s ; balayage 60→120° ; `lumiere trouvee a 110 deg (45 lux)` ; ajustements 115°, 120° ; signal coupé après chaque arrêt ; `fin de l'autorisation du servo 1 : signal coupe` à 15,1 s  ; 2e essai (après recâblage, utilisateur présent) : balayage 60→120°, `lumiere trouvee a 60 deg (46 lux)`, puis lumière perdue (0 lux), nouveau balayage interrompu net à 10,0 s (`fin de l'autorisation`, servo arrêté à 98°) | OK |
| 21 | Suivi `l2` | idem servo 2 | refus correct : `l2 refuse : capteur lumiere absent (0x5C)` | EN ATTENTE |
| 22 | Reprise sans saut | un essai repart de la vraie position du servo | `t1` après `l1` : `depart a 120 deg`, descente progressive vers 90° | OK |
| 23 | Commande `s` | bascule buzzer | `buzzer coupe` puis `buzzer actif` | OK |
| 24 | Commande `a` | fenêtre d'appairage ouverte, événement 7 | `[journal] evt=7` ; `[ble] fenetre d'appairage ouverte` (code visible sur l'OLED uniquement) | OK |
| 25 | Commande `r` | balayage relancé ; refus pour un panneau sans capteur | panneau 1 : `debut du balayage` ; panneau 2 refusé, `evt=11 detail=197` (0xC5 : capteur absent, panneau 2, code 5) | OK |
| 26 | Commande `v` | soleil virtuel ↔ lumière | `pointage : soleil virtuel` ; puis `pointage : lumiere` + refus du panneau 2 (`detail=196`, 0xC4) | OK |
| 27 | Commande `x` | sortie du safe mode | hors SAFE : sans effet (attendu) ; à refaire en SAFE après le test 11 | EN ATTENTE |
| 28 | Saisie invalide | message d'aide | `t3` → `t doit etre suivi de 1 ou 2` | OK |
| 29 | Reset usine | BOOT 10 s puis cube retourné 3 s → effacement, redémarrage | BOOT + retournement | EN ATTENTE |
| 30 | BLE : lecture sans appairage | refus « Insufficient Authentication » | PC (bleak) : lecture télémétrie, lecture journal, abonnement, écriture commande → 4 refus `Insufficient Authentication` ; aucune commande exécutée | OK |
| 31 | BLE : appareil connecté sans s'authentifier | coupé au bout de 60 s | connecté à 6,0 s, `connexion jamais authentifiee : coupee` à 66,0 s | OK |
| 32 | BLE : appairage hors fenêtre | code inconnu → échec | PC (WinRT, code inventé) : `demande d'appairage : appuyez sur BOOT` ; `FAILED` ; `evt=9 detail=3` ; 2e refus compté, non journalisé (1 par minute) | OK |
| 33 | BLE : mauvais code, fenêtre ouverte | échec, fenêtre refermée après 1 essai | `a`, code 123456 → `FAILED`, `evt=9 detail=3` ; essai suivant → `demande d'appairage : appuyez sur BOOT` (fenêtre bien refermée) | OK |
| 34 | BLE : appairage avec le code de l'OLED (iPhone) | liaison chiffrée et authentifiée | iPhone 15 + Bluefy | EN ATTENTE |
| 35 | BLE : rejeu d'une commande | `evt=12` (COMMANDE_REJOUEE), commande non exécutée | liaison authentifiée (test 34) puis nRF Connect | EN ATTENTE |

Les tests BLE 30 à 33 ont été faits avec le firmware de la série 1 (sans `bus_i2c.h`) :
le code Bluetooth n'a pas changé depuis.

## Observations de la fin de séance

- Les GY-302 changent d'état à chaque manipulation de la plaque (0x23 présent puis absent,
  0x5C absent puis présent) : contact des barrettes non soudées.
- Quand 0x5C était « présent » par intermittence, le MPU donnait une mesure fausse
  environ toutes les 2 s, plaque immobile (`rot 467` une ligne sur deux, roulis/tangage qui
  sautent de 2°). Après un redémarrage avec 0x5C absent : mesures stables, compteur `i2c`
  figé. Le module mal branché perturbe donc aussi le bus. Ces mesures isolées ne
  déclenchent pas de SAFE (il faut 2 s continues au-dessus de 150 °/s).
- Le câble USB s'est déconnecté deux fois en tournant la plaque : la carte redémarre
  (cause 1). Prise USB-C de la SuperMini à vérifier.

## Analyse de la vidéo de la plaque (IMG_9848, 16/12/2026) et mesures des broches

Images extraites de la vidéo (36 s) et zoomées, complétées par des mesures électriques
(tension ADC des broches GPIO0 à 4 libre / tirée vers le bas / tirée vers le haut).

| # | Constat | Preuve | Gravité |
|---|---------|--------|---------|
| V1 | **GY-302 (BH1750) non soudés** : posés à plat au bord de la plaque, broches juste enfoncées dans les trous du module | vidéo ; capteurs qui apparaissent / disparaissent à chaque manipulation | **bloquant** (capteurs de lumière, et perturbation du bus I2C) |
| V2 | **[CORRIGÉ]** **Signal du servo 2 (fil bleu) sur GPIO8** au lieu de GPIO10 (déplacé par l'utilisateur, essai `t2` OK ensuite). Colonne gauche de la SuperMini : vert GPIO5, vert GPIO6, blanc GPIO7, **bleu GPIO8**, puis GPIO9, 10, 20, 21 vides | vidéo (zoom) ; le fil bleu rejoint le connecteur orange-rouge-marron d'un servo | **bloquant** pour le servo 2 ; GPIO8 est aussi une broche de démarrage (LED de la carte) |
| V3 | **GPIO2 reliée directement à une alimentation** (l'utilisateur ne voit rien sur cette rangée ; le cavalier du couvercle est juste en dessous, sur GPIO1) (≥ 2,84 V, ne bouge pas avec le tirage interne vers le bas), alors que le dossier dit « rien sur GPIO2 » | mesure ADC | **à corriger** : si c'est du 5 V, la broche est en surtension (l'ESP32-C3 n'accepte pas 5 V) |
| V4 | **Broche 3V3 de la SuperMini sans fil visible** ; 5V → fil rouge, G → fil noir | vidéo (zoom colonne droite) | **à vérifier** : le rail + des modules I2C serait alors en 5 V, pas en 3,3 V comme prévu |
| V5 | **INT du MPU non relié à GPIO0** (GPIO0 se comporte comme GPIO3 et GPIO4, libres) | mesure ; vidéo : 4 fils seulement sur le GY-521 (VCC, GND, SCL, SDA) | sans effet aujourd'hui (le code n'utilise pas INT), écart au dossier |
| V6 | GPIO1 reliée à GND (fil jaune) | mesure : 7 mV | conforme (cavalier du couvercle) |
| V7 | Câble USB qui se déconnecte quand on bouge la plaque | 2 redémarrages (cause 1) | à surveiller |

**À vérifier sur la plaque (USB débranché) :**
1. le fil bleu : le déplacer de la rangée de **GPIO8** (4e broche de la colonne GPIO5…21) vers celle de **GPIO10** (6e broche) ;
2. la rangée de **GPIO2** (6e broche de la colonne 5V, G, 3V3, 4, 3, 2…) : retirer ce qui y est branché ;
3. d'où vient le rail + des modules : il doit partir de la broche **3V3** (3e broche), pas de **5V** ; les servos et le condensateur gardent le 5V ;
4. souder les barrettes des deux GY-302.

Puis rebrancher, démarrer, et vérifier `i2c 0` sur la ligne d'état.

## Bilan électrique du 16/12 au soir (après déplacement du fil bleu)

| Point vérifié | Attendu | Mesuré | Statut |
|---|---|---|---|
| SDA / SCL au repos | 1 / 1 | 1 / 1 | OK |
| GPIO1 (couvercle) | relié à GND | 8 mV | OK |
| GPIO0, GPIO3, GPIO4 | libres | suivent le tirage interne (60–140 mV / 1,7–1,9 V) | OK |
| GPIO2 | libre | ≥ 2,84 V quel que soit le tirage (relié à une alimentation, ou tiré par la carte elle-même) | à vérifier |
| Scan I2C (3 tours) | 0x23, 0x3C, 0x5C, 0x68 | 0x23, 0x3C, 0x68 à chaque tour ; 0x5C absent | KO (soudure GY-302) |
| Lectures enchaînées (1000 WHO_AM_I) | 1000 justes | 1000 / 1000 | OK |
| Échanges ratés après un silence | 0 | 0 jusqu'à 5 ms ; 2 à 4 après 10–300 ms (contre 3 à 9 le matin) | défaut toujours là, absorbé par `bus_i2c.h` |
| BH1750 0x23, lecture réelle | valeur en lux | 37,5 lux | OK |
| Servos 1 et 2 (`t1`, `t2`, `l1`) | mouvement, pas de redémarrage | mouvement vu, aucun redémarrage, compteur `i2c` stable | OK |

Ce que le logiciel ne peut pas mesurer : la tension des rails 3V3 / 5V (pas d'entrée
analogique sur ces points). Au multimètre : rail des modules ≈ 3,3 V, rail des servos ≈ 5 V.

## Défaut du bus I2C (tests 3, 4, 9)

**Symptôme** : « MPU6050 introuvable en 0x68 » à chaque démarrage, alors que le MPU répond
aux scans.

**Mesures** (croquis de diagnostic temporaires, non commités) :

| Mesure | Résultat |
|---|---|
| Échanges enchaînés sans pause (6 400) | 0 échec, à part le tout premier |
| Silence sur le bus avant 12 échanges | 0–2 ms : 0 échec ; 5 ms : 1–2 ; 10 ms à 1 s : 3 à 9 échecs, puis tout redevient normal |
| Qui est touché ? | l'écran (0x3C) autant que le MPU (0x68), MPU en veille ou réveillé |
| Bus au repos (1 million d'échantillons) | SDA et SCL toujours à 1 : aucun module ne parle tout seul |
| I2C logiciel (sans le contrôleur de l'ESP32) | même défaut : 1er échange refusé après ≥ 10 ms de silence |
| Bits d'adresse relus sur le fil | exacts (`11010000`), ni SDA tirée par un autre, ni horloge retenue |
| Processeur au repos (`delay()`) ou occupé | même défaut ; gestion d'énergie absente du core |
| Ce qui « réveille » le bus | des échanges (même refusés), pas l'horloge seule |

**Conclusion** : après un silence de plus de ~5 ms, aucun module n'acquitte pendant ~1 ms.
Ce n'est ni le MPU, ni le code, ni le contrôleur de l'ESP32 : le défaut est matériel
(alimentation ou masse des modules, ou un module du bus). Le 9 décembre, avec l'écran
et le MPU seuls, le même code démarrait le MPU : le défaut est apparu avec ce qui a été
ajouté depuis (GY-302 non soudés, servos et condensateur).

**Pourquoi le MPU échouait** : `Adafruit_MPU6050::begin()` réessaie 5 fois avec
`delay(10)` entre les essais : chaque essai tombe dans la zone d'échec. De même,
`BH1750::begin()` écrit le réglage MTreg juste après une pause de 10 ms.

**Correctif logiciel** (`bus_i2c.h`) : avant un échange qui suit un silence, le bus est
réveillé par des appels d'adresse vides jusqu'à réponse. Réglages du MPU relus et
vérifiés. Les appels ratés sont comptés (`i2c N` sur la ligne d'état) : **sur un bus sain,
ce compteur doit rester à 0**. C'est le critère pour valider la réparation matérielle.

**Piste matérielle à vérifier** : débrancher les deux GY-302 (USB débranché), redémarrer
et lire `i2c` au démarrage. S'il tombe à 0, ce sont eux (souder les barrettes).

**Remarque** : GPIO2 (« libre » d'après le dossier) est tirée vers le haut par quelque
chose d'extérieur (≈ 2,8 V mesurés par l'ADC). La forcer à 3,3 V ne change rien. À
vérifier sur la plaque. Le module qui répond en 0x23 est peut-être le module *avant*
(0x5C) dont la broche ADDR ne touche plus le 3V3 : le test 13 (lampe) le dira.

## Outils utilisés (hors dépôt)

- Moniteur série scripté (pyserial) : horodatage, touches envoyées à heure fixe, reset
  de la carte à l'ouverture.
- Croquis de diagnostic I2C temporaires : scan, relevé des broches, déblocage du bus,
  taux d'erreur, silence, I2C logiciel. Les broches des servos restaient à 0 V. Rien de
  tout cela n'est commité.
- BLE côté PC : bleak 3.1.0 (lecture sans appairage) et appairage WinRT avec un code
  choisi (codes faux). Bluetooth du PC rallumé pour les essais puis recoupé.
