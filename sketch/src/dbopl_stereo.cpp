#include "dbopl_stereo.h"

void OplStereo::begin(uint32_t rate) {
  DBOPL::InitTables();
  chip.Setup(rate);
  for (int i = 0; i < 9; i++) pan[i] = 128;
}

void OplStereo::write(uint8_t reg, uint8_t val) {
  if (reg >= 0xD0 && reg <= 0xD8) pan[reg - 0xD0] = val;
  else chip.WriteReg(reg, val);
}

void OplStereo::render(int32_t* L, int32_t* R, uint32_t total) {
  static int32_t tmp[512];
  while (total > 0) {
    uint32_t n = chip.ForwardLFO(total > 512 ? 512 : total);
    for (uint32_t i = 0; i < n; i++) { L[i] = 0; R[i] = 0; }
    for (DBOPL::Channel* ch = chip.chan; ch < chip.chan + 9; ) {
      DBOPL::Channel* first = ch;
      for (uint32_t i = 0; i < n; i++) tmp[i] = 0;
      ch = (ch->*(ch->synthHandler))(&chip, n, tmp);
      int p = pan[first - chip.chan];
      for (uint32_t i = 0; i < n; i++) {
        L[i] += (tmp[i] * (255 - p)) >> 8;      // meme mixage que le firmware d'origine
        R[i] += (tmp[i] * p) >> 8;
      }
    }
    total -= n; L += n; R += n;
  }
}
