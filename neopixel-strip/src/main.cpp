#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <IRremote.hpp>
#include <Preferences.h>

// --- PINS & STRIP CONFIG ---
#define IR_RECEIVE_PIN 4
#define LED_PIN        2
#define LED_COUNT      298
#define TOTAL_MODES    14  // 1-9 = Animations, 10-14 = Solid Colors

// --- YOUR IR REMOTE BUTTON CODES ---
#define BTN_0     0x19
#define BTN_1     0x45
#define BTN_2     0x46
#define BTN_3     0x47
#define BTN_4     0x44
#define BTN_5     0x40
#define BTN_6     0x43
#define BTN_7     0x07
#define BTN_8     0x15
#define BTN_9     0x09
#define BTN_STAR  0x16
#define BTN_HASH  0x0D
#define BTN_UP    0x18
#define BTN_DOWN  0x52
#define BTN_LEFT  0x08
#define BTN_RIGHT 0x5A
#define BTN_OK    0x1C

Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
Preferences prefs;

// --- STATE VARIABLES ---
int currentMode = 1;
int lastActiveMode = 1;
int brightness = 50;
int animSpeed = 30;
unsigned long lastUpdate = 0;

// Debounced save tracker
bool settingsDirty = false;
unsigned long lastSettingChange = 0;
const unsigned long SAVE_DELAY_MS = 2000;

// Animation trackers
uint16_t rainbowHue = 0;
int chaseIndex = 0;
int breathVal = 0;
int breathDir = 5;
int theaterOffset = 0;
int scannerPos = 0;
int scannerDir = 1;
int wipePos = 0;
int wipeColorIdx = 0;

// --- FLASH STORAGE HELPERS ---
void loadSettings() {
  prefs.begin("led-cfg", false); // Open/create namespace
  currentMode    = prefs.getInt("mode", 1);
  lastActiveMode = prefs.getInt("lastMode", 1);
  brightness     = prefs.getInt("bright", 50);
  animSpeed      = prefs.getInt("speed", 30);
  prefs.end();

  // Safety clamps in case of bad values
  currentMode    = constrain(currentMode, 0, TOTAL_MODES);
  lastActiveMode = constrain(lastActiveMode, 1, TOTAL_MODES);
  brightness     = constrain(brightness, 10, 255);
  animSpeed      = constrain(animSpeed, 5, 150);
}

void markSettingsChanged() {
  settingsDirty = true;
  lastSettingChange = millis();
}

void saveSettingsIfNeeded() {
  if (settingsDirty && (millis() - lastSettingChange >= SAVE_DELAY_MS)) {
    prefs.begin("led-cfg", false);
    prefs.putInt("mode", currentMode);
    prefs.putInt("lastMode", lastActiveMode);
    prefs.putInt("bright", brightness);
    prefs.putInt("speed", animSpeed);
    prefs.end();

    settingsDirty = false;
    Serial.println("Settings saved to flash.");
  }
}

// --- HELPER: Gently fade all pixels ---
void fadeAll(uint8_t amount) {
  for (int i = 0; i < strip.numPixels(); i++) {
    uint32_t c = strip.getPixelColor(i);
    uint8_t r = (c >> 16) & 0xFF;
    uint8_t g = (c >> 8) & 0xFF;
    uint8_t b = c & 0xFF;
    r = (r > amount) ? r - amount : 0;
    g = (g > amount) ? g - amount : 0;
    b = (b > amount) ? b - amount : 0;
    strip.setPixelColor(i, r, g, b);
  }
}

// --- APPLY MODE (Handles Off & Solid Colors 10-14 immediately) ---
void applyMode(int mode, bool shouldSave = true) {
  currentMode = mode;
  if (mode != 0) lastActiveMode = mode;
  if (shouldSave) markSettingsChanged();

  strip.clear();
  switch (mode) {
    case 0:  strip.show(); break;
    case 10: strip.fill(strip.Color(255, 0, 0));     strip.show(); break; // Solid Red
    case 11: strip.fill(strip.Color(0, 255, 0));     strip.show(); break; // Solid Green
    case 12: strip.fill(strip.Color(0, 0, 255));     strip.show(); break; // Solid Blue
    case 13: strip.fill(strip.Color(255, 180, 100)); strip.show(); break; // Solid Warm White
    case 14: strip.fill(strip.Color(180, 0, 255));   strip.show(); break; // Solid Purple
    default: break; // Modes 1-9 run continuously in loop()
  }
}

// --- ANIMATIONS (1-9, ALL NON-BLOCKING) ---

// 1: Rainbow Wave
void runRainbow() {
  if (millis() - lastUpdate < (unsigned long)animSpeed) return;
  lastUpdate = millis();

  for (int i = 0; i < strip.numPixels(); i++) {
    int pixelHue = rainbowHue + (i * 65536L / strip.numPixels());
    strip.setPixelColor(i, strip.gamma32(strip.ColorHSV(pixelHue)));
  }
  strip.show();
  rainbowHue += 256;
}

// 2: Cyan Chase
void runChase() {
  if (millis() - lastUpdate < (unsigned long)animSpeed) return;
  lastUpdate = millis();

  strip.clear();
  for (int i = 0; i < 12; i++) {
    int pos = (chaseIndex + i) % strip.numPixels();
    strip.setPixelColor(pos, strip.Color(0, 255, 255));
  }
  strip.show();
  chaseIndex = (chaseIndex + 1) % strip.numPixels();
}

// 3: White Sparkle
void runSparkle() {
  if (millis() - lastUpdate < (unsigned long)(animSpeed + 20)) return;
  lastUpdate = millis();

  strip.clear();
  for (int i = 0; i < 20; i++) {
    strip.setPixelColor(random(strip.numPixels()), strip.Color(255, 255, 255));
  }
  strip.show();
}

// 4: Breathing Glow
void runBreathing() {
  if (millis() - lastUpdate < (unsigned long)animSpeed) return;
  lastUpdate = millis();

  breathVal += breathDir;
  if (breathVal >= 255) { breathVal = 255; breathDir = -5; }
  if (breathVal <= 10)  { breathVal = 10;  breathDir = 5;  }

  strip.fill(strip.Color(0, breathVal / 2, breathVal));
  strip.show();
}

// 5: Fire Flicker
void runFire() {
  if (millis() - lastUpdate < (unsigned long)(animSpeed + 15)) return;
  lastUpdate = millis();

  for (int i = 0; i < strip.numPixels(); i++) {
    int flicker = random(0, 110);
    int r = max(0, 255 - flicker);
    int g = max(0, 90 - flicker);
    int b = max(0, 15 - (flicker / 2));
    strip.setPixelColor(i, r, g, b);
  }
  strip.show();
}

// 6: Theater Chase
void runTheaterChase() {
  if (millis() - lastUpdate < (unsigned long)(animSpeed + 40)) return;
  lastUpdate = millis();

  strip.clear();
  for (int i = theaterOffset; i < strip.numPixels(); i += 3) {
    strip.setPixelColor(i, strip.Color(255, 160, 0));
  }
  strip.show();
  theaterOffset = (theaterOffset + 1) % 3;
}

// 7: Scanner (Knight Rider)
void runScanner() {
  if (millis() - lastUpdate < (unsigned long)animSpeed) return;
  lastUpdate = millis();

  fadeAll(35);
  for (int i = 0; i < 5; i++) {
    int p = scannerPos + i;
    if (p >= 0 && p < strip.numPixels()) {
      strip.setPixelColor(p, strip.Color(255, 0, 0));
    }
  }
  strip.show();

  scannerPos += scannerDir * 2;
  if (scannerPos >= strip.numPixels() - 5) scannerDir = -1;
  if (scannerPos <= 0)                     scannerDir = 1;
}

// 8: Color Wipe Cycle
void runColorWipe() {
  if (millis() - lastUpdate < (unsigned long)animSpeed) return;
  lastUpdate = millis();

  uint32_t colors[4] = {
    strip.Color(255, 0, 0),
    strip.Color(0, 255, 0),
    strip.Color(0, 0, 255),
    strip.Color(180, 0, 255)
  };

  for (int i = 0; i < 3; i++) {
    if (wipePos < strip.numPixels()) {
      strip.setPixelColor(wipePos, colors[wipeColorIdx]);
      wipePos++;
    }
  }
  strip.show();

  if (wipePos >= strip.numPixels()) {
    wipePos = 0;
    wipeColorIdx = (wipeColorIdx + 1) % 4;
  }
}

// 9: Confetti Pops
void runConfetti() {
  if (millis() - lastUpdate < (unsigned long)animSpeed) return;
  lastUpdate = millis();

  fadeAll(15);
  for (int i = 0; i < 4; i++) {
    int pos = random(strip.numPixels());
    uint16_t hue = random(65536);
    strip.setPixelColor(pos, strip.gamma32(strip.ColorHSV(hue)));
  }
  strip.show();
}

void setup() {
  Serial.begin(115200);

  loadSettings(); // Restore saved mode, brightness, and speed

  strip.begin();
  strip.setBrightness(brightness);
  applyMode(currentMode, false); // Apply restored mode without re-saving

  IrReceiver.begin(IR_RECEIVE_PIN);
}

void loop() {
  // 1. Check IR Remote
  if (IrReceiver.decode()) {
    if (!(IrReceiver.decodedIRData.flags & IRDATA_FLAGS_IS_REPEAT)) {
      uint16_t cmd = IrReceiver.decodedIRData.command;

      switch (cmd) {
        case BTN_0: applyMode(0); break;
        case BTN_1: applyMode(1); break;
        case BTN_2: applyMode(2); break;
        case BTN_3: applyMode(3); break;
        case BTN_4: applyMode(4); break;
        case BTN_5: applyMode(5); break;
        case BTN_6: applyMode(6); break;
        case BTN_7: applyMode(7); break;
        case BTN_8: applyMode(8); break;
        case BTN_9: applyMode(9); break;

        case BTN_OK:
          applyMode(currentMode == 0 ? lastActiveMode : 0);
          break;

        case BTN_RIGHT:
          applyMode(currentMode >= TOTAL_MODES ? 1 : currentMode + 1);
          break;

        case BTN_LEFT:
          applyMode(currentMode <= 1 ? TOTAL_MODES : currentMode - 1);
          break;

        case BTN_UP:
          brightness = min(255, brightness + 25);
          strip.setBrightness(brightness);
          if (currentMode >= 10) applyMode(currentMode, false);
          markSettingsChanged();
          break;

        case BTN_DOWN:
          brightness = max(10, brightness - 25);
          strip.setBrightness(brightness);
          if (currentMode >= 10) applyMode(currentMode, false);
          markSettingsChanged();
          break;

        case BTN_HASH: // Faster
          animSpeed = max(5, animSpeed - 10);
          markSettingsChanged();
          break;

        case BTN_STAR: // Slower
          animSpeed = min(150, animSpeed + 10);
          markSettingsChanged();
          break;
      }
    }
    IrReceiver.resume();
  }

  // 2. Save to flash 2 seconds after the last change
  saveSettingsIfNeeded();

  // 3. Run Active Animation (Modes 1-9)
  switch (currentMode) {
    case 1: runRainbow();      break;
    case 2: runChase();        break;
    case 3: runSparkle();      break;
    case 4: runBreathing();    break;
    case 5: runFire();         break;
    case 6: runTheaterChase(); break;
    case 7: runScanner();      break;
    case 8: runColorWipe();    break;
    case 9: runConfetti();     break;
  }
}