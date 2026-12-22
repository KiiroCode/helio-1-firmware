// =====================================================================
//  helio1_v2.ino — Programme principal d'HELIO-1, CubeSat de bureau (version 2)
// ---------------------------------------------------------------------
//  Carte : ESP32-C3 SuperMini (Arduino IDE : « ESP32C3 Dev Module »,
//          Outils › USB CDC On Boot › Enabled).
//
//  Bibliothèques à installer (Croquis › Inclure une bibliothèque ›
//  Gérer les bibliothèques) :
//    - NimBLE-Arduino (h2zero)         version 2.x
//    - Adafruit SSD1306 + Adafruit GFX Library
//    - Adafruit MPU6050 (+ Adafruit Unified Sensor, proposée avec)
//    - ESP32Servo (Kevin Harrington)
//    - BH1750 (Christopher Laws)
//  Preferences est fournie avec le paquet esp32.
//
//  ORGANISATION DU CODE
//  Chaque fichier .h de ce dossier s'occupe d'UNE partie d'HELIO-1 :
//    config.h       réglages (broches, seuils, UUID)
//    etat.h         l'état partagé entre tous les modules
//    journal.h      journal des événements + mémoire non volatile
//    alimentation.h tension de la batterie
//    boitier.h      bouton du couvercle et bouton BOOT
//    attitude.h     MPU6050 : inclinaison, rotation
//    panneaux.h     servos + capteurs de lumière + suivi
//    alarmes.h      LED et buzzer
//    ecran.h        affichage OLED
//    liaison.h      Bluetooth sécurisé avec la station sol
//  Ce fichier-ci est le « chef d'orchestre » : il initialise tout, puis
//  décide du MODE d'HELIO-1 et appelle chaque module à chaque tour.
//
//  RÈGLE D'OR : la boucle loop() ne s'arrête jamais (pas de delay()).
//  Chaque module regarde l'heure (millis()) et ne travaille que quand
//  c'est son tour. C'est ce qui permet de faire tourner les servos,
//  lire les capteurs, rafraîchir l'écran et parler en Bluetooth
//  « en même temps ».
// =====================================================================

#include <Wire.h>
#include <esp_system.h>
#include "config.h"
#include "etat.h"
#include "journal.h"
#include "alimentation.h"
#include "boitier.h"
#include "attitude.h"
#include "panneaux.h"
#include "alarmes.h"
#include "ecran.h"
#include "liaison.h"

// ---------------------------------------------------------------------
//  Variables du programme principal
// ---------------------------------------------------------------------
uint32_t debutDemarrage = 0;       // quand le mode DEMARRAGE a commencé
uint32_t prochaineLumiere = 0;     // prochaines lectures périodiques
uint32_t prochaineBatterie = 0;
uint32_t prochainLog = 0;
uint32_t resetArmeDepuis = 0;      // 0 = reset usine non armé
uint32_t retourneDepuis = 0;       // depuis quand le cube est à l'envers
bool     batterieDejaSignalee = false;

// ---------------------------------------------------------------------
//  Changements de mode
// ---------------------------------------------------------------------

// Entre en safe mode pour la raison `cause` (un drapeau Cause::).
// Si on y est déjà, on ajoute simplement la nouvelle cause.
void entrerSafe(uint8_t cause) {
  bool nouvelleCause = (etat.causesSafe & cause) == 0;
  etat.causesSafe |= cause;
  sauverSafe(etat.causesSafe);               // le safe mode survivra à une coupure
  if (etat.mode != Mode::SAFE) {
    etat.mode = Mode::SAFE;
    panneauxReplier();                       // on protège les panneaux
    journaliser(Evt::SAFE_ENTREE, etat.causesSafe);
    LOG("[mode] SAFE (causes 0x%02X)\n", etat.causesSafe);
  } else if (nouvelleCause) {
    journaliser(Evt::SAFE_ENTREE, etat.causesSafe);
  }
}

void entrerDeploiement() {
  etat.mode = Mode::DEPLOIEMENT;
  panneauxDeployer();
  LOG("[mode] DEPLOIEMENT\n");
}

// Quitte le safe mode. `par` est noté dans le journal :
// 0 = ordre de la station sol, 1 = moniteur série (essais).
void sortirSafe(uint8_t par) {
  etat.causesSafe = 0;
  sauverSafe(0);                             // sinon on y retournerait au prochain démarrage
  batterieDejaSignalee = false;
  journaliser(Evt::SAFE_SORTIE, par);
  entrerDeploiement();
}

// Causes de safe mode qui sont ENCORE vraies en ce moment. On ne peut
// pas sortir du safe mode tant que le problème n'est pas réglé.
uint8_t causesToujoursActives() {
  uint8_t c = 0;
  if (etat.couvercleOuvert) c |= Cause::COUVERCLE;
  if (SURVEILLER_BATTERIE && batterieFaible())  c |= Cause::BATTERIE;
  if (SURVEILLER_BATTERIE && tensionAnormale()) c |= Cause::TENSION;
  if (etat.rotationDegS > ROTATION_MAX_DEG_S)   c |= Cause::ROTATION;
  return c;
}

// ---------------------------------------------------------------------
//  Ordres qui ont besoin d'un capteur de lumière
// ---------------------------------------------------------------------
//  « Nouveau balayage » et « Mode lumière » n'ont aucun sens pour un
//  panneau sans BH1750 : avant, ils étaient acceptés puis détournés en
//  silence vers le soleil virtuel. Maintenant, pour chaque panneau sans
//  capteur, on le dit (moniteur série) et on le note (journal, événement
//  COMMANDE_REFUSEE avec le bit REFUS_CAPTEUR_ABSENT).
//  Renvoie les panneaux refusés (bit 0 = panneau 1, bit 1 = panneau 2).
//  Si un seul panneau manque, l'ordre reste exécuté pour l'autre.
uint8_t refuserPanneauxSansCapteur(uint8_t code, const char* nom) {
  uint8_t absents = panneauxSansCapteur();
  if (absents == 0) return 0;
  for (int i = 0; i < 2; i++) {
    if (absents & (1 << i)) {
      LOG("[cmd] %s panneau %d refusee : capteur lumiere absent (0x%02X)\n",
          nom, i + 1, panneaux::p[i].adresse);
    }
  }
  journaliser(Evt::COMMANDE_REFUSEE,
              REFUS_CAPTEUR_ABSENT | (absents << REFUS_PANNEAU_DECALAGE) | code);
  return absents;
}

// ---------------------------------------------------------------------
//  Exécution d'une commande reçue de la station sol (déjà authentifiée
//  et vérifiée contre le rejeu dans liaison.h)
// ---------------------------------------------------------------------
void executerCommande(const Commande& cmd) {
  bool acceptee = false;
  bool refusDejaJournalise = false;

  // Pendant la calibration ou un essai bref de servo (MODE_DEV), la
  // machine à états est figée : aucun ordre de la station sol ne doit
  // bouger les panneaux.
  if (calibration::actif || essai::actif) {
    journaliser(Evt::COMMANDE_REFUSEE, cmd.code);
    LOG("[cmd] code %u refusee : %s en cours\n", cmd.code, calibration::actif ? "calibration" : "essai servo");
    return;
  }

  switch (static_cast<Cmd>(cmd.code)) {
    case Cmd::DEPLOYER:
      if (etat.mode == Mode::REPLIE) { entrerDeploiement(); acceptee = true; }
      break;

    case Cmd::REPLIER:
      if (etat.mode == Mode::NOMINAL || etat.mode == Mode::DEPLOIEMENT) {
        etat.mode = Mode::REPLIE;
        panneauxReplier();
        acceptee = true;
      }
      break;

    case Cmd::SORTIR_SAFE:
      // Seule la station sol peut sortir HELIO-1 du safe mode, et
      // seulement si plus aucune anomalie n'est présente.
      if (etat.mode == Mode::SAFE && causesToujoursActives() == 0) {
        sortirSafe(0);
        acceptee = true;
      }
      break;

    case Cmd::POINTAGE:
      // Mode lumière (paramètre 0) sans AUCUN capteur : refusé, le
      // pointage ne change pas. Avec un seul capteur : accepté, le panneau
      // sans capteur reste en soleil virtuel (et son refus est journalisé).
      if (cmd.parametre == 0 &&
          refuserPanneauxSansCapteur(cmd.code, "Mode lumiere") == TOUS_LES_PANNEAUX) {
        refusDejaJournalise = true;
        break;
      }
      etat.pointage = cmd.parametre ? Pointage::SOLEIL_VIRTUEL : Pointage::LUMIERE;
      journaliser(Evt::MODE_POINTAGE, cmd.parametre ? 1 : 0);
      if (etat.mode == Mode::NOMINAL && etat.pointage == Pointage::LUMIERE) panneauxRelancerBalayage();
      acceptee = true;
      break;

    case Cmd::BALAYAGE:
      if (etat.mode == Mode::NOMINAL) {
        if (refuserPanneauxSansCapteur(cmd.code, "Nouveau balayage") == TOUS_LES_PANNEAUX) {
          refusDejaJournalise = true;
          break;
        }
        panneauxRelancerBalayage();       // seulement les panneaux qui ont un capteur
        acceptee = true;
      }
      break;
  }

  // Un refus pour capteur absent a déjà son événement (avec le détail) :
  // on n'en ajoute pas un second, sans détail, pour la même commande.
  if (acceptee)                  journaliser(Evt::COMMANDE_OK, cmd.code);
  else if (!refusDejaJournalise) journaliser(Evt::COMMANDE_REFUSEE, cmd.code);
  LOG("[cmd] code %u compteur %u : %s\n", cmd.code, cmd.compteur, acceptee ? "OK" : "refusee");
}

// ---------------------------------------------------------------------
//  Reset usine : BOOT maintenu 10 s, puis cube retourné 3 s
// ---------------------------------------------------------------------
void faireResetUsine() {
  ecranMessage("RESET USINE", "Effacement...", 5000);
  ecranMettreAJour();
  liaisonEffacerCles();          // oublie toutes les stations sol
  effacerMemoire();              // efface journal et compteurs
  journaliser(Evt::RESET_USINE); // premier événement du nouveau journal
  delay(1500);                   // seul delay() du programme : on redémarre juste après
  ESP.restart();
}

void surveillerResetUsine() {
  if (resetArmeDepuis == 0) return;
  uint32_t maintenant = millis();

  if (maintenant - resetArmeDepuis > RESET_DELAI_MAX_MS) {   // trop tard : on abandonne
    resetArmeDepuis = 0;
    retourneDepuis = 0;
    ecranMessage("RESET USINE", "Annule", 1500);
    return;
  }
  if (etat.retourne) {
    if (retourneDepuis == 0) retourneDepuis = maintenant;
    if (maintenant - retourneDepuis > RESET_RETOURNEMENT_MS) faireResetUsine();
  } else {
    retourneDepuis = 0;
  }
}

// ---------------------------------------------------------------------
//  Surveillance des anomalies (en dehors du safe mode)
// ---------------------------------------------------------------------
void surveillerAnomalies() {
  // Le boîtier : surveillé dans TOUS les modes.
  bool etaitOuvert = etat.couvercleOuvert;
  if (couvercleSurveiller()) {                     // vient de s'ouvrir
    journaliser(Evt::COUVERCLE_OUVERT);
    if (!MODE_DEV) liaisonEffacerCles();           // comme un module de sécurité : on détruit les clés
    entrerSafe(Cause::COUVERCLE);
  } else if (etaitOuvert && !etat.couvercleOuvert) {
    journaliser(Evt::COUVERCLE_FERME);
  }

  // Le reste n'a de sens qu'une fois démarré et hors safe mode.
  if (etat.mode == Mode::SAFE || etat.mode == Mode::DEMARRAGE) return;

  if (rotationIncontrolee()) entrerSafe(Cause::ROTATION);

  if (SURVEILLER_BATTERIE) {
    if (tensionAnormale()) {
      journaliser(Evt::TENSION_ANORMALE, etat.vbat_mV / 100);   // en dixièmes de volt
      entrerSafe(Cause::TENSION);
    } else if (batterieFaible()) {
      if (!batterieDejaSignalee) { journaliser(Evt::BATTERIE_FAIBLE); batterieDejaSignalee = true; }
      entrerSafe(Cause::BATTERIE);
    }
  }
}

// ---------------------------------------------------------------------
//  Commandes de test par le moniteur série (mode développement)
// ---------------------------------------------------------------------
//  Taper une lettre dans le moniteur série (115200 bauds) :
//    s : couper / remettre le buzzer      a : ouvrir la fenêtre d'appairage
//    r : relancer un balayage             v : basculer lumière / soleil virtuel
//    x : sortir du safe mode (sans station sol, POUR LES ESSAIS UNIQUEMENT)
//    c : entrer en calibration des servos (voir ci-dessous) ; REFUSÉE tant
//        que les bornes de sécurité interdisent 0° (SERVO_ANGLE_MIN > 0)
//
//  Essais des servos sur USB (VERROU_SERVOS, voir config.h). Taper la
//  lettre puis le chiffre (« t1 » puis Entrée) :
//    t1 / t2 : essai bref du servo 1 (GPIO7) ou 2 (GPIO10) : 90° -> 70°
//              -> 110° -> 90°, ≈ 2 s, puis signal coupé
//    l1 / l2 : ce servo seul suit la lumière pendant 10 s (mode NOMINAL,
//              pointage lumière, capteur présent), puis signal coupé
//    k       : COUPURE IMMÉDIATE des deux servos (arrêt d'urgence)
//
//  En calibration, seules ces touches comptent :
//    1 / 2 : choisir le servo (1 = GPIO7 roulis, 2 = GPIO10 tangage)
//    + / - : déplacer la position repliée (0°) de 10 µs
//    h     : mettre le servo choisi à 90° (vérifier l'horizontale)
//    q     : quitter la calibration

// Après la calibration ou un essai de servo : on redonne aux panneaux les
// cibles du mode en cours (la calibration les avait repliés, l'essai en a
// déplacé un). Avec le verrou, ces mouvements restent « sur le papier ».
void reprendreApresCalibration() {
  switch (etat.mode) {
    case Mode::DEPLOIEMENT: panneauxDeployer(); break;          // reprend la montée vers 90°
    case Mode::NOMINAL:     panneauxRelancerBalayage(); break;  // nouvelle recherche de lumière
    default:                panneauxReplier(); break;           // DEMARRAGE, REPLIE, SAFE : replié
  }
}

void commandesCalibration(char c) {
  switch (c) {
    case '1': calibrationChoisir(0); break;
    case '2': calibrationChoisir(1); break;
    case '+': calibrationAjuster(+1); break;
    case '-': calibrationAjuster(-1); break;
    case 'h': calibrationHorizontale(); break;
    case 'q': calibrationQuitter(); reprendreApresCalibration(); break;
    case '\n': case '\r': case ' ': break;                      // fin de ligne du moniteur : ignorée
    default:  LOG("[calib] touches : 1 2 + - h q\n"); break;
  }
}

// Coupure immédiate des servos (« k »), quel que soit l'essai en cours.
void arreterServos() {
  bool enEssai = essai::actif;
  if (enEssai) essaiTerminer("ARRET D'URGENCE (k)");
  else         servosVerrouiller();
  LOG("[servos] k : les deux servos sont coupes\n");
  if (enEssai) reprendreApresCalibration();
}

// Essais t1/t2 (essai bref) et l1/l2 (suivi de la lumière). `type` = 't'
// ou 'l', `i` = 0 pour le servo 1, 1 pour le servo 2. Chaque refus est
// expliqué sur le moniteur série (pas dans le journal : ce sont des
// commandes d'essai, on n'use pas la flash pour elles).
void commandeEssai(char type, int i) {
  if (essai::actif || garde::autorise >= 0) {
    LOG("[essai] refuse : un essai est deja en cours (k pour tout couper)\n");
    return;
  }
  if (etat.mode == Mode::DEMARRAGE) {
    LOG("[essai] refuse : attendre la fin du demarrage\n");
    return;
  }
  if (type == 't') {
    essaiCommencer(i);
    return;
  }
  // type == 'l' : il faut que le suivi de la lumière ait un sens.
  if (etat.mode != Mode::NOMINAL) {
    LOG("[essai] l%d refuse : mode %s (il faut NOMINAL)\n", i + 1, nomMode(etat.mode));
  } else if (etat.pointage != Pointage::LUMIERE) {
    LOG("[essai] l%d refuse : pointage soleil virtuel (v pour repasser en lumiere)\n", i + 1);
  } else if (!lumiereDisponible(i)) {
    LOG("[essai] l%d refuse : capteur lumiere absent (0x%02X)\n", i + 1, panneaux::p[i].adresse);
  } else {
    suiviEssaiCommencer(i);
  }
}

void commandesSerie() {
#if MODE_DEV
  // Lettre d'un essai (t ou l) qui attend son chiffre (1 ou 2).
  static char prefixe = 0;

  if (!Serial.available()) return;
  char c = Serial.read();
  if (calibration::actif) { commandesCalibration(c); return; }
  if (c == '\n' || c == '\r' || c == ' ') return;     // fin de ligne du moniteur : ignorée
  if (prefixe) {
    char type = prefixe;
    prefixe = 0;
    if (c == '1' || c == '2') commandeEssai(type, c - '1');
    else LOG("[essai] %c doit etre suivi de 1 ou 2 (ex. : %c1)\n", type, type);
    return;
  }
  switch (c) {
    case 't': case 'l': prefixe = c; break;           // on attend le chiffre
    case 'k': arreterServos(); break;
    case 'c': if (SERVO_ANGLE_MIN > ANGLE_REPLIE) {
                LOG("[calib] refusee : la calibration va a 0 deg, hors des bornes %d-%d deg\n",
                    SERVO_ANGLE_MIN, SERVO_ANGLE_MAX);
              } else {
                calibrationEntrer();
              }
              break;
    case 's': alarmes::silence = !alarmes::silence; LOG("buzzer %s\n", alarmes::silence ? "coupe" : "actif"); break;
    case 'a': liaisonOuvrirFenetre(); break;
    // r et v suivent les mêmes règles que les ordres de la station sol :
    // refus (log + journal) pour un panneau sans capteur de lumière.
    case 'r': if (refuserPanneauxSansCapteur(static_cast<uint8_t>(Cmd::BALAYAGE), "Nouveau balayage")
                  != TOUS_LES_PANNEAUX) panneauxRelancerBalayage();
              break;
    case 'v': if (etat.pointage == Pointage::LUMIERE) {
                etat.pointage = Pointage::SOLEIL_VIRTUEL;          // toujours possible
                LOG("pointage : soleil virtuel\n");
              } else if (refuserPanneauxSansCapteur(static_cast<uint8_t>(Cmd::POINTAGE), "Mode lumiere")
                         != TOUS_LES_PANNEAUX) {
                etat.pointage = Pointage::LUMIERE;
                LOG("pointage : lumiere\n");
                panneauxRelancerBalayage();
              }
              break;
    case 'x': if (etat.mode == Mode::SAFE) sortirSafe(1); break;
  }
#endif
}

// =====================================================================
//  setup() : exécuté une fois, à la mise sous tension
// =====================================================================
void setup() {
#if MODE_DEV
  Serial.begin(115200);
  // Port série USB intégré (USB CDC On Boot) : si le câble est branché au
  // PC mais qu'AUCUN programme ne lit le port, chaque écriture attendait
  // jusqu'à ~2 s (20 essais de 100 ms) avant d'abandonner. La boucle
  // tombait à ~5 tours/s au lieu de ~320 : appuis sur BOOT manqués, écran
  // figé, appairage ralenti. Délai 0 : si personne ne lit, le message est
  // abandonné tout de suite, sans jamais bloquer le programme.
  Serial.setTxTimeoutMs(0);
  delay(500);                    // laisse le temps au moniteur série de se connecter
#endif
  LOG("\n=== HELIO-1 ===\n");

  // Pourquoi la carte a-t-elle (re)démarré ? Mise sous tension, bouton
  // reset, chute de tension (brownout), plantage (panic, watchdog)...
  etat.causeReset = static_cast<uint8_t>(esp_reset_reason());

  journalDemarrer();
  journaliser(Evt::DEMARRAGE, etat.causeReset);

  // Bus I2C partagé par l'écran, le MPU et les deux capteurs de lumière.
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(400000);         // 400 kHz : tous nos modules le supportent

  ecranDemarrer();
  alarmesDemarrer();
  boitierDemarrer();
  alimentationDemarrer();
  alimentationMesurer();         // première mesure tout de suite
  attitudeDemarrer();
  panneauxDemarrer();
  liaisonDemarrer();

  // Boîtier déjà ouvert à la mise sous tension (ouvert pendant que le
  // HELIO-1 était éteint) : il n'y aura pas de transition « fermé ->
  // ouvert » dans loop(), on applique donc la même réaction ici, après
  // liaisonDemarrer() qui initialise le Bluetooth. Le safe mode suivra à
  // la fin du DEMARRAGE (voir loop()).
  if (etat.couvercleOuvert) {
    journaliser(Evt::COUVERCLE_OUVERT);
    if (!MODE_DEV) liaisonEffacerCles();
  }

  // Un redémarrage après un plantage ou une chute de tension n'est pas
  // normal : on finira le démarrage en safe mode.
  esp_reset_reason_t r = esp_reset_reason();
  if (r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT ||
      r == ESP_RST_WDT || r == ESP_RST_BROWNOUT) {
    etat.causesSafe |= Cause::DEMARRAGE;
  }

  etat.mode = Mode::DEMARRAGE;
  debutDemarrage = millis();
}

// =====================================================================
//  loop() : exécuté en boucle, des centaines de fois par seconde
// =====================================================================
void loop() {
  uint32_t maintenant = millis();

  // ---- 1) Lire les capteurs -----------------------------------------
  attitudeMettreAJour();
  if (maintenant >= prochaineLumiere)  { prochaineLumiere  = maintenant + 150;  lumieresLire(); }
  if (maintenant >= prochaineBatterie) { prochaineBatterie = maintenant + 1000; alimentationMesurer(); }

  // ---- 2) Surveiller les anomalies et les boutons --------------------
  surveillerAnomalies();

  switch (boutonBootSurveiller()) {
    case ActionBoot::APPUI_COURT:
      liaisonOuvrirFenetre();
      break;
    case ActionBoot::APPUI_RESET:
      resetArmeDepuis = millis();
      retourneDepuis = 0;
      ecranMessage("RESET USINE", "Retournez le cube\net gardez-le 3 s", RESET_DELAI_MAX_MS);
      break;
    case ActionBoot::AUCUNE:
      break;
  }
  surveillerResetUsine();

  // ---- 3) Ordres de la station sol -----------------------------------
  Commande cmd;
  if (liaisonCommandeRecue(cmd)) executerCommande(cmd);
  commandesSerie();

  // ---- 4) Machine à états : que fait-on dans le mode actuel ? --------
  // En calibration ou pendant un essai bref de servo, elle est figée :
  // ni déploiement, ni suivi, ni fin du démarrage. La surveillance des
  // anomalies (étape 2) continue, elle : une ouverture du boîtier ou une
  // rotation fait toujours entrer en safe mode.
  if (essaiAvancer()) reprendreApresCalibration();   // l'essai bref vient de finir
  if (!calibration::actif && !essai::actif) switch (etat.mode) {
    case Mode::DEMARRAGE:
      if (maintenant - debutDemarrage > ECRAN_DEMARRAGE_MS) {
        if (etat.couvercleOuvert) etat.causesSafe |= Cause::COUVERCLE;
        // causesSafe peut déjà contenir des causes relues en flash : le
        // safe mode en cours avant une coupure reprend ici.
        if (etat.causesSafe) {
          uint8_t c = etat.causesSafe;
          etat.causesSafe = 0;
          entrerSafe(c);                 // démarrage anormal : safe mode directement
        } else {
          entrerDeploiement();
        }
      }
      break;

    case Mode::DEPLOIEMENT:
      if (servosTousArrives()) {         // les deux panneaux sont ouverts
        journaliser(Evt::DEPLOIEMENT_FINI);
        etat.mode = Mode::NOMINAL;
        panneauxRelancerBalayage();      // première recherche de la lumière
        LOG("[mode] NOMINAL\n");
      }
      break;

    case Mode::NOMINAL:
      panneauxPiloter();                 // suivi de la lumière ou soleil virtuel
      break;

    case Mode::REPLIE:
    case Mode::SAFE:
      break;                             // panneaux repliés, on attend la station sol
  }

  // ---- 5) Agir et afficher -------------------------------------------
  servosAvancer();
  alarmesMettreAJour();
  ecranMettreAJour();
  liaisonMettreAJour();

  // ---- 6) Une ligne de diagnostic par seconde (mode développement) ---
  if (MODE_DEV && maintenant >= prochainLog) {
    prochainLog = maintenant + 1000;
    // État des servos : « libres » (pas de verrou), « verrou » (aucune
    // impulsion : les angles affichés sont alors virtuels), ou « S1 3s »
    // (servo 1 autorisé, encore 3 s).
    char servos[16];
    if (!VERROU_SERVOS)          snprintf(servos, sizeof(servos), "libres");
    else if (garde::autorise < 0) snprintf(servos, sizeof(servos), "verrou");
    else snprintf(servos, sizeof(servos), "S%d %lus", garde::autorise + 1,
                  (unsigned long)((garde::autoriseJusqua - maintenant) / 1000));
    // « lux SIM » : lumière simulée (SIMULER_LUMIERE), pas mesurée.
    // « i2c N » : appels I2C ratés depuis le démarrage avant que le bus se
    // réveille (bus_i2c.h). Doit rester à 0 sur un bus en bon état.
    LOG("%s | R%+5.1f T%+5.1f rot%5.0f | lux%s %5.0f %5.0f | servo %3u %3u %s | %4u mV | couv %d | i2c %lu\n",
        nomMode(etat.mode), etat.roulis, etat.tangage, etat.rotationDegS,
        SIMULER_LUMIERE ? " SIM" : "", etat.lux[0], etat.lux[1],
        etat.angleServo[0], etat.angleServo[1], servos, etat.vbat_mV, etat.couvercleOuvert,
        (unsigned long)busI2C::echecs);
  }
}
