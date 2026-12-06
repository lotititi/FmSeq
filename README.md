# FmSeq

Rétro-ingénierie (usage personnel) du firmware **OMNICYCLON / PERCUSEQ** : un instrument musical génératif sur RP2040.
Le fichier `.uf2` d'origine n'est pas versionné (firmware tiers).

## Identification
- RP2040 (Cortex-M0+), flash XIP `0x10000000`, image de 126 Ko, Arduino-Pico 5.4.3, TinyUSB, newlib, LittleFS.
- **Deux coeurs** : le coeur interface (boutons, potentiometres, console serie) envoie des commandes
  (deux mots : commande puis donnee) au coeur 1 (`setup1`/`loop1`) via `rp2040.fifo.push` (`FUN_100032de`).
- 5 boutons (GPIO 14, 15, 19, 18, 23, anti-rebond 25 ms), 8 potentiometres x 2 banques (ADC 12 bits).
- 10 gammes (CHRM, MIN, MAJ, PMIN, BLMI, PHRY, DORI, HRMI, MEMI, PMAJ) et 32 parametres (LFO, ADSR, BPM, MAPA/B/C, XMAP/YMAP...).
- Console serie USB : `1`-`4` (LOAD 0-3 = graine aleatoire 1000+n), `s` (sauvegarde), `a c f h m n v x z` (parametres).

## Contenu
| Fichier | Role |
|---|---|
| `uf2_to_bin.py` | UF2 -> image binaire (+ verification du CRC du stage 2) |
| `FindFunctions.java` | script Ghidra : TMode, blocs memoire, creation des fonctions |
| `GHIDRA_GUIDE.md` | procedure de chargement validee et pieges |
| `RAM_MAP.md` | adresses RAM identifiees et plages des potentiometres |
| `sketch/omnicyclon.ino` | reconstruction provisoire annotee [OK] / [?] / [TODO] |

## Etat
Reconstruit : boutons, potentiometres, console serie, libelles, protocole inter-coeurs.
A faire : `loop1()` du second coeur en `0x1000360c` (lecteur de `rp2040.fifo`, moteur), lecture des potentiometres
(`FUN_10003bb0`, `FUN_10003bf4`), ecran SSD1306 (`FUN_1000691c`), sauvegarde (`FUN_10003d50`).
