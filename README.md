# FmSeq

Rétro-ingénierie (usage personnel) du firmware **OMNICYCLON / PERCUSEQ** : un séquenceur génératif à puce FM émulée sur RP2040.
Le fichier `.uf2` d'origine n'est pas versionné (firmware tiers).

## Contenu
| Fichier | Role |
|---|---|
| `ENGINE.md` | architecture complete : coeurs, horloge, pas de sequence, puce FM, LFO, broches |
| `RAM_MAP.md` | adresses RAM identifiees, plages des potentiometres, commandes inter-coeurs |
| `GHIDRA_GUIDE.md` | procedure de chargement dans Ghidra et pieges rencontres |
| `FindFunctions.java` | script Ghidra : TMode, blocs memoire, creation des fonctions |
| `uf2_to_bin.py` | UF2 -> image binaire (+ verification du CRC du stage 2) |
| `sketch/omnicyclon.ino` | reconstruction provisoire annotee [OK] / [?] / [TODO] (en retard sur ENGINE.md) |

## Etat
Identifie : boutons, potentiometres (multiplexeur), console serie, horloge interne et externe, pas de sequence, LFO, mutation, ecran, protocole inter-coeurs, structure de la puce FM.
A faire : sauvegarde (`FUN_10003d50`), routines d'affichage restantes, mise a jour du sketch avec le contenu de `ENGINE.md`.
