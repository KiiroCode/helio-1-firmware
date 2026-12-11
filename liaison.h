// =====================================================================
//  liaison.h — Liaison Bluetooth Low Energy avec la station sol
// ---------------------------------------------------------------------
//  C'EST LE CŒUR DU BONUS SÉCURITÉ.
//
//  Vocabulaire BLE en deux lignes :
//   - le CubeSat est un « serveur GATT » : il expose un SERVICE qui
//     contient des CARACTÉRISTIQUES (des petites cases de données) ;
//   - l'iPhone est le « client » : il lit, écrit, ou s'abonne aux
//     notifications de ces caractéristiques.
//
//  Notre service contient 3 caractéristiques :
//   - TÉLÉMÉTRIE (lecture + notification) : l'état du CubeSat, 24 octets,
//     envoyé 2 fois par seconde ;
//   - COMMANDE (écriture) : les ordres de la station sol, 4 octets ;
//   - JOURNAL (lecture) : les 16 derniers événements, 129 octets.
//
//  Toutes les trois exigent une liaison CHIFFRÉE et AUTHENTIFIÉE
//  (READ_ENC / READ_AUTHEN, WRITE_ENC / WRITE_AUTHEN). Un téléphone non
//  appairé qui essaie de lire reçoit une erreur « Insufficient
//  Authentication » ; sur iPhone, cette erreur déclenche la fenêtre
//  système « Demande de jumelage Bluetooth ».
//
//  L'abonnement aux notifications (le descripteur 0x2902 que la pile crée
//  automatiquement) exige lui aussi une liaison chiffrée et authentifiée :
//  sinon un téléphone non appairé pourrait s'abonner et recevoir la
//  télémétrie en clair, sans jamais la « lire ».
//
//  Comment l'appairage est protégé :
//   0) UN CODE À CHAQUE CONNEXION : pas de « bonding ». Aucune clé n'est
//      mémorisée, ni par le CubeSat ni par l'iPhone. Après une
//      déconnexion ou une perte de signal, la reconnexion refait un
//      appairage complet : appui sur BOOT, nouveau code à saisir.
//      Les clés laissées par un ancien firmware sont effacées au démarrage.
//   1) LE Secure Connections (échange de clés ECDH) + protection contre
//      l'homme du milieu (MITM) : setSecurityAuth(false, true, true).
//      Le mode « Secure Connections uniquement » est imposé : l'ancien
//      appairage « legacy », dont le code peut être retrouvé à partir
//      d'un enregistrement radio, est refusé.
//   2) Le CubeSat a un écran mais pas de clavier : DISPLAY_ONLY. Il
//      AFFICHE un code à 6 chiffres, l'iPhone le fait SAISIR.
//   3) Le code est tiré au hasard à chaque ouverture de la fenêtre
//      (appui court sur BOOT, 60 s). Jamais de code fixe dans le code.
//      Et un code ne sert qu'à UNE tentative : réussie ou ratée, la
//      fenêtre se referme (il faut rappuyer sur BOOT pour réessayer).
//   4) Hors fenêtre, le CubeSat fournit un code aléatoire qu'il
//      n'affiche pas : personne ne peut le deviner, l'appairage échoue.
//      Et s'il réussissait quand même, il serait annulé.
//   5) Une seule connexion à la fois (liaison::connexion).
//   6) Un appairage « Just Works » (sans code) est refusé ET ses clés,
//      si la pile les avait mémorisées, sont effacées.
//   7) Un appareil connecté qui ne s'authentifie pas est coupé au bout
//      de 60 s : il ne peut pas bloquer la seule connexion possible.
//      Les notifications ne partent que vers une station authentifiée.
//
//  Comment les commandes sont protégées :
//   - le chiffrement de la liaison empêche de les lire ou de les forger ;
//   - chaque commande porte un COMPTEUR qui doit être strictement plus
//     grand que celui de la commande précédente : une commande
//     enregistrée puis renvoyée telle quelle (« rejeu ») est refusée.
//
//  Bibliothèque : NimBLE-Arduino (h2zero), version 2.x.
// =====================================================================
#pragma once
#include <Arduino.h>
#include <NimBLEDevice.h>
#include "config.h"
#include "etat.h"
#include "journal.h"
#include "panneaux.h"   // panneauxSansCapteur() pour la télémétrie

// Codes des commandes (identiques dans la station sol).
enum class Cmd : uint8_t {
  DEPLOYER    = 0x01,
  REPLIER     = 0x02,
  SORTIR_SAFE = 0x03,
  POINTAGE    = 0x04,   // paramètre : 0 = lumière, 1 = soleil virtuel
  BALAYAGE    = 0x05
};

// Format d'une commande : 4 octets.
struct __attribute__((packed)) Commande {
  uint8_t  code;       // un Cmd
  uint16_t compteur;   // anti-rejeu, envoyé en « little endian » (octet faible d'abord)
  uint8_t  parametre;
};

// Format de la télémétrie : 24 octets. La station sol lit les octets
// dans le même ordre (voir decoderTelemetrie() dans index.html).
struct __attribute__((packed)) Telemetrie {
  uint8_t  version;        // format de cette structure (1)
  uint8_t  mode;           // un Mode
  uint8_t  causesSafe;     // drapeaux Cause::
  uint8_t  drapeaux;       // bit0 couvercle ouvert, bit1 soleil virtuel imposé,
                           // bit2 panneau 1 suit la lumière, bit3 panneau 2 suit la lumière,
                           // bit4 fenêtre d'appairage ouverte,
                           // bit5 panneau 1 sans capteur de lumière, bit6 panneau 2 sans capteur
                           // (bits 5 et 6 : libres jusque-là, toujours à 0 ; la taille ne change pas)
  int16_t  roulis_x10;     // dixièmes de degré (ex. : 123 = 12,3°)
  int16_t  tangage_x10;
  uint16_t lux[2];
  uint8_t  servo[2];       // angles des servos en degrés
  uint16_t vbat_mV;
  uint16_t demarrages;
  uint32_t uptime_s;
  uint16_t dernierCompteur;// la station repart de cette valeur + 1
};
static_assert(sizeof(Telemetrie) == 24, "La telemetrie doit faire 24 octets");
static_assert(sizeof(Commande) == 4, "Une commande doit faire 4 octets");

namespace liaison {
  inline NimBLEServer*         serveur = nullptr;
  inline NimBLECharacteristic* chrTelemetrie = nullptr;
  inline NimBLECharacteristic* chrCommande = nullptr;
  inline NimBLECharacteristic* chrJournal = nullptr;
  inline uint16_t connexion = 0xFFFF;        // identifiant de la connexion en cours
  inline uint32_t prochaineTelemetrie = 0;
  inline uint32_t connecteDepuis = 0;        // début de la connexion en cours (millis)

  // Dernier refus « sans code » écrit dans le journal (voir journaliserRefusSansCode).
  inline bool     refusDejaJournalise = false;
  inline uint32_t dernierRefusJournalise = 0;
  inline uint16_t refusNonJournalises = 0;

  // Drapeaux posés pendant un appairage (voir onPassKeyDisplay).
  inline bool appairageEnCours = false;
  inline bool appairageHorsFenetre = false;

  // Code « en attente » : l'appairage a commencé alors que la fenêtre était
  // fermée (on s'est connecté AVANT d'appuyer sur BOOT). La pile Bluetooth
  // exige le code tout de suite : on le tire au hasard et on le lui donne,
  // mais on ne l'AFFICHE qu'à l'appui sur BOOT (dans les ATTENTE_BOOT_MS).
  // Sans BOOT, personne ne le voit : l'appairage échoue.
  // Ces variables sont partagées entre la tâche Bluetooth et loop() :
  // on les lit et on les écrit sous verrou (section critique, très courte).
  inline bool         codeEnAttente = false;
  inline uint32_t     codeAttendu = 0;
  inline uint32_t     codeEnAttenteDepuis = 0;
  inline portMUX_TYPE verrouCode = portMUX_INITIALIZER_UNLOCKED;

  // Commande validée, en attente d'exécution par la boucle principale.
  // On n'exécute RIEN dans les fonctions de rappel Bluetooth : elles
  // tournent dans une autre tâche, et doivent rendre la main vite.
  inline volatile bool commandeEnAttente = false;
  inline Commande commande;
}

// Fonction interne de la pile NimBLE (fichier ble_gatts.c), sans en-tête
// public : elle fixe les permissions de TOUS les descripteurs d'abonnement
// (0x2902). Elle doit être appelée avant le démarrage du serveur GATT.
extern "C" void ble_gatts_set_clt_cfg_perm_flags(uint8_t flags);

// ---------------------------------------------------------------------
//  Fenêtre d'appairage
// ---------------------------------------------------------------------
// Oublie le code en attente (appairage fini, coupé, ou BOOT jamais appuyé).
inline void liaisonOublierCodeEnAttente() {
  portENTER_CRITICAL(&liaison::verrouCode);
  liaison::codeEnAttente = false;
  liaison::codeAttendu = 0;
  etat.appairageDemande = false;
  portEXIT_CRITICAL(&liaison::verrouCode);
}

// Appui court sur BOOT. Si un appareil attend déjà un code (connexion
// avant BOOT), on affiche CE code-là ; sinon on en tire un nouveau.
inline void liaisonOuvrirFenetre() {
  bool repondADemande = false;
  portENTER_CRITICAL(&liaison::verrouCode);
  if (liaison::codeEnAttente) {
    etat.codeAppairage = liaison::codeAttendu;   // le code que l'appareil attend
    liaison::codeEnAttente = false;
    liaison::appairageHorsFenetre = false;      // révélé par un appui sur BOOT : légitime
    etat.appairageDemande = false;
    repondADemande = true;
  } else {
    etat.codeAppairage = esp_random() % 1000000; // nouveau code, au hasard
  }
  etat.fenetreAppairage = true;
  portEXIT_CRITICAL(&liaison::verrouCode);
  etat.finFenetreMs = millis() + FENETRE_APPAIRAGE_MS;
  journaliser(Evt::APPAIRAGE_OUVERT);
  LOG("[ble] fenetre d'appairage ouverte%s\n", repondADemande ? " (code de l'appareil en attente)" : "");
}

inline void liaisonFermerFenetre() {
  etat.fenetreAppairage = false;
  etat.codeAppairage = 0;
  liaisonOublierCodeEnAttente();
}

// Coupe la connexion en cours (si elle existe).
inline void liaisonDeconnecter() {
  if (liaison::serveur && liaison::connexion != 0xFFFF) liaison::serveur->disconnect(liaison::connexion);
}

// Efface toutes les stations appairées (ouverture du boîtier, reset usine).
inline void liaisonEffacerCles() {
  liaisonDeconnecter();
  NimBLEDevice::deleteAllBonds();
  journaliser(Evt::CLES_EFFACEES);
  LOG("[ble] tous les appairages sont effaces\n");
}

// Journalise un appairage refusé « sans code » (code faux, Just Works...).
// N'importe quel appareil à portée peut en provoquer autant qu'il veut,
// sans rien connaître. Le journal n'a que 16 cases : 16 essais ratés
// suffiraient à effacer la trace d'une ouverture du boîtier, et chaque
// écriture use la flash. On en écrit donc au plus un par minute ; les
// autres sont seulement comptés (visibles sur le moniteur série).
inline void journaliserRefusSansCode() {
  uint32_t maintenant = millis();
  if (liaison::refusDejaJournalise
      && maintenant - liaison::dernierRefusJournalise < JOURNAL_REFUS_INTERVALLE_MS) {
    liaison::refusNonJournalises++;
    LOG("[ble] appairage refuse (non journalise, %u depuis le dernier)\n", liaison::refusNonJournalises);
    return;
  }
  liaison::refusDejaJournalise = true;
  liaison::dernierRefusJournalise = maintenant;
  liaison::refusNonJournalises = 0;
  journaliser(Evt::APPAIRAGE_REFUSE, 3);
}

// ---------------------------------------------------------------------
//  Rappels du serveur : connexion, appairage
// ---------------------------------------------------------------------
class RappelsServeur : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, NimBLEConnInfo& info) override {
    liaison::connexion = info.getConnHandle();
    etat.stationConnectee = true;
    etat.stationAuthentifiee = false;          // pas avant onAuthenticationComplete()
    liaison::connecteDepuis = millis();
    LOG("[ble] connexion\n");
    // On ne lance PAS l'appairage nous-mêmes : c'est la station qui le
    // déclenche, en lisant une caractéristique protégée (sur iPhone, la
    // fenêtre « Demande de jumelage » apparaît à ce moment). Sans bonding,
    // aucune clé n'existe d'une connexion à l'autre : chaque connexion
    // doit s'appairer pour lire quoi que ce soit, donc saisir un code.
    // Un appareil qui ne s'appaire pas est coupé au bout de 60 s.
  }

  void onDisconnect(NimBLEServer* s, NimBLEConnInfo& info, int raison) override {
    liaison::connexion = 0xFFFF;
    etat.stationConnectee = false;
    etat.stationAuthentifiee = false;
    // Appairage interrompu en cours de route (l'appareil a coupé avant la
    // fin) : le code a pu servir à une tentative, on ferme la fenêtre.
    if (liaison::appairageEnCours) liaisonFermerFenetre();
    liaisonOublierCodeEnAttente();
    liaison::appairageEnCours = false;
    liaison::appairageHorsFenetre = false;
    // Défense en profondeur : si une clé avait quand même été mémorisée,
    // elle disparaît avec la connexion. La suivante redemandera un code.
    if (NimBLEDevice::getNumBonds() > 0) NimBLEDevice::deleteAllBonds();
    LOG("[ble] deconnexion (raison %d) : la prochaine connexion demandera un nouveau code\n", raison);
    NimBLEDevice::startAdvertising();   // on redevient visible
  }

  // Appelée UNIQUEMENT pendant un nouvel appairage : la pile Bluetooth
  // demande le code à afficher. C'est donc ici qu'on sait si quelqu'un
  // essaie de s'appairer, et si la fenêtre est ouverte.
  //  - fenêtre ouverte (BOOT avant la connexion) : le code affiché ;
  //  - fenêtre fermée (connexion avant BOOT) : un code tiré au hasard,
  //    mis « en attente ». Il ne s'affichera que si quelqu'un appuie sur
  //    BOOT dans les ATTENTE_BOOT_MS (voir liaisonOuvrirFenetre) ; sinon
  //    personne ne le voit et l'appairage échoue.
  //  Cette fonction doit rendre la main tout de suite : elle tourne dans
  //  la tâche Bluetooth, qui ne traiterait plus rien pendant une attente.
  uint32_t onPassKeyDisplay() override {
    liaison::appairageEnCours = true;
    uint32_t code;
    bool enAttente = false;
    portENTER_CRITICAL(&liaison::verrouCode);
    if (etat.fenetreAppairage) {
      liaison::appairageHorsFenetre = false;
      code = etat.codeAppairage;                  // le code affiché à l'écran
    } else {
      code = esp_random() % 1000000;
      liaison::codeAttendu = code;
      liaison::codeEnAttente = true;
      liaison::codeEnAttenteDepuis = millis();
      liaison::appairageHorsFenetre = true;       // repasse à false si BOOT révèle le code
      etat.appairageDemande = true;               // l'écran demande d'appuyer sur BOOT
      enAttente = true;
    }
    portEXIT_CRITICAL(&liaison::verrouCode);
    if (enAttente) {
      LOG("[ble] demande d'appairage : appuyez sur BOOT pour afficher le code (%lu s)\n",
          (unsigned long)(ATTENTE_BOOT_MS / 1000));
    }
    return code;
  }

  // Appelée à la fin d'un appairage OU d'une reconnexion chiffrée.
  void onAuthenticationComplete(NimBLEConnInfo& info) override {
    // 0) Un code d'appairage ne sert qu'à UNE tentative, réussie ou non.
    //    Avec la saisie d'un code (« passkey entry »), le code est vérifié
    //    bit par bit : un essai raté apprend à l'attaquant une partie du
    //    code, et un échange complet enregistré à la radio permet de le
    //    retrouver. Si le même code restait valable, une vingtaine
    //    d'essais suffiraient à le reconstituer. On ferme donc la fenêtre
    //    après chaque tentative ; il faudra rappuyer sur BOOT.
    if (liaison::appairageEnCours) liaisonFermerFenetre();

    // 1) La liaison doit être chiffrée ET authentifiée (code saisi).
    //    Un appairage « Just Works » (sans code) n'est pas authentifié.
    if (!info.isEncrypted() || !info.isAuthenticated()) {
      // Chiffré sans code (« Just Works ») : la pile NimBLE n'exige pas la
      // protection MITM (BLE_SM_LVL = 0), elle a donc accepté l'appairage
      // et déjà mémorisé les clés. Il faut les effacer : sinon elles
      // prennent la place des vraies stations (3 clés au plus).
      if (info.isEncrypted() && info.isBonded()) NimBLEDevice::deleteBond(info.getIdAddress());
      journaliserRefusSansCode();
      liaison::serveur->disconnect(info.getConnHandle());
      return;
    }

    if (liaison::appairageEnCours) {            // c'était un NOUVEL appairage
      liaison::appairageEnCours = false;

      // 2) Hors fenêtre : on annule (défense en profondeur).
      if (liaison::appairageHorsFenetre) {
        if (info.isBonded()) NimBLEDevice::deleteBond(info.getIdAddress());
        journaliser(Evt::APPAIRAGE_REFUSE, 1);
        liaison::serveur->disconnect(info.getConnHandle());
        return;
      }
      journaliser(Evt::APPAIRAGE_REUSSI);       // (fenêtre déjà fermée à l'étape 0)
    } else {
      // 3) Liaison chiffrée SANS appairage pendant cette connexion : elle a
      //    été rétablie avec une clé mémorisée (ancien appairage avec
      //    bonding). Sans bonding, ça ne doit jamais arriver : on refuse,
      //    on efface la clé, et la station devra saisir un nouveau code.
      //    Journalisé comme un appairage « sans code » (détail 3).
      if (info.isBonded()) NimBLEDevice::deleteBond(info.getIdAddress());
      journaliserRefusSansCode();
      liaison::serveur->disconnect(info.getConnHandle());
      return;
    }
    // 4) Défense en profondeur : aucune clé ne doit rester après l'appairage.
    if (info.isBonded()) NimBLEDevice::deleteBond(info.getIdAddress());
    etat.stationAuthentifiee = true;
    LOG("[ble] liaison chiffree et authentifiee\n");
  }
};

// ---------------------------------------------------------------------
//  Rappel de la caractéristique COMMANDE
// ---------------------------------------------------------------------
class RappelsCommande : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    // La pile refuse déjà l'écriture si la liaison n'est pas chiffrée et
    // authentifiée (WRITE_ENC | WRITE_AUTHEN). On revérifie quand même :
    // si la configuration changeait un jour par erreur, on resterait sûr.
    if (!info.isEncrypted() || !info.isAuthenticated()) {
      journaliser(Evt::COMMANDE_REFUSEE, 0);
      return;
    }

    NimBLEAttValue valeur = c->getValue();
    if (valeur.size() != sizeof(Commande)) {      // mauvaise taille : on ignore
      journaliser(Evt::COMMANDE_REFUSEE, 0);
      return;
    }
    Commande cmd;
    memcpy(&cmd, valeur.data(), sizeof(Commande));

    // Anti-rejeu : le compteur doit avancer.
    if (cmd.compteur <= etat.dernierCompteur) {
      journaliser(Evt::COMMANDE_REJOUEE, cmd.code);
      return;
    }
    sauverCompteur(cmd.compteur);

    // Commande valide : on la confie à la boucle principale (sous verrou :
    // loop() peut être en train de lire la précédente).
    Verrou v;
    liaison::commande = cmd;
    liaison::commandeEnAttente = true;
  }
};

// ---------------------------------------------------------------------
//  Démarrage du Bluetooth
// ---------------------------------------------------------------------
inline void liaisonDemarrer() {
  NimBLEDevice::init(BLE_NOM);
  NimBLEDevice::setMTU(185);   // paquets plus grands : la télémétrie (24 o) passe d'un coup

  // Sécurité : PAS de bonding (false : aucune clé mémorisée, un code à
  // chaque connexion), MITM (code obligatoire), Secure Connections.
  NimBLEDevice::setSecurityAuth(false, true, true);

  // Clés laissées par un ancien firmware (qui faisait du bonding) : elles
  // permettraient à l'ancienne station de se reconnecter sans code. On les
  // efface. Sur l'iPhone, il faut alors « Oublier cet appareil » une fois.
  if (NimBLEDevice::getNumBonds() > 0) {
    LOG("[ble] %d ancienne(s) cle(s) d'appairage effacee(s)\n", NimBLEDevice::getNumBonds());
    NimBLEDevice::deleteAllBonds();
    journaliser(Evt::CLES_EFFACEES);
  }
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);

  // Secure Connections UNIQUEMENT : setSecurityAuth() ne fait que le
  // PROPOSER. Sans cette ligne, un téléphone qui demande l'appairage
  // « legacy » serait accepté. Avec elle, la pile refuse l'appairage et
  // exige une clé de chiffrement de 128 bits.
  ble_hs_cfg.sm_sc_only = 1;

  // Abonnement aux notifications : lecture libre (elle dit seulement
  // « abonné ou non »), mais ÉCRITURE seulement sur une liaison chiffrée
  // ET authentifiée. Par défaut, la pile l'autorise sans chiffrement.
  ble_gatts_set_clt_cfg_perm_flags(BLE_ATT_F_READ | BLE_ATT_F_WRITE |
                                   BLE_ATT_F_WRITE_ENC | BLE_ATT_F_WRITE_AUTHEN);

  liaison::serveur = NimBLEDevice::createServer();
  liaison::serveur->setCallbacks(new RappelsServeur());

  NimBLEService* service = liaison::serveur->createService(UUID_SERVICE);

  liaison::chrTelemetrie = service->createCharacteristic(
      UUID_TELEMETRIE,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::READ_AUTHEN |
      NIMBLE_PROPERTY::NOTIFY);

  liaison::chrCommande = service->createCharacteristic(
      UUID_COMMANDE,
      NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN);
  liaison::chrCommande->setCallbacks(new RappelsCommande());

  liaison::chrJournal = service->createCharacteristic(
      UUID_JOURNAL,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::READ_AUTHEN);

  service->start();

  // Publicité : ce que voient les téléphones qui scannent. Le nom reste
  // générique (pas de numéro de série, pas d'adresse).
  NimBLEAdvertising* pub = NimBLEDevice::getAdvertising();
  pub->setName(BLE_NOM);
  pub->addServiceUUID(UUID_SERVICE);
  pub->start();
  LOG("[ble] pret : un code (BOOT) sera demande a chaque connexion\n");
}

// ---------------------------------------------------------------------
//  Mise à jour régulière : télémétrie, journal, fin de fenêtre
// ---------------------------------------------------------------------
inline void liaisonMettreAJour() {
  // La fenêtre d'appairage se referme toute seule au bout de 60 s.
  if (etat.fenetreAppairage && millis() > etat.finFenetreMs) liaisonFermerFenetre();

  // Code en attente jamais révélé (personne n'a appuyé sur BOOT) : on
  // l'oublie. Un appui sur BOOT plus tard donnera un code neuf, que
  // l'appareil n'attend pas : il faudra se reconnecter.
  if (liaison::codeEnAttente && millis() - liaison::codeEnAttenteDepuis > ATTENTE_BOOT_MS) {
    liaisonOublierCodeEnAttente();
    LOG("[ble] BOOT non appuye a temps : code en attente oublie\n");
  }

  // Le CubeSat n'accepte qu'UNE connexion à la fois (il cesse d'émettre sa
  // publicité une fois connecté). Un appareil qui se connecte sans jamais
  // s'authentifier bloquerait donc la vraie station : on le coupe.
  if (etat.stationConnectee && !etat.stationAuthentifiee
      && millis() - liaison::connecteDepuis > DELAI_AUTHENTIFICATION_MS) {
    LOG("[ble] connexion jamais authentifiee : coupee\n");
    liaison::connecteDepuis = millis();      // on ne redemande pas à chaque tour, le temps que la pile coupe
    liaisonDeconnecter();
  }

  if (millis() < liaison::prochaineTelemetrie) return;
  liaison::prochaineTelemetrie = millis() + TELEMETRIE_PERIODE_MS;

  Telemetrie t;
  t.version     = 1;
  t.mode        = static_cast<uint8_t>(etat.mode);
  t.causesSafe  = etat.causesSafe;
  t.drapeaux    = (etat.couvercleOuvert ? 1 : 0)
                | (etat.pointage == Pointage::SOLEIL_VIRTUEL ? 2 : 0)
                | (etat.suitLumiere[0] ? 4 : 0)
                | (etat.suitLumiere[1] ? 8 : 0)
                | (etat.fenetreAppairage ? 16 : 0)
                | (panneauxSansCapteur() << 5);      // bit0/bit1 des panneaux -> bit5/bit6
  t.roulis_x10  = static_cast<int16_t>(etat.roulis * 10);
  t.tangage_x10 = static_cast<int16_t>(etat.tangage * 10);
  for (int i = 0; i < 2; i++) {
    t.lux[i]   = static_cast<uint16_t>(min(etat.lux[i], 65535.0f));
    t.servo[i] = etat.angleServo[i];
  }
  t.vbat_mV         = etat.vbat_mV;
  t.demarrages      = etat.nbDemarrages;
  t.uptime_s        = millis() / 1000;
  t.dernierCompteur = etat.dernierCompteur;

  liaison::chrTelemetrie->setValue(reinterpret_cast<uint8_t*>(&t), sizeof(t));
  // Copie du journal prise sous verrou (un rappel Bluetooth peut y écrire
  // au même moment), puis envoyée à la pile une fois le verrou rendu.
  Journal copie;
  { Verrou v; copie = journal; }
  liaison::chrJournal->setValue(reinterpret_cast<uint8_t*>(&copie), sizeof(copie));
  // On ne notifie que sur une liaison vérifiée. L'abonnement est déjà
  // protégé (voir liaisonDemarrer), mais un abonnement mémorisé avec une
  // clé pourrait être restauré par la pile : on ne compte pas que sur elle.
  if (etat.stationAuthentifiee) liaison::chrTelemetrie->notify();
}

// Renvoie true (et remplit `cmd`) si une commande attend d'être exécutée.
inline bool liaisonCommandeRecue(Commande& cmd) {
  if (!liaison::commandeEnAttente) return false;   // cas habituel : rien, sans prendre le verrou
  Verrou v;
  cmd = liaison::commande;
  liaison::commandeEnAttente = false;
  return true;
}
