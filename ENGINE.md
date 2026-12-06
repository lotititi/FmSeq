# Architecture du firmware OMNICYCLON / PERCUSEQ (synthese)

Legende : [OK] lu directement dans le binaire, [?] deduction a verifier.

## Deux coeurs
- **Coeur 0** (`setup()` 0x10004620, `loop()` 0x100045c0) : entrees, sequenceur, puce FM, audio.
- **Coeur 1** (`setup1()` 0x100035fc, `loop1()` 0x1000360c) : uniquement l'ecran OLED. Il depile des paires (commande, donnee) de `rp2040.fifo` et appelle `FUN_10006b6c`.
- Ecran [OK] : SSD1306 en I2C, SDA = GPIO 6, SCL = GPIO 7 (`FUN_10007f5c(...,6)`, `FUN_10007ff0(...,7)`), `begin(2, 0x3C, true, true)`.
  En cas d'echec : `Serial.println("SSD1306 allocation failed")` puis boucle infinie (`FUN_1000691c`).
- Commande 4 : `FUN_10006988` dessine un rectangle (0,0,21,14) puis imprime `pas + 1` (numero du pas courant) [OK].

## Boucle du coeur 0
- A chaque boucle : `FUN_100040fc` (audio), `FUN_10003b40` (fin des impulsions), puis horloge (`FUN_10004518`) ou horloge externe (`FUN_100045b4`).
- Toutes les 512 boucles : `FUN_100036f4` (LFO). Toutes les 16384 boucles : `FUN_100042fc` (potentiometres, console serie, boutons).
- Horloge interne [OK] : un tick toutes les `60000 / BPM / 16` ms ; un pas tous les 4 ticks.
- Horloge externe [OK] : si le potentiometre de BPM (banque 1, pot 0) est inferieur a 83, le drapeau `0x200071a4` passe a 1 et un front montant sur le **GPIO 4** declenche un pas (`FUN_1000456c`).

## Son : emulation d'une puce FM de type OPL2 [?]
- Objet `0x20002868`. `FUN_100063c8` et `FUN_10006094` construisent les tables (sinus, exponentielle, formes d'onde, taux d'attaque) ; `FUN_1000664c(synth, trame, n)` rend des trames stereo (drapeau `+0x1160` : mode OPL2 / OPL3).
- Sortie : `PWMAudio` stereo [?] ; le rappel `FUN_100040fc` ecrit `(short)(echantillon << 3)` pour chaque canal.
- `FUN_1000384c(registre, valeur)` = ecriture d'un registre de la puce. Registres vus : `0x40+n` (niveau, `FUN_10003f5c`, 6 bits), `0xA0+n` (frequence, `FUN_10003f84`), `0xB0..0xB8` (bit 0x20 = key-on, bascule dans le pas), `0x80..0x9F` (sustain/release, nibbles ajustes si `isFilterinRegisters`), `0xD0..0xD7` (`FUN_100038b8`, suite pseudo-aleatoire, extension propre au firmware ?).

## Pas de sequence (`FUN_100043b0`) [OK pour l'enchainement]
1. `FUN_100037ac` : relit 9 registres (une valeur par voix) et envoie la commande 1 au coeur 1.
2. Si mode horloge externe inactif : `FUN_100042fc` + `FUN_1000456c`.
3. Compteurs de pas (modulo 8, modulo 16), `FUN_10003684` (re-tire 256 octets aleatoires), `FUN_100036b0` (256 notes 0..63, graine 1000), `FUN_10003e90`, `FUN_10003b84` (impulsion sur GPIO 8 et 16).
4. Commande 4 au coeur 1 (numero du pas).
5. Pour chaque voix : tirage aleatoire, note via la table, `FUN_10003774` (mise en forme selon `mapSet` 0..3), variantes du bit key-on, puis `FUN_1000384c`.
6. `FUN_100038b8` ; si le drapeau de mutation est actif : `FUN_10003f90` (mutation : tire N parametres parmi 18).

## LFO (`FUN_100036f4`) [OK]
Vitesse bornee entre 10 et un maximum ; forme par `FUN_10003290` (0 carree, 1 dent de scie, 2 triangle, profondeur en %) ; sortie `analogWrite(21, valeur + 0x7f)`.

## Broches (confirmees dans `setup()` et les fonctions)
Boutons : 14, 15, 19, 18, 23 (INPUT_PULLUP). Potentiometres : multiplexeur 8 voies, selection GPIO 13, 11, 12 (bits 0, 1, 2), lecture GPIO 28 (moyenne de 8 mesures). Horloge externe : GPIO 4. Impulsions : GPIO 8, 16 (et 25). LFO / voyant : GPIO 21. Voyant banque : GPIO 20. I2C ecran : GPIO 6 / 7.

## Reste a faire
`FUN_10003d50` (sauvegarde), `FUN_10003e90` (chargement de banque conditionnel), `FUN_10003810` et `FUN_1000382e` (masques de registres), routines d'affichage `FUN_100067b0`, `FUN_100067fc`, `FUN_10006758`, `FUN_10006700`, `FUN_100069d4`, et mise a jour du sketch avec tous ces elements.
