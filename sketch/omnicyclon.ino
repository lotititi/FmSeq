// Reconstruction PROVISOIRE du firmware OMNICYCLON / PERCUSEQ (RP2040, Arduino-Pico).
// Legende : [OK]  = deduit directement du binaire (valeur lue)
//           [?]   = hypothese a verifier
//           [TODO]= fonction pas encore decompilee
// Les noms sont deduits des textes affiches, pas du code d'origine.

// ---------- Boutons : GPIO + anti-rebond 25 ms [OK] ----------
struct Btn {
  uint8_t pin; uint32_t debounceMs = 25;
  bool pressed = false, changed = false; uint32_t since = 0, lastRaw = 0; bool raw = false;
  void begin(uint8_t p) { pin = p; pinMode(p, INPUT_PULLUP); }          // [?] pull-up
  void update() {
    changed = false;
    bool r = !digitalRead(pin);                                         // [?] actif a 0
    if (r != raw) { raw = r; lastRaw = millis(); }
    if (raw != pressed && millis() - lastRaw >= debounceMs) { pressed = raw; changed = true; since = millis(); }
  }
  bool released() { return changed && !pressed; }
};
Btn b1, b2, b3, b4, b5;     // GPIO 14, 15, 19, 18, 23 [OK] ; b5 = "shift"

// ---------- Etat [adresses RAM d'origine en commentaire] ----------
uint32_t idx = 0;           // 0x20000e3c, 0..6
uint8_t  mapSet = 0;        // 0x20000ec8, 0..3
uint8_t  potBank = 0;       // 0x200072aa, 0/1 -> aussi sur GPIO 20 [?]
uint8_t  seedByte;          // 0x200072ab [?]
uint8_t  longTable[7];      // 0x20000ec0 : nombre de pas par index [?]
uint32_t stepPos[32];       // 0x20004390 [?]

// ---------- Envoi de commandes a l'AUTRE coeur (FUN_100032de) [OK pour le principe] ----------
// L'objet en 0x20001980 contient une file d'attente par coeur ; le code ecrit dans la file du
// coeur oppose (registre SIO CPUID ^ 1) et reessaie tant que la file est pleine.
// Chaque commande = deux valeurs envoyees a la suite : (numero de commande, donnee).
// Commandes vues : 0 (potentiometre change, voir notifyPot), 4 (pas de sequence), 5 (valeur banque 1 / pot 0, BPM ?),
// 6 (index), 7, 9 (0..2), 10 (mapSet)
void sendRaw(uint32_t v) { rp2040.fifo.push(v); }   // FUN_100032de = rp2040.fifo.push [OK] (files de 8 mots)
void sendCmd(uint8_t cmd, uint32_t value) { sendRaw(cmd); sendRaw(value); }

// ---------- Potentiometres : FUN_10003c10 + FUN_100037e8 [OK pour la logique] ----------
// 8 potentiometres lus un par un (probable multiplexeur analogique : le RP2040 n'a que 4 entrees ADC),
// sur 2 "banques" (potBank 0/1) = 16 parametres. ADC 12 bits (0..4095).
struct Range { int lo, hi; };
const Range POT_RANGE[2][8] = {            // table lue a 0x100199fc [OK]
  { {0,63},{152,190},{5,64},{32,0},{128,160},{0,255},{0,63},{0,63} },        // banque 0
  { {80,160},{40,5000},{0,100},{0,31},{-15,15},{-15,15},{-15,15},{-15,15} }  // banque 1 (pot 0 = BPM ?)
};
int      potRaw[2][8], potPrev[2][8], potValue[2][8], potSaved[2][8];
uint8_t  activeBank = 0;
volatile int16_t sharedPotValue;           // 0x20006c82 : lu par l'autre coeur

int readPotRaw(int ch)            { return 0; /* TODO FUN_10003bb0 : selection du canal + analogRead */ }
int filterPot(int raw, int old)   { return raw; /* TODO FUN_10003bf4 : lissage / hysteresis */ }

// FUN_100037e8 : commande 0 = "un potentiometre a change"
void notifyPot(uint8_t index, int16_t value) {
  sendRaw(0); sendRaw(index);              // l'original ecrit la valeur APRES l'envoi
  sharedPotValue = value;
}

void updatePots(uint8_t requestedBank) {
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
  } else {                                 // changement de banque : "reprise de valeur"
    for (int i = 0; i < 8; i++) potSaved[activeBank][i] = potRaw[activeBank][i];
    activeBank = requestedBank;
    for (int i = 0; i < 8; i++) {          // la valeur memorisee reste tant qu'on ne touche pas au pot
      potRaw[activeBank][i] = potPrev[activeBank][i] = readPotRaw(i);
    }
  }
}

// ---------- Console serie USB : FUN_10004174 [OK pour la table des commandes] ----------
// Table decodee a la main depuis le binaire (switch non recupere par Ghidra).
int isMobiusMode, isLFOMode, isLoadBFilter, isForcingRythMode, isFilterinRegisters;
int addressProcessor, audioOutVolume, complexity;     // tailles exactes a verifier
void loadBank(uint8_t n) {                     // FUN_10003dc4 [OK]
  randomSeed(1000 + n);                         // "banque" n = graine aleatoire 1000+n (FUN_10003234)
  Serial.print("loading: "); Serial.println(1000 + n);
}
void saveBanks()         { /* TODO FUN_10003d50 : "init save" ... "end save" */ }

void handleSerial() {
  if (!Serial.available()) return;
  char c = Serial.read();
  switch (c) {
    case '1': case '2': case '3': case '4':             // LOAD 0..3
      Serial.print("LOAD "); Serial.println(c - '1'); loadBank(c - '1'); break;
    case 'a': Serial.print("isMobiusMode: ");        /* + valeur [?] */ break;
    case 'b': /* TODO FUN_100035dc */                 break;
    case 'c': Serial.print("addressProcessor: ");    Serial.println(addressProcessor, DEC); break;
    case 'f': Serial.print("isFilterinRegisters: "); /* + valeur, puis LOAD 0 [?] */ break;
    case 'h': Serial.print("isLFOMode: ");           /* + valeur [?] */ break;
    case 'm': Serial.print("isLoadBFilter: ");       /* + valeur [?] */ break;
    case 'n': Serial.print("isForcingRythMode: ");   /* + valeur [?] */ break;
    case 's': saveBanks();                            break;
    case 'v': Serial.print("complexity: ");          /* + valeur [?] */ break;
    case 'x': Serial.print("audioOutVolume: ");      /* + valeur [?] */ break;
    case 'z': /* modifie audioOutVolume (probablement l'inverse de 'x') [?] */ break;
    default: break;                                   // autres lettres ignorees
  }
}

// ---------- Libelles de l'interface (FUN_10003320, objet 0x20003a08) [OK] ----------
const char* SCALES[10] = { "CHRM","MIN","MAJ","PMIN","BLMI","PHRY","DORI","HRMI","MEMI","PMAJ" }; // gammes
const char* PARAMS[]   = { "OFAD","MAPA","MAPB","MAPC","MUTA","FADE","DENS","SET","BPM","LFOS",
  "LFOA","LMAT","ATTK","DECA","SUST","RELS","BPM ","OFFC","MIXM","MIXF","SCAL","BANK","NOTE",
  "MIXB","XMAP","YMAP","DENS","KAOS","STER","LFOS","LFOD","LFOM" };

// ---------- FUN_10003df0 : generation des positions [?] ----------
void generateSteps(uint16_t size) {
  randomSeed(seedByte + size);                    // FUN_10003234 [?]
  uint32_t off = 0;
  for (int i = 0; i < longTable[idx]; i++) {
    stepPos[i] = off + random(32);                // FUN_1000320c(0x20) [?]
    off += size * 8;
  }
}

// ---------- FUN_10003900 : boutons [OK pour la logique] ----------
void handleButtons() {
  b1.update(); b2.update(); b3.update(); b4.update(); b5.update();
  if (!b5.pressed) {
    if (b4.released()) { idx = (idx == 0) ? 6 : idx - 1; sendCmd(6, longTable[idx]); }
    if (b3.released()) { Serial.println("PERCUSEQ"); /* TODO FUN_10003684 */ }
    return;
  }
  if (b1.released()) { potBank = !potBank; digitalWrite(20, potBank); }
  if (b2.released()) { mapSet = (mapSet + 1) % 4; sendCmd(10, mapSet); }
  if (b4.released()) { idx = (idx + 1) % 7;       sendCmd(6, longTable[idx]); }
  /* b3 : appui long > 400 ms = bascule d'un drapeau ; appui court : valeur 0..2, sendCmd(9, v) */
}

// ---------- Coeur 1 : setup1() / loop1() [OK : le main() du core detecte leur presence] ----------
// FUN_1000a804 = main() Arduino-Pico : appelle Serial.begin(115200), cree les 2 files rp2040.fifo,
// lance le coeur 1 (pile de 8 Ko), puis setup() = FUN_10004620 et loop() = FUN_100045c0.
// Le coeur 1 ne fait QUE l'interface d'affichage : il depile des paires (commande, donnee) et les
// aiguille (FUN_10006b6c, switch 0..10) vers des routines d'affichage. Il ne produit pas le son.
volatile uint8_t uiEnabled = 0;   // 0x20000e28 : tant qu'il vaut 0, les commandes sont lues puis ignorees [?]
uint8_t uiPotIndex;               // octet a l'offset 0xc de l'objet d'interface 0x20003a08

void uiCommand(uint32_t cmd, uint32_t data) {      // FUN_10006b6c(ui, cmd, data)
  switch (cmd) {
    case 0:  uiPotIndex = data;            break;  // potentiometre en cours de reglage
    case 1:  /* TODO FUN_100069d4(ui)  : ecran "1 2 3 4 5 6 7 8 9" */ break;
    case 4:  /* TODO FUN_10006988(ui, (uint8_t)data) : position du pas [?] */ break;
    case 5:  /* TODO FUN_100067b0(ui, (uint16_t)data) : valeur banque 1 / pot 0 */ break;
    case 6:  /* TODO FUN_100067fc(ui, (uint16_t)data) : index -> "long" */ break;
    case 9:  /* TODO FUN_10006758(ui, (uint16_t)data) : texte "M:" */ break;
    case 10: /* TODO FUN_10006700(ui, (int16_t)data)  : texte "S:" (mapSet) */ break;
    default: break;                                // 2, 3, 7, 8 : ignorees par cette table
  }
}

void setup1() { /* FUN_100035fc -> FUN_1000691c : init ecran SSD1306 ("SSD1306 allocation failed", "S:", "M:", "1.35") */ }
void loop1() {                                      // FUN_1000360c [OK]
  if (rp2040.fifo.available() >= 2) {               // niveau de la file lu sous verrou
    uint32_t cmd  = rp2040.fifo.pop();              // FUN_10003302 = rp2040.fifo.pop() [probable]
    uint32_t data = rp2040.fifo.pop();
    if (uiEnabled) uiCommand(cmd, data);
  }
}

void uiTask() {          // FUN_100042fc : appelee toutes les 16384 boucles
  updatePots(potBank);   // FUN_10003c10 ; valeurs mappees stockees a partir de 0x2000434c
  /* TODO : envoi de la commande 5 si potValue[1][0] a change, copie de 7 valeurs, */
  handleSerial();        // FUN_10004174
  handleButtons();       // FUN_10003900
}

void setup() {           // FUN_10004620 [OK]
  // Serial.begin(115200) est deja fait par le main() du core [OK]
  // Modes Arduino : 0 INPUT, 1 OUTPUT, 2 INPUT_PULLUP, 3 INPUT_PULLDOWN
  pinMode(13, OUTPUT); pinMode(11, OUTPUT); pinMode(12, OUTPUT);
  b1.begin(14); b2.begin(15); b3.begin(19); b4.begin(18); b5.begin(23);   // INPUT_PULLUP confirme
  pinMode(28, INPUT);                       // entree analogique : sortie du multiplexeur de potentiometres [?]
  const uint8_t outs[] = {2, 3, 9, 16, 17, 21, 20, 25, 8};                 // GPIO 20/21 : voyants [?]
  for (uint8_t p : outs) pinMode(p, OUTPUT);
  pinMode(4, INPUT_PULLDOWN);               // role inconnu
  /* TODO : FUN_100066bc(moteur 0x20002868, frequence d'echantillonnage *0x20000ed4) : init du moteur sonore */
  /* TODO : objet 0x200045f4 [probable PWMAudio stereo, pin 0] : setBuffers(4, 32), onTransmit(FUN_100040fc), begin() */
  /* TODO : digitalWrite(12, ?), FUN_10003684, FUN_100036b0, randomSeed(1), FUN_100036d8,
            "copy" (FUN_10003d98), FUN_100035dc */
  /* valeurs par defaut de la banque 1 (pots 0..2) retro-converties en brut, puis sendCmd(5, valeur) [OK] */
}

// ---------- Audio : rappel FUN_100040fc [OK pour la structure] ----------
// 0x200045f4 = sortie audio stereo [probable PWMAudio]. A chaque boucle, tant que le tampon a de la place,
// on rend 4 trames stereo et on les ecrit : echantillon 13 bits -> << 3 = 16 bits.
struct Lfo { uint32_t phase, inc; };        // objet 0x20003ea8 : phase (+8) et increment (+0xc)
Lfo lfo = { 0, 5 };                         // valeurs initiales lues dans les initialiseurs de globales [OK] ; role LFO [?]
void synthRender(int32_t* frame, int n) { /* TODO FUN_1000664c(synth 0x20002868, frame, n) : produit gauche/droite */ }
void audioWrite(int16_t v) { /* TODO FUN_100091c6 : pwm.write(v, true) */ }
bool audioHasRoom()        { return false; /* TODO FUN_10009004 : pwm.availableForWrite() */ }
void audioFill() {
  while (audioHasRoom()) {
    for (int i = 0; i < 4; i++) {
      lfo.phase = (lfo.phase + lfo.inc) & 0xFFFF;     // accumulateur de phase 16 bits [OK]
      int32_t f[2]; synthRender(f, 1);
      audioWrite((int16_t)(f[0] << 3));               // gauche
      audioWrite((int16_t)(f[1] << 3));               // droite
    }
  }
}

// ---------- Horloge interne : FUN_10004518 [OK] ----------
uint32_t bpm = 120;                           // 0x20000ecc : banque 1 / pot 0 (80..160)
uint32_t lastTick; uint8_t tickCount;         // 0x20001c14 ; 0x20001cc0 (0..3)
void stepSequencer() { /* TODO FUN_100043b0 : un pas (appelle FUN_10003e90, 32 pas, random, envoie la cmd 4 au coeur 1) */ }
void clockInternal() {
  int32_t period = 60000 / bpm;                       // ms par temps : FUN_1000c750(0xEA60, bpm)
  if (lastTick + period / 16 < millis()) {            // un "tick" = 1/16 de temps
    lastTick = millis();
    if (tickCount == 3) { tickCount = 0; stepSequencer(); }   // un pas tous les 4 ticks = une double croche
    else tickCount++;
  }
}

// ---------- Impulsions de declenchement : FUN_10003b40 [OK] ----------
volatile bool gateOn; uint32_t gateCount;     // 0x20006f96 ; 0x20001cc4
void gateTask() {                              // appelee a chaque boucle
  if (!gateOn) return;
  if (gateCount + 1 < 0x400) gateCount++;     // impulsion de 1024 boucles
  else { gateOn = false; gateCount = 0; digitalWrite(8, LOW); digitalWrite(25, LOW); digitalWrite(16, LOW); }
}

uint8_t modeFlag;        // 0x200071a4 : choisit entre deux routines a chaque boucle [?]
void loop() {            // FUN_100045c0 [OK]
  static uint16_t slow = 0, mid = 0;        // compteurs en RAM : 0x20001ccc et 0x20001cc8
  if (slow + 1 < 0x4000) slow++; else { slow = 0; uiTask(); }   // potentiometres, serie, boutons : toutes les 16384 boucles
  if (mid + 1 < 0x200)   mid++;  else { mid = 0; /* TODO FUN_100036f4 */ }   // toutes les 512 boucles
  audioFill();           // FUN_100040fc : a chaque boucle
  gateTask();            // FUN_10003b40 : a chaque boucle
  if (modeFlag == 0) clockInternal();           // FUN_10004518
  else { uiTask(); /* TODO FUN_1000456c : autre source de declenchement des pas */ }   // FUN_100045b4
}
