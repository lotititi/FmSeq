# Carte des adresses RAM identifiees (firmware d'origine)

| Adresse | Contenu | Certitude |
|---|---|---|
| 0x20000e3c | `index` (0..6) | elevee |
| 0x20000ec0 | table "long" par index (octets) | moyenne |
| 0x20000ec8 | `mapSet` (0..3) | elevee |
| 0x20000ecc / 0x20004598 | valeur courante / precedente de la banque 1 pot 0 (cmd 5) | moyenne |
| 0x20001980 | `rp2040.fifo` : 2 files de 8 mots de 4 octets (`queue_init(q,4,8)`) ; `push` = `FUN_100032de` | elevee |
| 0x20001970 | objet `rp2040` du core Arduino-Pico | elevee |
| 0x200019f8, 0x20001a10, 0x20001a28, 0x20001a40, 0x20001b4c | boutons b3, b4, b1, b2, b5 (24 octets chacun) | elevee |
| 0x20001ae8 | `Serial` (USB ; `Serial.begin(115200)` dans `main()`) | elevee |
| 0x200039d4 | valeur 0..2 du bouton 3 (cmd 9) | moyenne |
| 0x20003a08 | gros objet d'interface : 10 gammes + 32 libelles (`std::string`) ; octet a +0xc = potentiometre en cours (cmd 0) | elevee |
| 0x20000e28 | drapeau lu par `loop1()` : commandes ignorees tant qu'il vaut 0 | moyenne |
| 0x20004308 | valeurs brutes precedentes des potentiometres (8 x int, par banque) | elevee |
| 0x200042c8 / 0x2000434c | valeurs mappees des potentiometres (2 copies ; 16 valeurs) | elevee |
| 0x200045b0 | valeurs brutes courantes des potentiometres | elevee |
| 0x2000484c | valeurs brutes sauvegardees (8 x short par banque) | elevee |
| 0x20006c82 | valeur partagee (short) lue par l'autre coeur apres la cmd 0 | elevee |
| 0x20006d5e | banque de potentiometres active | elevee |
| 0x200071a5 | `isLFOMode` (bascule par appui long du bouton 3, affiche par la commande serie 'h') | elevee |
| 0x200071a6 | `isLoadBFilter` (commande serie 'm') | elevee |
| 0x200071a7 | `isMobiusMode` (commande serie 'a') | elevee |
| 0x20000e35 | `isForcingRythMode` (commande serie 'n') | elevee |
| 0x20000ed0 | `isFilterinRegisters` (commande serie 'f') | elevee |
| 0x20000ed1 | `addressProcessor` (commande serie 'c') | elevee |
| 0x20000ec7 | `audioOutVolume` (commandes serie 'x' et 'z') | elevee |
| 0x20006f97 | `complexity` (commande serie 'v') | elevee |
| 0x200072aa | `potBank` (0/1) | elevee |
| 0x20001ccc / 0x20001cc8 | compteurs de `loop()` (periodes 0x4000 et 0x200 boucles) | elevee |
| 0x200071a4 | drapeau de `loop()` : choisit `FUN_10004518` ou `FUN_100045b4` | moyenne |
| 0x20002868 | objet moteur sonore (construit dans les initialiseurs de globales, initialise par `FUN_100066bc` dans `setup()`) | moyenne |
| 0x200045f4 | objet audio (probable `PWMAudio` : `setBuffers(4,32)`, rappel `FUN_100040fc`, `begin()`) | moyenne |
| 0x20000ed4 | frequence d'echantillonnage ? (passee au moteur et a l'objet audio) | faible |
| 0x20000ecc, 0x20000e30, 0x20000e2c | valeurs par defaut des pots 0..2 de la banque 1 | moyenne |
| 0x20003ea8 | etat d'un accumulateur de phase 16 bits : phase (+8), increment (+0xc), initialises a 0 et 5 (LFO ?) | moyenne |
| 0x20001c14 | date (ms) du dernier tick d'horloge | elevee |
| 0x20001cc0 | compteur de ticks 0..3 (un pas tous les 4 ticks) | elevee |
| 0x20006f96 | impulsion de declenchement en cours (drapeau) | elevee |
| 0x20001cc4 | compteur de l'impulsion (arret apres 1024 boucles) | elevee |
| 0x200072ab | graine aleatoire ? | faible |
| 0x100199fc | table (min,max) des potentiometres, 2 banques x 8 | elevee |

## Banque 0 (pots 0..7) / Banque 1
| Pot | Banque 0 | Banque 1 |
|---|---|---|
| 0 | 0 -> 63 | 80 -> 160 (BPM ?) |
| 1 | 152 -> 190 | 40 -> 5000 |
| 2 | 5 -> 64 | 0 -> 100 |
| 3 | 32 -> 0 (inverse) | 0 -> 31 |
| 4 | 128 -> 160 | -15 -> +15 |
| 5 | 0 -> 255 | -15 -> +15 |
| 6 | 0 -> 63 | -15 -> +15 |
| 7 | 0 -> 63 | -15 -> +15 |

## Remarques
- Les "banques" LOAD 0..3 ne sont PAS des presets sauvegardes : `FUN_10003dc4(n)` appelle `randomSeed(1000 + n)`
  puis affiche `loading: <1000+n>`. L'instrument est generatif : la banque choisit une graine aleatoire.

## Fonctions du core / points d'entree
| Adresse | Role |
|---|---|
| 0x1000a804 | `main()` Arduino-Pico (detecte setup1/loop1, cree les files, lance le coeur 1) |
| 0x10004620 | `setup()` (coeur 0) |
| 0x100045c0 | `loop()` (coeur 0) : UI toutes les 16384 boucles ; moteur a chaque boucle |
| 0x100035fc | `setup1()` (coeur 1) : appelle `FUN_1000691c`, init de l'ecran SSD1306 |
| 0x1000360c | `loop1()` (coeur 1) : depile 2 mots (commande, donnee) puis appelle `FUN_10006b6c` |
| 0x10006b6c | aiguillage des commandes 0..10 vers des routines d'affichage |
| 0x1000a728 | point d'entree du coeur 1 (code du core) |

## Commandes coeur 0 -> coeur 1 (table de FUN_10006b6c, decodee a la main)
| Cmd | Emise par | Routine coeur 1 | Argument |
|---|---|---|---|
| 0 | potentiometre change (`FUN_100037e8`) | `strb [ui+0xc]` | index du potentiometre (octet) |
| 1 | non observee | `FUN_100069d4` (ecran "1 2 3 4 5 6 7 8 9") | aucun |
| 4 | pas de sequence (`FUN_100043b0`) | `FUN_10006988` | octet |
| 5 | banque 1 / pot 0 (BPM ?) | `FUN_100067b0` | 16 bits non signe |
| 6 | index (boutons 4) | `FUN_100067fc` | 16 bits non signe |
| 9 | bouton 3 (0..2) | `FUN_10006758` (texte "M:") | 16 bits non signe |
| 10 | `mapSet` (bouton 2) | `FUN_10006700` (texte "S:") | 16 bits signe |
| 2, 3, 7, 8 | 7 envoyee par `FUN_10003e90` | aucune (ignorees) | - |

Le coeur 1 ne contient donc que de l'affichage : le moteur sonore est ailleurs (coeur 0, voir plus bas).

## Broches (modes lus dans `setup()`, Arduino : 0 INPUT, 1 OUTPUT, 2 INPUT_PULLUP, 3 INPUT_PULLDOWN)
| GPIO | Mode | Role |
|---|---|---|
| 14, 15, 19, 18, 23 | INPUT_PULLUP | boutons 1, 2, 3, 4, 5 (confirme) |
| 28 | INPUT | entree analogique (ADC2), probablement la sortie du multiplexeur de potentiometres |
| 4 | INPUT_PULLDOWN | inconnu |
| 11, 12, 13 | OUTPUT | inconnu (lignes de selection du multiplexeur ?) |
| 8, 16, 25 | OUTPUT | sorties de declenchement : mises a 0 par `FUN_10003b40` apres 1024 boucles (25 = aussi la LED de la carte) |
| 2, 3, 9, 17 | OUTPUT | inconnu |
| 20 | OUTPUT | voyant, ecrit par le bouton 1 (potBank) |
| 21 | OUTPUT | voyant, remis a 0 par l'appui long du bouton 3 |

## Structure de loop() (coeur 0)
- Chaque boucle : `FUN_100040fc`, `FUN_10003b40`, puis `FUN_10004518` ou `FUN_100045b4` selon `0x200071a4`.
- Toutes les 512 boucles : `FUN_100036f4`.
- Toutes les 16384 boucles : `FUN_100042fc` (potentiometres, console serie, boutons).

## Moteur (coeur 0) : ce qui est confirme
- **Audio** : `FUN_100040fc` (rappel enregistre sur l'objet `0x200045f4`) : tant que `FUN_10009004` renvoie vrai,
  boucle de 4 trames : accumulateur de phase 16 bits, `FUN_1000664c(synth, &trame, 1)` pour rendre une trame stereo,
  puis deux `FUN_100091c6(objet, (short)(valeur << 3), 1)` (gauche puis droite).
- **Horloge interne** (`FUN_10004518`, drapeau `0x200071a4` = 0) : tick toutes les `60000 / BPM / 16` ms ; tous les 4 ticks, appel de `FUN_100043b0`.
- **Pas de sequence** `FUN_100043b0` : appelle notamment `FUN_100037ac`, `FUN_10003e90`, `FUN_10003b84`, `FUN_100038b8` (32 pas), `FUN_10003f90`,
  `FUN_1000320c` (random), `FUN_10003774`, `FUN_1000384c`, et envoie la commande 4 au coeur 1.
- Autre mode (`FUN_100045b4`) : `FUN_100042fc` + `FUN_1000456c` a chaque boucle (source de declenchement alternative, non analysee).
