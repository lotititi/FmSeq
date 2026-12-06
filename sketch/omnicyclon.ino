// Reconstruction PROVISOIRE du firmware OMNICYCLON / PERCUSEQ (RP2040, Arduino-Pico).
// Ce sketch NE COMPILE PAS tel quel : il manque l'emulateur de puce FM (type OPL2, 24858 Hz) et le branchement
// de la sortie audio PWM stereo, marques [TODO]. Les noms sont deduits des textes du binaire.
// Legende : [OK] lu dans le binaire | [?] deduction a verifier | [TODO] non decompile.
// Voir ENGINE.md (architecture) et RAM_MAP.md (adresses d'origine).

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ======================= Broches [OK] =======================
// Boutons 14,15,19,18,23 (INPUT_PULLUP) ; multiplexeur de potentiometres : selection 13,11,12, lecture 28 ;
// horloge externe 4 ; impulsions 8,16,25 ; LFO 21 ; voyant banque 20 ; I2C ecran 6 (SDA), 7 (SCL).

struct Btn {
  uint8_t pin; uint32_t debounceMs = 25;                                 // 25 ms [OK]
  bool pressed = false, changed = false, raw = false; uint32_t since = 0, lastRaw = 0;
  void begin(uint8_t p) { pin = p; pinMode(p, INPUT_PULLUP); }
  void update() {
    changed = false;
    bool r = !digitalRead(pin);                                          // actif a 0 [?]
    if (r != raw) { raw = r; lastRaw = millis(); }
    if (raw != pressed && millis() - lastRaw >= debounceMs) { pressed = raw; changed = true; since = millis(); }
  }
  bool released() { return changed && !pressed; }
};
Btn b1, b2, b3, b4, b5;     // b5 = "shift"

// ======================= Etat [adresses d'origine en commentaire] =======================
uint32_t idx = 0;           // 0x20000e3c, 0..6
uint8_t  mapSet = 0;        // 0x20000ec8, 0..3
uint8_t  potBank = 0;       // 0x200072aa
uint8_t  longTable[7];      // 0x20000ec0 [?]
uint8_t  modeFlag = 0;      // 0x200071a4 : 0 = horloge interne, 1 = horloge externe (GPIO 4) [OK]
uint32_t bpm = 120;         // 0x20000ecc : banque 1 / pot 0 (80..160)
int isMobiusMode, isLFOMode, isLoadBFilter, isForcingRythMode, isFilterinRegisters;
int addressProcessor, audioOutVolume, complexity;
uint8_t  patternTable[255]; // table de 255 octets (aleatoire 0..254) ecrite par la commande serie 's' [OK]
uint8_t  noteTable[256];    // 256 notes 0..63, graine 1000 [OK]
uint8_t  randTable[256];    // 256 octets 0..255 [OK]
int      zigzag[255];       // 0, 0, -1, 1, -2, 2 ... (commande serie 'b') [OK]

// ======================= Communication entre coeurs [OK] =======================
// FUN_100032de = rp2040.fifo.push ; une commande = deux mots (numero, donnee).
// 0 pot change (index) | 1 activite des 9 voix | 4 numero du pas | 5 BPM | 6 index | 9 valeur 0..2 | 10 mapSet
void sendRaw(uint32_t v) { rp2040.fifo.push(v); }
void sendCmd(uint8_t cmd, uint32_t value) { sendRaw(cmd); sendRaw(value); }

// ======================= Potentiometres : 8 voies x 2 banques =======================
struct Range { int lo, hi; };
const Range POT_RANGE[2][8] = {            // table a 0x100199fc [OK]
  { {0,63},{152,190},{5,64},{32,0},{128,160},{0,255},{0,63},{0,63} },
  { {80,160},{40,5000},{0,100},{0,31},{-15,15},{-15,15},{-15,15},{-15,15} }   // pot 0 = BPM ; 4..7 = decalages sustain/release
};
int potRaw[2][8], potPrev[2][8], potValue[2][8], potSaved[2][8];
uint8_t activeBank = 0;
volatile int16_t sharedPotValue;           // 0x20006c82
const int POT_THRESHOLD = 8;               // seuil du filtre (valeur en RAM, non lue) [TODO]

int readPotRaw(int ch) {                   // FUN_10003bb0 [OK]
  digitalWrite(13, ch & 1); digitalWrite(11, (ch >> 1) & 1); digitalWrite(12, (ch >> 2) & 1);
  int sum = 0; for (int i = 0; i < 8; i++) sum += analogRead(28);
  return sum / 8;                          // ADC 12 bits attendu (0..4095) : analogReadResolution(12) [?]
}
int filterPot(int raw, int old) { return (abs(raw - old) > POT_THRESHOLD) ? raw : old; }   // FUN_10003bf4 [OK]

void notifyPot(uint8_t index, int16_t value) {      // FUN_100037e8 : cmd 0
  sendRaw(0); sendRaw(index); sharedPotValue = value;
}
void updatePots(uint8_t requestedBank) {            // FUN_10003c10 [OK]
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
  } else {                                          // changement de banque : reprise de valeur
    for (int i = 0; i < 8; i++) potSaved[activeBank][i] = potRaw[activeBank][i];
    activeBank = requestedBank;
    for (int i = 0; i < 8; i++) potRaw[activeBank][i] = potPrev[activeBank][i] = readPotRaw(i);
  }
}

// ======================= Puce FM (type OPL2) : ecriture de registres =======================
uint8_t oplShadow[256];
void oplHwWrite(uint8_t reg, uint8_t val) { /* TODO emulateur : FUN_10006644 */ }
uint8_t nibbleHiMinus(uint8_t v, int d) { int h = (v >> 4) - d; h = h < 0 ? 0 : (h > 15 ? 15 : h); return (v & 0x0F) | (h << 4); }   // FUN_10003810 [OK]
uint8_t nibbleLoMinus(uint8_t v, int d) { int l = (v & 0x0F) - d; l = l < 0 ? 0 : (l > 15 ? 15 : l); return (v & 0xF0) | l; }   // FUN_1000382e [OK]

void oplWrite(uint8_t reg, uint8_t val) {           // FUN_1000384c [OK]
  if (isFilterinRegisters && (uint8_t)(reg - 0x80) < 0x20) {         // registres sustain/release 0x80..0x9F
    int sl = potValue[1][reg < 0x90 ? 4 : 6];                         // decalages (pots 4..7 de la banque 1)
    int rr = potValue[1][reg < 0x90 ? 5 : 7];
    val = (nibbleHiMinus(val, sl) & 0xF0) | (nibbleLoMinus(val, rr) & 0x0F);
  } else if (reg < 4) return;
  oplHwWrite(reg, val);
  oplShadow[reg] = val;
}
void oplLevel(int n, uint8_t v) { if (v > 0x3F) v = 0x3F; oplWrite((0x40 + n) & 0xFF, (oplShadow[0x40 + n] & 0xC0) | v); }   // FUN_10003f5c [OK]
void oplFreq(int n, uint8_t v)  { oplWrite((0xA0 + n) & 0xFF, v); }                                                             // FUN_10003f84 [OK]

// ======================= Tables aleatoires [OK] =======================
void regenRand()  { randomSeed(1000 /* *DAT_100036a8 */); for (int i = 0; i < 256; i++) randTable[i] = random(0xff); }   // FUN_10003684 (graine variable)
void regenNotes() { randomSeed(1000); for (int i = 0; i < 256; i++) noteTable[i] = random(0x40); }                          // FUN_100036b0
void regenPattern() { for (int i = 0; i < 255; i++) patternTable[i] = random(0xff); }                                         // FUN_100036d8
void regenZigzag()  { for (int i = 0; i < 255; i++) zigzag[i] = (i & 1) ? (i >> 1) : -(i >> 1); }                            // FUN_100035dc

// ======================= LFO [OK] =======================
struct Lfo { uint8_t shape; uint8_t depth; uint16_t speed; uint32_t phase, inc, rate; };   // objet 0x20003ea8
Lfo lfo = { 0, 100, 100, 0, 5, 24858 };            // 24858 = 49716 / 2 : frequence d'echantillonnage [OK]
int lfoWave(int shape, int depth, uint8_t ph) {    // FUN_10003290 : valeur -128..127 mise a l'echelle (profondeur %)
  int v = 0;
  if (shape == 0) v = (ph < 0x80) ? 0x7F : -0x80;                         // carree
  else if (shape == 1) v = 0x7F - ((0xFF * ph) >> 8);                      // dent de scie
  else if (shape == 2) v = (ph < 0x80) ? ((ph * 0x1FE) >> 8) - 0x80 : 0x7F - ((0x1FE * (ph - 0x80)) >> 8);   // triangle
  return (int8_t)((v * depth) / 100);
}
void lfoTask() {                                    // FUN_100036f4 : toutes les 512 boucles
  /* if (lfoActive) */ {
    uint32_t sp = lfo.speed; if (sp < 10) sp = 10;                         // borne haute non lue [TODO]
    uint64_t div = (uint64_t)lfo.rate * 1000; lfo.inc = div ? (uint32_t)(((uint64_t)sp << 16) / div) : 1; if (!lfo.inc) lfo.inc = 1;
    analogWrite(21, lfoWave(lfo.shape, lfo.depth, (lfo.phase >> 8) & 0xFF) + 0x7F);
  }
}

// ======================= Mutation (MUTA) [OK pour la logique] =======================
int lfoAtPhase(int offset) { return 0; /* TODO FUN_100035c8 */ }
void mutate(int seed) {                             // FUN_10003f90
  randomSeed(seed);
  bool used[20] = {0}; int done = 0, wanted = potValue[1][2] / 10;           // 0..10 parametres (pot 2 de la banque 1) [?]
  while (done < wanted) {
    int n = random(1, 0x13);                         // 1..18 (18 operateurs)
    if (used[n]) continue;
    used[n] = true; done++;
    int r = random(0xFF), mode = random(4), v;
    if (mode == 0) v = lfoWave(lfo.shape, lfo.depth, (lfo.phase >> 8) & 0xFF);
    else v = lfoAtPhase(mode == 1 ? 0x40 : (mode == 2 ? 0x80 : 0xC0));
    uint8_t val = ((v + 0x7F) >> 2) & 0xFF;          // 0..63
    if (r <= 0x80) oplFreq(n, val); else oplLevel(n, val);
  }
}

// ======================= Pas de sequence : FUN_100043b0 =======================
uint8_t  mapMask = 0xFF, mapOff = 0, transpose = 0;   // globales non lues [TODO]
uint8_t  mapNote(uint8_t v) {                         // FUN_10003774 [OK]
  switch (mapSet) {
    case 0: return v & mapMask;
    case 1: return ((v - mapOff - 0x20) & 0x3F) << 2;
    case 2: return ((v - mapOff) & 0x3F) << 2;
    default: return v;
  }
}
uint8_t stepCount = 0, patIdx = 0, voiceCount = 4, keyMode = 0;   // 0x20001cc? ; nombre de voix ; 0/1/2 : mode key-on [?]
bool    mutationOn = false;
uint32_t seedBank = 0;
void triggerGate() { digitalWrite(8, HIGH); digitalWrite(16, HIGH); /* + drapeau et compteur de FUN_10003b40 */ }   // FUN_10003b84
void refreshVoices() { for (int i = 0; i < 9; i++) { /* oplShadow lu pour la voix i : FUN_1000666c */ } sendCmd(1, 0); }   // FUN_100037ac
void bankStep() {                                     // FUN_10003e90 [?]
  sendCmd(7, seedBank % 32);                          // ignoree par le coeur 1
  /* si seuil atteint : randomSeed(seedBank); chargement de la banque (FUN_10003e40, "Bank Loaded") [TODO] */
}
void uiTask();
void stepSequencer() {
  refreshVoices();
  if (modeFlag == 0) { uiTask(); /* FUN_1000456c : bascule en horloge externe si BPM < 83 */ }
  stepCount++;
  regenRand(); regenNotes(); bankStep(); triggerGate();
  if (stepCount > 15) stepCount = 0;
  sendCmd(4, stepCount);                              // le coeur 1 affiche stepCount + 1
  for (int v = 0; v < voiceCount; v++) {              // FUN_100043b0 : ecritures de registres aleatoires
    int base = v + potValue[0][3];                    // table d'entiers indexee par (voix + pot 3 banque 0) [?]
    int ix = random(256) + base;                      // index dans noteTable [?]
    uint8_t val = mapNote((transpose + noteTable[ix & 0xFF]) & 0xFF);
    if (keyMode == 1 && (uint32_t)(ix - 0xA8) < 9) val |= 0x20;     // bit key-on [OK]
    else if (keyMode == 2 && (uint32_t)(ix - 0xA8) < 9) val ^= 0x20;
    oplWrite((ix + 8) & 0xFF, val);
  }
  /* FUN_100038b8 : registres 0xD0..0xD7 = suite pseudo-aleatoire (LCG 16 bits, constantes non lues) [TODO] */
  if (mutationOn) mutate(potValue[1][3]);
}

// ======================= Horloge, impulsions, audio =======================
uint32_t lastTick = 0; uint8_t tickCount = 0;
void clockInternal() {                                // FUN_10004518 [OK]
  int32_t period = 60000 / bpm;
  if (lastTick + period / 16 < millis()) {
    lastTick = millis();
    if (tickCount == 3) { tickCount = 0; stepSequencer(); } else tickCount++;
  }
}
bool extPrev = false;
void clockExternal() {                                // FUN_1000456c [OK]
  uint32_t v = potValue[1][0];
  modeFlag = (v < 0x53) ? 1 : 0;                      // BPM minimum = horloge externe
  if (v < 0x53) { bool now = digitalRead(4); if (now && !extPrev) stepSequencer(); extPrev = now; }
}
volatile bool gateOn = false; uint32_t gateCount = 0;
void gateTask() {                                     // FUN_10003b40 [OK] : impulsion de 1024 boucles
  if (!gateOn) return;
  if (gateCount + 1 < 0x400) gateCount++;
  else { gateOn = false; gateCount = 0; digitalWrite(8, LOW); digitalWrite(25, LOW); digitalWrite(16, LOW); }
}
void oplRender(int32_t* frame) { frame[0] = frame[1] = 0; /* TODO FUN_1000664c */ }
bool audioHasRoom() { return false; /* TODO PWMAudio::availableForWrite (FUN_10009004) */ }
void audioWrite(int16_t v) { /* TODO PWMAudio::write (FUN_100091c6) */ }
void audioFill() {                                    // FUN_100040fc [OK]
  while (audioHasRoom()) for (int i = 0; i < 4; i++) {
    lfo.phase = (lfo.phase + lfo.inc) & 0xFFFF;
    int32_t f[2]; oplRender(f);
    audioWrite((int16_t)(f[0] << 3)); audioWrite((int16_t)(f[1] << 3));
  }
}

// ======================= Console serie USB [OK] =======================
void saveBanks() {                                    // FUN_10003d50 : envoie les 255 octets en CSV
  Serial.println("init save    ");
  for (int i = 0; i < 255; i++) { Serial.print(patternTable[i], DEC); Serial.print(","); }
  Serial.println("end save    ");
}
void loadBank(uint8_t n) { randomSeed(1000 + n); Serial.print("loading: "); Serial.println(1000 + n); }   // FUN_10003dc4 : banque = graine
void handleSerial() {                                 // FUN_10004174
  if (!Serial.available()) return;
  char c = Serial.read();
  switch (c) {
    case '1': case '2': case '3': case '4': Serial.print("LOAD "); Serial.println(c - '1'); loadBank(c - '1'); break;
    case 'a': Serial.print("isMobiusMode: ");        break;     // valeur affichee [?]
    case 'b': regenZigzag();                           break;
    case 'c': Serial.print("addressProcessor: ");    Serial.println(addressProcessor, DEC); break;
    case 'f': Serial.print("isFilterinRegisters: "); break;
    case 'h': Serial.print("isLFOMode: ");           break;
    case 'm': Serial.print("isLoadBFilter: ");       break;
    case 'n': Serial.print("isForcingRythMode: ");   break;
    case 's': saveBanks();                            break;
    case 'v': Serial.print("complexity: ");          break;
    case 'x': Serial.print("audioOutVolume: ");      break;
    case 'z': /* volume (inverse de 'x' ?) */         break;
    default: break;
  }
}

// ======================= Boutons : FUN_10003900 [OK] =======================
void handleButtons() {
  b1.update(); b2.update(); b3.update(); b4.update(); b5.update();
  if (!b5.pressed) {
    if (b4.released()) { idx = (idx == 0) ? 6 : idx - 1; sendCmd(6, longTable[idx]); }
    if (b3.released()) { Serial.println("PERCUSEQ"); regenRand(); }           // FUN_10003684
    return;
  }
  if (b1.released()) { potBank = !potBank; digitalWrite(20, potBank); }
  if (b2.released()) { mapSet = (mapSet + 1) % 4; sendCmd(10, mapSet); }
  if (b4.released()) { idx = (idx + 1) % 7; sendCmd(6, longTable[idx]); }
  /* b3 : appui long > 400 ms = bascule isLFOMode ; appui court : valeur 0..2, sendCmd(9, v) */
}

// ======================= Coeur 1 : ecran uniquement [OK] =======================
Adafruit_SSD1306* oled;                               // dimensions non lues [TODO]
volatile uint8_t uiEnabled = 0;                       // 0x20000e28
void uiCommand(uint32_t cmd, uint32_t data) {         // FUN_10006b6c
  switch (cmd) {
    case 4: /* FUN_10006988 : rectangle (0,0,21,14) puis imprime data + 1 (numero du pas) */ break;
    case 1: /* FUN_100069d4 : activite des 9 voix */ break;
    case 5: /* FUN_100067b0 : BPM */ break;
    case 6: /* FUN_100067fc : index */ break;
    case 9: /* FUN_10006758 : "M:" */ break;
    case 10: /* FUN_10006700 : "S:" (mapSet) */ break;
    default: break;                                   // 0 (index du pot), 2, 3, 7, 8
  }
}
void setup1() {                                       // FUN_1000691c
  Wire.setSDA(6); Wire.setSCL(7);
  oled = new Adafruit_SSD1306(128, 64, &Wire, -1);    // taille supposee [?]
  if (!oled->begin(SSD1306_SWITCHCAPVCC, 0x3C, true, true)) { Serial.println("SSD1306 allocation failed"); for (;;) {} }
  /* ecran de version "1.35" : FUN_10006848 */
}
void loop1() {                                        // FUN_1000360c
  if (rp2040.fifo.available() >= 2) {
    uint32_t cmd = rp2040.fifo.pop(), data = rp2040.fifo.pop();
    if (uiEnabled) uiCommand(cmd, data);
  }
}

// ======================= Coeur 0 : setup() / loop() [OK] =======================
void uiTask() { updatePots(potBank); handleSerial(); handleButtons(); }   // FUN_100042fc (+ commande 5 si BPM change)

void setup() {                                        // FUN_10004620
  pinMode(13, OUTPUT); pinMode(11, OUTPUT); pinMode(12, OUTPUT);
  b1.begin(14); b2.begin(15); b3.begin(19); b4.begin(18); b5.begin(23);
  pinMode(28, INPUT);
  const uint8_t outs[] = {2, 3, 9, 16, 17, 21, 20, 25, 8};
  for (uint8_t p : outs) pinMode(p, OUTPUT);
  pinMode(4, INPUT_PULLDOWN);                         // horloge externe
  /* TODO : init de la puce FM a 24858 Hz (FUN_100066bc) ; PWMAudio : tampons 4 x 32, rappel audio, begin() */
  regenRand(); regenNotes(); randomSeed(1); regenPattern(); saveBanks(); regenZigzag();
  /* valeurs par defaut de la banque 1 (pots 0..2), puis sendCmd(5, bpm) */
  sendCmd(5, bpm);
}

void loop() {                                         // FUN_100045c0
  static uint16_t slow = 0, mid = 0;
  if (slow + 1 < 0x4000) slow++; else { slow = 0; uiTask(); }
  if (mid + 1 < 0x200)   mid++;  else { mid = 0; lfoTask(); }
  audioFill();
  gateTask();
  if (modeFlag == 0) clockInternal(); else { uiTask(); clockExternal(); }
}
