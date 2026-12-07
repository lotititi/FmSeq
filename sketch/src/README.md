# sketch/src

`dbopl_stereo.h/.cpp` sont a nous. Il faut y COPIER, sans les modifier, ces 4 fichiers de https://github.com/lotititi/oplopl :

- `dbopl.cpp`
- `dbopl.h`
- `dosbox.h`
- `adlib.h`

Ne copie pas les fichiers Python (`pyopl.*`, `demo.py`, `setup.py`).

Licence : DOSBox dbopl est sous GPL v2 ou ulterieure (voir `COPYING` du depot oplopl). Si tu publies le resultat, il doit rester sous GPL.

Compilation : Arduino IDE, carte Raspberry Pi Pico (Arduino-Pico). Le dossier du sketch doit porter le nom du fichier principal
(renomme `sketch/` en `omnicyclon/` en local). Les fichiers de `src/` sont compiles automatiquement.
