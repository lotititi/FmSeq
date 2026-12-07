// Reconstruction du firmware OMNICYCLON / PERCUSEQ (RP2040, Arduino-Pico).
// Moteur sonore : DOSBox dbopl (sketch/src, a copier depuis lotititi/oplopl) + panoramique par canal.
// Legende : [OK] lu dans le binaire | [?] deduction a verifier | [TODO] non decompile. Non teste sur carte.

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <PWMAudio.h>
#include "src/dbopl_stereo.h"

// ======================= Broches [OK] =======================
// Boutons 14,15,19,18,23 | mux potentiometres : selection 13,11,12, lecture 28 | horloge externe 4 |
// impulsions 8,16,25 | LFO 21 | voyant banque 20 | I2C ecran 6/7 | audio PWM : GP0 (G) et GP1 (D) [?]

struct Btn {
  uint8_t pin; uint32_t debounceMs = 25;
  bool pressed = false, changed = false, raw = false; uint32_t since = 0, lastRaw = 0;
  void begin(uint8_t p) { pin = p; pinMode(p, INPUT_PULLUP); }
  void update() {
    changed = false;
    bool r = !digitalRead(pin);
    if (r != raw) { raw = r; lastRaw = millis(); }
    if (raw != pressed && millis() - lastRaw >= debounceMs) { pressed = raw; changed = true; since = millis(); }
  }
  bool released() { return changed && !pressed; }
};
Btn b1, b2, b3, b4, b5;

// ======================= Etat =======================
uint32_t idx = 0; uint8_t mapSet = 0, potBank = 0, modeFlag = 0;
uint8_t  longTable[7];
uint32_t bpm = 120;
int isMobiusMode, isLFOMode, isLoadBFilter, isForcingRythMode, isFilterinRegisters;
int addressProcessor, audioOutVolume, complexity;
uint8_t patternTable[255], noteTable[256], randTable[256];
int zigzag[255];

// ======================= Coeurs : rp2040.fifo [OK] =======================
// Commandes (numero, donnee) : 0 pot | 1 voix | 4 pas | 5 BPM | 6 index | 9 valeur 0..2 | 10 mapSet
void sendRaw(uint32_t v) { rp2040.fifo.push(v); }
void sendCmd(uint8_t cmd, uint32_t value) { sendRaw(cmd); sendRaw(value); }

// ======================= Potentiometres [OK] =======================
struct Range { int lo, hi; };
const Range POT_RANGE[2][8] = {
  { {0,63},{152,190},{5,64},{32,0},{128,160},{0,255},{0,63},{0,63} },
  { {80,160},{40,5000},{0,100},{0,31},{-15,15},{-15,15},{-15,15},{-15,15} }
};
int potRaw[2][8], potPrev[2][8], potValue[2][8], potSaved[2][8];
uint8_t activeBank = 0;
volatile int16_t sharedPotValue;
int potThreshold = 8;                      // variable en RAM (0x20000e38), valeur initiale inconnue : a regler [TODO]

int readPotRaw(int ch) {                   // FUN_10003bb0
  digitalWrite(13, ch & 1); digitalWrite(11, (ch >> 1) & 1); digitalWrite(12, (ch >> 2) & 1);
  int sum = 0; for (int i = 0; i < 8; i++) sum += analogRead(28);
  return sum / 8;
}
int filterPot(int raw, int old) { return (abs(raw - old) > potThreshold) ? raw : old; }   // FUN_10003bf4
void notifyPot(uint8_t index, int16_t value) { sendRaw(0); sendRaw(index); sharedPotValue = value; }   // FUN_100037e8
void updatePots(uint8_t requestedBank) {  // FUN_10003c10
  if (requestedBank == activeBank) {
    for (int i = 0; i < 8; i++) {
      potPrev[activeBank][i] = potRaw[activeBank][i];
      potRaw[activeBank][i]  = filterPot(readPotRaw(i), potRaw[activeBank][i]);
      if (potRaw[activeBank][i] != potPrev[activeBank][i]) {
        const Range& r = POT_RANGE[activeBank][i];
        potValue[activeBank][i] = map(potRaw[activeBank][i], 0, 4095, r.lo, r.hi);
        notifyPot(i + activeBank * 8, potValue[activeBank][i]);
      }
    }
  } else {
    for (int i = 0; i < 8; i++) potSaved[activeBank][i] = potRaw[activeBank][i];
    activeBank = requestedBank;
    for (int i = 0; i < 8; i++) potRaw[activeBank][i] = potPrev[activeBank][i] = readPotRaw(i);
  }
}

// ======================= Puce FM : dbopl + panoramique [OK] =======================
OplStereo opl;
uint8_t oplShadow[256];
uint8_t nibbleHiMinus(uint8_t v, int d) { int h = (v >> 4) - d; h = h < 0 ? 0 : (h > 15 ? 15 : h); return (v & 0x0F) | (h << 4); }   // FUN_10003810
uint8_t nibbleLoMinus(uint8_t v, int d) { int l = (v & 0x0F) - d; l = l < 0 ? 0 : (l > 15 ? 15 : l); return (v & 0xF0) | l; }   // FUN_1000382e
void oplWrite(uint8_t reg, uint8_t val) {          // FUN_1000384c
  if (isFilterinRegisters && (uint8_t)(reg - 0x80) < 0x20) {
    int sl = potValue[1][reg < 0x90 ? 4 : 6], rr = potValue[1][reg < 0x90 ? 5 : 7];
    val = (nibbleHiMinus(val, sl) & 0xF0) | (nibbleLoMinus(val, rr) & 0x0F);
  } else if (reg < 4) return;
  opl.write(reg, val);                              // 0xD0..0xD8 = panoramique par canal
  oplShadow[reg] = val;
}
void oplLevel(int n, uint8_t v) { if (v > 0x3F) v = 0x3F; oplWrite((0x40 + n) & 0xFF, (oplShadow[(0x40 + n) & 0xFF] & 0xC0) | v); }   // FUN_10003f5c
void oplFreq(int n, uint8_t v)  { oplWrite((0xA0 + n) & 0xFF, v); }                                                                    // FUN_10003f84

// ======================= Tables aleatoires [OK] =======================
void regenRand()  { randomSeed(1000); for (int i = 0; i < 256; i++) randTable[i] = random(0xff); }   // FUN_10003684 (graine variable)
void regenNotes() { randomSeed(1000); for (int i = 0; i < 256; i++) noteTable[i] = random(0x40); }   // FUN_100036b0
void regenPattern() { for (int i = 0; i < 255; i++) patternTable[i] = random(0xff); }                // FUN_100036d8
void regenZigzag()  { for (int i = 0; i < 255; i++) zigzag[i] = (i & 1) ? (i >> 1) : -(i >> 1); }    // FUN_100035dc

// ======================= LFO [OK] =======================
struct Lfo { uint8_t shape; uint8_t depth; uint16_t speed; uint32_t phase, inc, rate; };   // 0x20003ea8
Lfo lfo = { 0, 100, 100, 0, 5, 24858 };
int lfoWave(int shape, int depth, uint8_t ph) {     // FUN_10003290
  int v = 0;
  if (shape == 0) v = (ph < 0x80) ? 0x7F : -0x80;
  else if (shape == 1) v = 0x7F - ((0xFF * ph) >> 8);
  else if (shape == 2) v = (ph < 0x80) ? ((ph * 0x1FE) >> 8) - 0x80 : 0x7F - ((0x1FE * (ph - 0x80)) >> 8);
  return (int8_t)((v * depth) / 100);
}
int lfoAtPhase(int offset) { return lfoWave(lfo.shape, lfo.depth, (offset + (lfo.phase >> 8)) & 0xFF); }   // FUN_100035c8 [OK]
void lfoTask() {                                    // FUN_100036f4 : toutes les 512 boucles
  uint32_t sp = lfo.speed; if (sp > 20000) sp = 20000; else if (sp < 10) sp = 10;   // borne 20000 lue [OK]
  lfo.inc = (uint32_t)(((uint64_t)sp << 16) / ((uint64_t)lfo.rate * 1000)); if (!lfo.inc) lfo.inc = 1;
  analogWrite(21, lfoWave(lfo.shape, lfo.depth, (lfo.phase >> 8) & 0xFF) + 0x7F);
}

// ======================= Panoramique aleatoire : FUN_100038b8 [OK] =======================
uint16_t lcgState = 1; int16_t lcgSeedAdd = 0;      // lcgSeedAdd = variable en RAM (DAT_100038f0) [TODO]
void randomPan() {
  lcgState = (uint16_t)((int16_t)lfo.phase + lcgSeedAdd);
  for (uint8_t reg = 0xD0; reg < 0xD8; reg++) {
    lcgState = (uint16_t)(lcgState * 2053 + 13849);
    oplWrite(reg, ((lcgState >> 8) + lcgState) & 0xFF);
  }
}

// ======================= Mutation (MUTA) [OK] =======================
void mutate(int seed) {                             // FUN_10003f90
  randomSeed(seed);
  bool used[20] = {0}; int done = 0, wanted = potValue[1][2] / 10;
  while (done < wanted) {
    int n = random(1, 0x13);
    if (used[n]) continue;
    used[n] = true; done++;
    int r = random(0xFF), mode = random(4);
    int v = (mode == 0) ? lfoWave(lfo.shape, lfo.depth, (lfo.phase >> 8) & 0xFF)
                        : lfoAtPhase(mode == 1 ? 0x40 : (mode == 2 ? 0x80 : 0xC0));
    uint8_t val = ((v + 0x7F) >> 2) & 0xFF;
    if (r <= 0x80) oplFreq(n, val); else oplLevel(n, val);
  }
}

// ======================= Pas de sequence : FUN_100043b0 =======================
uint8_t mapMask = 0xFF, mapOff = 0, transpose = 0;  // variables en RAM non lues [TODO]
int idxOffset = 0;                                  // DAT_10004500 [TODO]
uint8_t mapNote(uint8_t v) {                        // FUN_10003774
  switch (mapSet) {
    case 0: return v & mapMask;
    case 1: return ((v - mapOff - 0x20) & 0x3F) << 2;
    case 2: return ((v - mapOff) & 0x3F) << 2;
    default: return v;
  }
}
uint8_t stepCount = 0, patIdx = 0, voiceCount = 4, keyMode = 0; bool mutationOn = false; uint32_t seedBank = 0;
volatile bool gateOn = false; uint32_t gateCount = 0;
void triggerGate() { digitalWrite(8, HIGH); digitalWrite(16, HIGH); gateOn = true; gateCount = 0; }   // FUN_10003b84
void refreshVoices() { sendCmd(1, 0); /* + lecture de l'enveloppe des 9 voix : FUN_100037ac [TODO] */ }
void bankStep() {                                   // FUN_10003e90 + FUN_10003e40 [?]
  sendCmd(7, seedBank % 32);
  /* si table[patIdx] <= potValue[0][6] : randomSeed((int16_t)seedBank), chargement du preset seedBank & 0x1F [TODO] */
}
void uiTask();
void stepSequencer() {
  refreshVoices();
  if (modeFlag == 0) uiTask();
  stepCount++;
  regenRand(); regenNotes(); bankStep(); triggerGate();
  if (stepCount > 15) { stepCount = 0; lfo.speed = potValue[0][7]; }   // [OK]
  sendCmd(4, stepCount);
  for (int v = 0; v < voiceCount; v++) {
    int base = zigzag[(v + potValue[0][3]) % 255];
    int ix = random(((potValue[0][4] - 0x80) * 4) & 0xFF) + base + idxOffset;   // [OK]
    uint8_t val = mapNote((transpose + noteTable[ix & 0xFF]) & 0xFF);
    if (keyMode == 1 && (uint32_t)(ix - 0xA8) < 9) val |= 0x20;
    else if (keyMode == 2 && (uint32_t)(ix - 0xA8) < 9) val ^= 0x20;
    oplWrite((ix + 8) & 0xFF, val);
  }
  randomPan();
  if (mutationOn) mutate(potValue[1][3]);
}

// ======================= Horloge, impulsions, audio =======================
uint32_t lastTick = 0; uint8_t tickCount = 0;
void clockInternal() {                              // FUN_10004518
  int32_t period = 60000 / bpm;
  if (lastTick + period / 16 < millis()) { lastTick = millis(); if (tickCount == 3) { tickCount = 0; stepSequencer(); } else tickCount++; }
}
bool extPrev = false;
void clockExternal() {                              // FUN_1000456c
  uint32_t v = potValue[1][0];
  modeFlag = (v < 0x53) ? 1 : 0;
  if (v < 0x53) { bool now = digitalRead(4); if (now && !extPrev) stepSequencer(); extPrev = now; }
}
void gateTask() {                                   // FUN_10003b40
  if (!gateOn) return;
  if (gateCount + 1 < 0x400) gateCount++;
  else { gateOn = false; gateCount = 0; digitalWrite(8, LOW); digitalWrite(25, LOW); digitalWrite(16, LOW); }
}

PWMAudio pwm(0, true);                              // constructeur lu : (0, true) [OK]
static inline int16_t clip16(int32_t x) { return x > 32767 ? 32767 : (x < -32768 ? -32768 : x); }
void audioFill() {                                  // FUN_100040fc : 4 trames par passage
  while (pwm.availableForWrite() > 0) for (int i = 0; i < 4; i++) {
    lfo.phase = (lfo.phase + lfo.inc) & 0xFFFF;
    int32_t l, r; opl.render(&l, &r, 1);
    pwm.write(clip16(l << 3), true);                // << 3 comme l'original ; retirer si ca sature
    pwm.write(clip16(r << 3), true);
  }
}

// ======================= Console serie [OK] =======================
void saveBanks() {                                  // FUN_10003d50
  Serial.println("init save    ");
  for (int i = 0; i < 255; i++) { Serial.print(patternTable[i], DEC); Serial.print(","); }
  Serial.println("end save    ");
}
void loadBank(uint8_t n) { randomSeed(1000 + n); Serial.print("loading: "); Serial.println(1000 + n); }   // FUN_10003dc4
void handleSerial() {                               // FUN_10004174
  if (!Serial.available()) return;
  char c = Serial.read();
  switch (c) {
    case '1': case '2': case '3': case '4': Serial.print("LOAD "); Serial.println(c - '1'); loadBank(c - '1'); break;
    case 'a': Serial.print("isMobiusMode: ");        break;
    case 'b': regenZigzag();                           break;
    case 'c': Serial.print("addressProcessor: ");    Serial.println(addressProcessor, DEC); break;
    case 'f': Serial.print("isFilterinRegisters: "); break;
    case 'h': Serial.print("isLFOMode: ");           break;
    case 'm': Serial.print("isLoadBFilter: ");       break;
    case 'n': Serial.print("isForcingRythMode: ");   break;
    case 's': saveBanks();                            break;
    case 'v': Serial.print("complexity: ");          break;
    case 'x': Serial.print("audioOutVolume: ");      break;
    case 'z': break;
    default: break;
  }
}

// ======================= Boutons [OK] =======================
void handleButtons() {                              // FUN_10003900
  b1.update(); b2.update(); b3.update(); b4.update(); b5.update();
  if (!b5.pressed) {
    if (b4.released()) { idx = (idx == 0) ? 6 : idx - 1; sendCmd(6, longTable[idx]); }
    if (b3.released()) { Serial.println("PERCUSEQ"); regenRand(); }
    return;
  }
  if (b1.released()) { potBank = !potBank; digitalWrite(20, potBank); }
  if (b2.released()) { mapSet = (mapSet + 1) % 4; sendCmd(10, mapSet); }
  if (b4.released()) { idx = (idx + 1) % 7; sendCmd(6, longTable[idx]); }
  /* b3 : appui long > 400 ms = bascule isLFOMode ; appui court : valeur 0..2, sendCmd(9, v) */
}

// ======================= Coeur 1 : ecran 128x64 [OK] =======================
Adafruit_SSD1306* oled;
volatile uint8_t uiEnabled = 0;
void uiCommand(uint32_t cmd, uint32_t data) {       // FUN_10006b6c
  switch (cmd) {
    case 4: /* FUN_10006988 : rectangle (0,0,21,14) + numero du pas (data + 1) */ break;
    case 1: /* FUN_100069d4 : cadre, libelle + valeur du pot, 9 barres d'activite */ break;
    case 5: /* FUN_100067b2 : BPM, texte taille 2, haut droite */ break;
    case 6: /* FUN_100067fc */ break;
    case 9: /* FUN_10006758 : "M:" */ break;
    case 10: /* FUN_10006700 : "S:" (mapSet) */ break;
    default: break;
  }
}
void setup1() {                                     // FUN_1000691c
  Wire.setSDA(6); Wire.setSCL(7);
  oled = new Adafruit_SSD1306(128, 64, &Wire, -1);
  if (!oled->begin(SSD1306_SWITCHCAPVCC, 0x3C, true, true)) { Serial.println("SSD1306 allocation failed"); for (;;) {} }
  /* ecran de version "1.35" : FUN_10006848 */
}
void loop1() {                                      // FUN_1000360c
  if (rp2040.fifo.available() >= 2) {
    uint32_t cmd = rp2040.fifo.pop(), data = rp2040.fifo.pop();
    if (uiEnabled) uiCommand(cmd, data);
  }
}

// ======================= Coeur 0 =======================
void uiTask() { updatePots(potBank); handleSerial(); handleButtons(); }   // FUN_100042fc (+ commande 5 si BPM change)

void setup() {                                      // FUN_10004620
  pinMode(13, OUTPUT); pinMode(11, OUTPUT); pinMode(12, OUTPUT);
  b1.begin(14); b2.begin(15); b3.begin(19); b4.begin(18); b5.begin(23);
  pinMode(28, INPUT);
  const uint8_t outs[] = {2, 3, 9, 16, 17, 21, 20, 25, 8};
  for (uint8_t p : outs) pinMode(p, OUTPUT);
  pinMode(4, INPUT_PULLDOWN);
  analogReadResolution(12);                         // probable [?]
  opl.begin(24858);                                 // FUN_100066bc
  pwm.setBuffers(4, 32);                            // FUN_10008ec4 [OK]
  pwm.setFrequency(24858);
  pwm.onTransmit(audioFill);                        // FUN_100091b0 [OK]
  pwm.begin();                                      // FUN_100093fc
  regenRand(); regenNotes(); randomSeed(1); regenPattern(); saveBanks(); regenZigzag();
  sendCmd(5, bpm);
}

void loop() {                                       // FUN_100045c0
  static uint16_t slow = 0, mid = 0;
  if (slow + 1 < 0x4000) slow++; else { slow = 0; uiTask(); }
  if (mid + 1 < 0x200)   mid++;  else { mid = 0; lfoTask(); }
  audioFill();
  gateTask();
  if (modeFlag == 0) clockInternal(); else { uiTask(); clockExternal(); }
}
