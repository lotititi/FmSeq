#pragma once
// Couche stereo par canal au-dessus de DOSBox dbopl (le firmware d'origine ajoute un champ "pan" a chaque canal :
// registres 0xD0..0xD8, 0 = gauche ... 255 = droite). dbopl.cpp / dbopl.h restent NON modifies.
#include <stdint.h>
#include "dbopl.h"

namespace DBOPL { void InitTables(void); }

struct OplStereo {
  DBOPL::Chip chip;
  uint8_t pan[9];
  void begin(uint32_t rate);                       // tables + Setup(rate)
  void write(uint8_t reg, uint8_t val);            // 0xD0..0xD8 = panoramique, sinon registre OPL
  void render(int32_t* L, int32_t* R, uint32_t n); // n trames
};
