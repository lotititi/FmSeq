# Charger le firmware dans Ghidra (procedure validee, Ghidra 12.x)

1. `uf2_to_bin.py firmware.uf2 omnicyclon.bin` pour obtenir l'image binaire.
2. Ghidra : `File > Import File`, format **Raw Binary**.
3. Langage : **ARM:LE:32:Cortex** (colonne Endian = *little*). Attention : la variante `BE` donne un desassemblage faux.
   Compilateur : `default`.
4. `Options...` : Block name `flash`, **Base Address `10000000`**.
5. Ouvrir le programme, repondre **Non** a l'analyse automatique.
6. `Window > Script Manager` > "Create New Script" > Java > nom `FindFunctions` ; coller `FindFunctions.java`, enregistrer, executer.
   Le script verifie le langage, cree les blocs RAM/PERIPH/SIO, force TMode=1, efface le listing et cree
   les fonctions (vecteurs + prologues `push {..., lr}`). Il affiche le total dans la Console.
7. `Analysis > Auto Analyze` avec **Aggressive Instruction Finder**.
8. Les chaines de l'application se trouvent vers `0x100194c0`-`0x10019800`. Le code de l'auteur se situe
   entre `0x3000` et `0x9800` ; tout ce qui est au-dela de `0x9800` est du core/bibliotheque et apres `0x19000` des donnees.

## Pieges rencontres
- `halt_baddata()` partout : mauvais langage (BE) ou TMode non applique.
- `Context register change conflicts with one or more instructions` : effacer le listing avant de changer TMode (le script le fait).
- `switch` non recuperes par Ghidra (`Could not recover jumptable`) : les aiguilleurs `FUN_10019300`/`FUN_10019310`
  sont des trampolines vers des routines en RAM ; decoder la table (octets apres le `bl`) a la main.
- Les fonctions creees apres `0x19000` par le balayage sont de fausses fonctions (donnees) : les ignorer.
