#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ================== CONFIGS ==================
#define LCD_ADDR          0x27
#define PRIORIDADE_AUTO   1       // 1: AUTO > MANUAL; 0: MANUAL > AUTO
#define RELAY_ACTIVE_HIGH 0       // 1: HIGH liga relé; 0: LOW liga relé

const unsigned long ON_TIME_S  = 600;   // 10 min
const unsigned long OFF_TIME_S = 900;   // 15 min

const uint8_t PIN_RELAY     = 8;
const uint8_t PIN_SW_MANUAL = 2;
const uint8_t PIN_SW_AUTO   = 3;

const unsigned long UI_REFRESH_MS = 250;
const unsigned long IDLE_FLIP_MS  = 2000;
const unsigned long DEBOUNCE_MS   = 100;

const char CREDIT_LINE[] = "Por: Arthur S.";

// ================== ESTADO ==================
enum Mode { MODE_IDLE, MODE_MANUAL, MODE_AUTO };
LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);

bool pumpOn = false;
bool autoPhaseIsOn = true;
unsigned long phaseStartMs = 0;
unsigned long manualStartMs = 0;
Mode currentMode = MODE_IDLE;
Mode prevMode = MODE_IDLE;
unsigned long lastUiMs = 0;
unsigned long lastIdleFlip = 0;
bool idleAlt = false;

// cache LCD
char lineCache0[17] = {0};
char lineCache1[17] = {0};

// ================== FUNÇÕES ==================
static inline unsigned long S_TO_MS(unsigned long s){ return s * 1000UL; }

void setRelay(bool on){
  pumpOn = on;
#if RELAY_ACTIVE_HIGH
  digitalWrite(PIN_RELAY, on ? HIGH : LOW);
#else
  digitalWrite(PIN_RELAY, on ? LOW : HIGH);
#endif
}

// Função simples de leitura com debounce (pressão = LOW)
bool readButton(uint8_t pin) {
  static unsigned long lastChange[4] = {0};
  static bool lastStableState[4] = {HIGH};
  bool current = digitalRead(pin);
  uint8_t idx = (pin == PIN_SW_MANUAL) ? 0 : 1;

  if (current != lastStableState[idx]) {
    if (millis() - lastChange[idx] > DEBOUNCE_MS) {
      lastStableState[idx] = current;
      lastChange[idx] = millis();
    }
  }
  return (lastStableState[idx] == LOW); // LOW = pressionado
}

unsigned long phaseTotalMs(){ return autoPhaseIsOn ? S_TO_MS(ON_TIME_S) : S_TO_MS(OFF_TIME_S); }
unsigned long phaseElapsedMs(){ return millis() - phaseStartMs; }
unsigned long manualElapsedMs(){ return millis() - manualStartMs; }

void startAutoCycle(bool startOn){
  autoPhaseIsOn = startOn;
  phaseStartMs = millis();
  setRelay(autoPhaseIsOn);
}

void advanceAutoPhaseIfNeeded(){
  if (phaseElapsedMs() >= phaseTotalMs()){
    autoPhaseIsOn = !autoPhaseIsOn;
    phaseStartMs = millis();
    setRelay(autoPhaseIsOn);
  }
}

void fmtMinSec(unsigned long ms, char *buf, size_t sz){
  unsigned long totalSec = ms / 1000;
  unsigned long m = totalSec / 60;
  unsigned long s = totalSec % 60;
  snprintf(buf, sz, "%02lu:%02lu", m, s);
}

void printLineIfChanged(uint8_t row, const char *src, char *cache){
  char out[17];
  size_t n = strlen(src);
  if (n > 16) n = 16;
  memcpy(out, src, n);
  for (size_t i = n; i < 16; ++i) out[i] = ' ';
  out[16] = '\0';

  if (strncmp(out, cache, 16) != 0){
    lcd.setCursor(0, row);
    lcd.print(out);
    memcpy(cache, out, 17);
  }
}

Mode computeMode(bool swAuto, bool swManual){
#if PRIORIDADE_AUTO
  if (swAuto) return MODE_AUTO;
  if (swManual) return MODE_MANUAL;
#else
  if (swManual) return MODE_MANUAL;
  if (swAuto) return MODE_AUTO;
#endif
  return MODE_IDLE;
}

void drawUi(){
  if (millis() - lastUiMs < UI_REFRESH_MS) return;
  lastUiMs = millis();

  char buf[32];

  if (currentMode == MODE_IDLE){
    if (millis() - lastIdleFlip >= IDLE_FLIP_MS){
      lastIdleFlip = millis();
      idleAlt = !idleAlt;
    }
    const char *top = idleAlt ? "Timer Ciclico" : "Bomba desligada";
    printLineIfChanged(0, top, lineCache0);
    printLineIfChanged(1, CREDIT_LINE, lineCache1);
    return;
  }

  const char *l1 = pumpOn ? "Bomba lig." : "Bomba desl.";
  printLineIfChanged(0, l1, lineCache0);

  if (currentMode == MODE_MANUAL){
    char t[8];
    fmtMinSec(manualElapsedMs(), t, sizeof(t));
    snprintf(buf, sizeof(buf), "Manual %s", t);
    printLineIfChanged(1, buf, lineCache1);
  } else if (currentMode == MODE_AUTO){
    char d[8], tot[8];
    fmtMinSec(phaseElapsedMs(), d, sizeof(d));
    fmtMinSec(phaseTotalMs(), tot, sizeof(tot));
    snprintf(buf, sizeof(buf), "Auto %s/%s", d, tot);
    printLineIfChanged(1, buf, lineCache1);
  }
}

// ================== SETUP / LOOP ==================
void setup(){
  pinMode(PIN_RELAY, OUTPUT);
  setRelay(false);
  pinMode(PIN_SW_MANUAL, INPUT_PULLUP);
  pinMode(PIN_SW_AUTO, INPUT_PULLUP);

  Wire.begin();
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Criadouro de");
  lcd.setCursor(0, 1);
  lcd.print("camarao V1.0");
  delay(2000);
  lcd.clear();
}

void loop(){
  bool a = readButton(PIN_SW_AUTO);
  bool m = readButton(PIN_SW_MANUAL);

  currentMode = computeMode(a, m);

  if (currentMode != prevMode){
    if (currentMode == MODE_MANUAL){
      manualStartMs = millis();
      setRelay(true);
    } else if (currentMode == MODE_AUTO){
      startAutoCycle(true);
    } else {
      setRelay(false);
    }
    prevMode = currentMode;
  }

  if (currentMode == MODE_AUTO) advanceAutoPhaseIfNeeded();
  else if (currentMode == MODE_MANUAL) setRelay(true);
  else setRelay(false);

  drawUi();
}
