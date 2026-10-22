/*
 * Geiger Counter - Arduino Pro Mini + LND712 + OLED SSD1306 + HC-05
 *
 * การต่อขา
 *   D2  <- Signal จากวงจรหัววัด Geiger
 *   ผังนี้ตามแผ่น PCB ที่ออกแบบเอง ไม่ใช่ผังในคู่มือ (คู่มือใช้ BT D7/D8 ปุ่ม D3-D5)
 *   D3  <- TX ของ HC-05 (Arduino RX)
 *   D4  -> RX ของ HC-05 (Arduino TX)  ยืนยันด้วย bt_pin_scan แล้ว 2026-10-23
 *   D5  <- ปุ่ม DOWN   (ขาอีกด้านของปุ่มต่อ GND)
 *   D6  -> Buzzer
 *   D8  <- ปุ่ม SELECT (ขาอีกด้านของปุ่มต่อ GND)
 *   D9  <- ปุ่ม UP     (ขาอีกด้านของปุ่มต่อ GND)
 *   GND <-> GND ของ HC-05 (ต้องใช้กราวด์ร่วมกัน)
 *   A4  <-> SDA ของ OLED
 *   A5  <-> SCL ของ OLED
 *
 * ข้อควรระวังสำหรับ Pro Mini
 *   - Tools > Processor ต้องตรงกับบอร์ดจริง (3.3V 8MHz หรือ 5V 16MHz)
 *     ถ้าเลือกผิด baud จะเพี้ยนครึ่งหนึ่ง มือถือจะไม่ได้ข้อมูล
 *     ดูได้จากบรรทัดแรกใน Serial Monitor ที่บอก F_CPU
 *   - Pro Mini 3.3V: ต่อ D9 เข้า RX ของ HC-05 ตรง ๆ ห้ามใช้วงจรแบ่งแรงดัน
 *   - Pro Mini 5V: ต้องใช้วงจรแบ่งแรงดันที่ D9 ให้เหลือประมาณ 3.3V
 *   - VCC ของ HC-05 ควรต่อจาก RAW หรือไฟ 5V (โมดูลต้องการ 3.6-6V)
 *   - HC-05 ใช้กับ iPhone ไม่ได้ (iOS ไม่รองรับ Bluetooth SPP)
 *
 * ไลบรารีที่ใช้: SSD1306Ascii (โดย Bill Greiman)
 *   ใช้แทน Adafruit SSD1306 เพราะไม่ต้องจอง RAM 1 KB สำหรับภาพทั้งจอ
 *   จึงรันได้ทั้ง Pro Mini ATmega168 (RAM 1 KB) และ ATmega328 (RAM 2 KB)
 *
 * Bluetooth: UART 9600 baud, 8N1 (ต้องตรงกับ data mode ของ HC-05)
 * ส่งข้อความ cpm=123;uSv/h=0.858 ตามด้วย CR/LF ทุก 5 วินาที
 * ค่า cpm เป็นค่าเฉลี่ย 60 วินาทีล่าสุด เพื่อให้ตัวเลขนิ่ง
 * เมื่อไม่พบพัลส์จะส่ง cpm=0;uSv/h=0
 * ต้องกด Connect ในแอป Bluetooth Serial/SPP ด้วย (จับคู่อย่างเดียวไม่พอ)
 * ค่าที่ตั้งในเมนูจะบันทึกลง EEPROM เมื่อกด SELECT กลับหน้าหลัก
 * หาก OLED เริ่มต้นไม่ได้ จะยังนับพัลส์และส่งข้อมูลต่อทาง Bluetooth/Serial
 */

#include <Wire.h>
#include <EEPROM.h>
#include <SSD1306Ascii.h>
#include <SSD1306AsciiWire.h>
#include <SoftwareSerial.h>

#define OLED_ADDR 0x3C

SSD1306AsciiWire display;
bool oledReady = false;

const byte GEIGER_PIN = 2;
const byte BUTTON_SEL = 8;
const byte BUTTON_UP  = 9;
const byte BUTTON_DN  = 5;
const byte BUZZER_PIN = 6;
const byte BT_RX      = 3;  // Arduino D3 (RX) รับจาก HC-05 TX
const byte BT_TX      = 4;  // Arduino D4 (TX) ส่งไป HC-05 RX

SoftwareSerial bluetooth(BT_RX, BT_TX); // RX, TX

const unsigned long BT_BAUD = 9600UL;

// วัดและส่งทุก 5 วินาที แล้วเฉลี่ยจาก 12 รอบล่าสุด = 60 วินาที
const unsigned long SAMPLE_TIME_MS = 5000UL;
const byte WINDOW_SLOTS = 12;

uint16_t slotCounts[WINDOW_SLOTS];
uint16_t slotMs[WINDOW_SLOTS];
byte slotIndex = 0;
byte slotsFilled = 0;

volatile unsigned long pulseCount = 0;
unsigned long lastSampleTime = 0;

float cpm = 0.0;
float doseRate = 0.0;

// เก็บค่าตั้งเป็นจำนวนเต็ม เพื่อไม่ให้ค่าเพี้ยนสะสมจากการบวกลบ float
//   convUnits   : หน่วย 0.00001 uSv/h ต่อ CPM  (833 = 0.00833)
//   background  : CPM
//   alertTenths : หน่วย 0.1 uSv/h              (10 = 1.0)
struct Settings {
  uint16_t magic;
  uint16_t convUnits;
  uint16_t background;
  uint16_t alertTenths;
};

const uint16_t SETTINGS_MAGIC = 0x6E01;
const int SETTINGS_ADDR = 0;
const Settings DEFAULT_SETTINGS = {SETTINGS_MAGIC, 833, 20, 10};

const uint16_t CONV_STEP = 10;
const uint16_t CONV_MIN = 10;
const uint16_t CONV_MAX = 9990;
const uint16_t BG_MAX = 999;
const uint16_t ALERT_MIN = 1;
const uint16_t ALERT_MAX = 999;

Settings settings = DEFAULT_SETTINGS;

// 0 = หน้าหลัก, 1 = Conversion factor, 2 = Background, 3 = Alert
byte menuMode = 0;

// Debounce แยกอิสระแต่ละปุ่ม
struct ButtonState {
  byte pin;
  bool lastReading;
  bool stableState;
  unsigned long changedAt;
};

ButtonState selectButton = {BUTTON_SEL, HIGH, HIGH, 0};
ButtonState upButton     = {BUTTON_UP,  HIGH, HIGH, 0};
ButtonState downButton   = {BUTTON_DN,  HIGH, HIGH, 0};

const unsigned long DEBOUNCE_MS = 35UL;

const unsigned int ALERT_FREQUENCY = 2000;
const unsigned long ALERT_BEEP_MS = 500UL;
const unsigned long ALERT_REPEAT_MS = 1500UL;
unsigned long lastAlertTime = 0;

// ฟังก์ชันแรกของไฟล์ต้องอยู่หลัง struct ทั้งหมด
// เพราะ Arduino IDE จะแทรก prototype อัตโนมัติไว้ตรงก่อนฟังก์ชันแรก
float convFactor()     { return settings.convUnits / 100000.0; }
float alertThreshold() { return settings.alertTenths / 10.0; }

// ทำงานทุกครั้งที่ได้รับพัลส์จากหัววัด
void countPulse() {
  pulseCount++;
}

// ---------- EEPROM ----------

bool settingsValid(const Settings &s) {
  return s.magic == SETTINGS_MAGIC &&
         s.convUnits >= CONV_MIN && s.convUnits <= CONV_MAX &&
         s.background <= BG_MAX &&
         s.alertTenths >= ALERT_MIN && s.alertTenths <= ALERT_MAX;
}

void loadSettings() {
  Settings stored;
  EEPROM.get(SETTINGS_ADDR, stored);
  // EEPROM ใหม่หรือข้อมูลเสียจะใช้ค่าเริ่มต้นแทน
  settings = settingsValid(stored) ? stored : DEFAULT_SETTINGS;
}

void saveSettings() {
  // EEPROM.put เขียนเฉพาะ byte ที่เปลี่ยน จึงไม่สึกหรอโดยไม่จำเป็น
  EEPROM.put(SETTINGS_ADDR, settings);
}

// ---------- ปุ่ม ----------

// คืนค่า true เพียงครั้งเดียวเมื่อเริ่มกดปุ่ม
bool wasPressed(ButtonState &button) {
  bool reading = digitalRead(button.pin);

  if (reading != button.lastReading) {
    button.lastReading = reading;
    button.changedAt = millis();
  }

  if ((millis() - button.changedAt) >= DEBOUNCE_MS &&
      reading != button.stableState) {
    button.stableState = reading;
    if (button.stableState == LOW) {
      return true;
    }
  }

  return false;
}

uint16_t stepUp(uint16_t value, uint16_t step, uint16_t maxValue) {
  return (value + step > maxValue) ? maxValue : value + step;
}

uint16_t stepDown(uint16_t value, uint16_t step, uint16_t minValue) {
  return (value < minValue + step) ? minValue : value - step;
}

void adjustSetting(bool up) {
  switch (menuMode) {
    case 1:
      settings.convUnits = up ? stepUp(settings.convUnits, CONV_STEP, CONV_MAX)
                              : stepDown(settings.convUnits, CONV_STEP, CONV_MIN);
      break;
    case 2:
      settings.background = up ? stepUp(settings.background, 1, BG_MAX)
                               : stepDown(settings.background, 1, 0);
      break;
    case 3:
      settings.alertTenths = up ? stepUp(settings.alertTenths, 1, ALERT_MAX)
                                : stepDown(settings.alertTenths, 1, ALERT_MIN);
      break;
  }
}

// ---------- การคำนวณ ----------

// คำนวณ CPM และ dose จากหน้าต่างเฉลี่ย ใช้ได้ทั้งหลังวัดและหลังปรับค่าตั้ง
void computeRates() {
  unsigned long totalCounts = 0;
  unsigned long totalMs = 0;
  for (byte i = 0; i < slotsFilled; i++) {
    totalCounts += slotCounts[i];
    totalMs += slotMs[i];
  }

  cpm = (totalMs > 0) ? totalCounts * (60000.0 / totalMs) : 0.0;

  float adjustedCPM = cpm - settings.background;
  if (adjustedCPM < 0.0) adjustedCPM = 0.0;
  doseRate = adjustedCPM * convFactor();
}

void takeMeasurement() {
  unsigned long counts;
  unsigned long sampleEndTime;

  // สำเนาค่าที่ ISR ใช้อย่างปลอดภัย แล้วเริ่มนับรอบใหม่
  noInterrupts();
  sampleEndTime = millis();
  counts = pulseCount;
  pulseCount = 0;
  interrupts();

  // ใช้เวลาที่ผ่านไปจริง เพื่อไม่ให้เวลาวาดจอทำให้ค่า CPM คลาดเคลื่อน
  unsigned long elapsed = sampleEndTime - lastSampleTime;
  lastSampleTime = sampleEndTime;

  slotCounts[slotIndex] = (counts > 0xFFFF) ? 0xFFFF : counts;
  slotMs[slotIndex] = (elapsed > 0xFFFF) ? 0xFFFF : elapsed;
  slotIndex = (slotIndex + 1) % WINDOW_SLOTS;
  if (slotsFilled < WINDOW_SLOTS) slotsFilled++;

  computeRates();
}

// ---------- จอ ----------

void updateDisplay() {
  if (!oledReady) return;

  // จอแบ่งเป็น 8 แถว แถวละ 8 พิกเซล เขียนทับทีละแถวแล้วลบส่วนท้าย
  // ไม่ต้องล้างทั้งจอ จึงไม่กะพริบ
  display.setCursor(0, 0);
  display.print(F("CPM: "));
  display.print(cpm, 0);
  display.print(F("  avg "));
  display.print(slotsFilled * (SAMPLE_TIME_MS / 1000));
  display.print(F("s"));
  display.clearToEOL();

  display.setCursor(0, 1);
  display.print(F("Dose: "));
  display.print(doseRate, 3);
  display.print(F(" uSv/h"));
  display.clearToEOL();

  display.setCursor(0, 2);
  display.print(F("Alert: "));
  display.print(alertThreshold(), 1);
  display.print(F(" uSv/h"));
  display.clearToEOL();

  display.setCursor(0, 3);
  display.print(F("BG: "));
  display.print(settings.background);
  display.print(F("  CF: "));
  display.print(convFactor(), 5);
  display.clearToEOL();

  display.setCursor(0, 5);
  display.print(F("---------------------"));

  display.setCursor(0, 6);
  switch (menuMode) {
    case 0:
      display.print(F("SELECT: settings"));
      break;
    case 1:
      display.print(F("> Conv: "));
      display.print(convFactor(), 5);
      break;
    case 2:
      display.print(F("> BG: "));
      display.print(settings.background);
      break;
    case 3:
      display.print(F("> Alert: "));
      display.print(alertThreshold(), 1);
      break;
  }
  display.clearToEOL();

  display.setCursor(0, 7);
  if (menuMode == 3) {
    display.print(F("  SELECT = save"));
  } else if (menuMode != 0) {
    display.print(F("  UP/DOWN adjust"));
  }
  display.clearToEOL();

  // หยุดใช้งานจอที่มีปัญหาบัส เพื่อให้ loop ยังส่งข้อมูล Bluetooth ได้
  if (Wire.getWireTimeoutFlag()) {
    Wire.clearWireTimeoutFlag();
    oledReady = false;
    Serial.println(F("OLED I2C timeout; measurement and BT continue"));
  }
}

// ---------- ส่งข้อมูล ----------

// ใช้รูปแบบเดียวกันทั้ง Bluetooth และ Serial Monitor
void printMeasurement(Print &output) {
  output.print(F("cpm="));
  output.print(cpm, 0);
  output.print(F(";uSv/h="));
  if (doseRate == 0.0) {
    output.println(0);
  } else {
    output.println(doseRate, 3);
  }
}

// บอกความเร็ว CPU ที่คอมไพล์ไว้ ใช้เช็กว่าเลือก Processor ถูกรุ่น
void printBanner(Print &output) {
  output.print(F("GEIGER RUN: ProMini "));
  output.print(F_CPU / 1000000UL);
  output.print(F("MHz; RX=D3; TX=D4; BT="));
  output.print(BT_BAUD);
  output.println(F("; send=5s; avg=60s"));
}

void sendData() {
  printMeasurement(bluetooth);
  printMeasurement(Serial);
}

void handleButtons() {
  bool screenNeedsUpdate = false;

  if (wasPressed(selectButton)) {
    menuMode = (menuMode + 1) % 4;
    if (menuMode == 0) saveSettings();
    screenNeedsUpdate = true;
  }

  if (menuMode != 0) {
    if (wasPressed(upButton)) {
      adjustSetting(true);
      screenNeedsUpdate = true;
    }
    if (wasPressed(downButton)) {
      adjustSetting(false);
      screenNeedsUpdate = true;
    }
  } else {
    // อ่านปุ่มไว้ให้สถานะ debounce เป็นปัจจุบัน แม้ไม่ได้ใช้ในหน้าหลัก
    wasPressed(upButton);
    wasPressed(downButton);
  }

  // ทำให้เห็นผลจากการกดทันที ไม่ต้องรอรอบวัด
  if (screenNeedsUpdate) {
    computeRates();
    updateDisplay();
  }
}

void handleAlert() {
  if (doseRate >= alertThreshold()) {
    if ((millis() - lastAlertTime) >= ALERT_REPEAT_MS) {
      tone(BUZZER_PIN, ALERT_FREQUENCY, ALERT_BEEP_MS);
      lastAlertTime = millis();
    }
  }
}

void setupOled() {
  Wire.begin();
  // Arduino AVR Boards รุ่นปัจจุบันมี Wire timeout ป้องกันบัส I2C ค้าง
  Wire.setWireTimeout(25000UL, true);
  Wire.beginTransmission(OLED_ADDR);
  // เช็กก่อนว่ามีจอตอบที่ address นี้ เพราะ SSD1306Ascii ไม่บอกผลของ begin
  if (Wire.endTransmission() == 0) {
    display.begin(&Adafruit128x64, OLED_ADDR);
    display.setFont(Adafruit5x7);
    display.clear();
    oledReady = true;
  }
  if (Wire.getWireTimeoutFlag()) {
    Wire.clearWireTimeoutFlag();
    oledReady = false;
  }
  if (!oledReady) {
    Serial.println(F("OLED unavailable; measurement and BT continue"));
  }
}

void setup() {
  Serial.begin(9600);
  bluetooth.begin(BT_BAUD);
  // งานนี้ส่งข้อมูลออกเท่านั้น ปิดการรับเพื่อลด interrupt จากขา RX
  bluetooth.stopListening();

  printBanner(Serial);
  printBanner(bluetooth);

  loadSettings();

  pinMode(GEIGER_PIN, INPUT);
  pinMode(BUTTON_SEL, INPUT_PULLUP);
  pinMode(BUTTON_UP, INPUT_PULLUP);
  pinMode(BUTTON_DN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);

  // อ่านสถานะเริ่มต้นจริง ป้องกันการมองว่าเป็นการกดตอนเปิดเครื่อง
  selectButton.lastReading = selectButton.stableState = digitalRead(BUTTON_SEL);
  upButton.lastReading = upButton.stableState = digitalRead(BUTTON_UP);
  downButton.lastReading = downButton.stableState = digitalRead(BUTTON_DN);

  setupOled();

  attachInterrupt(digitalPinToInterrupt(GEIGER_PIN), countPulse, RISING);

  lastSampleTime = millis();
  lastAlertTime = millis() - ALERT_REPEAT_MS;
  updateDisplay();
}

void loop() {
  handleButtons();
  handleAlert();

  if ((millis() - lastSampleTime) >= SAMPLE_TIME_MS) {
    takeMeasurement();
    // ส่งก่อนวาดจอ และไม่ขึ้นกับจำนวนพัลส์หรือการทำงานของปุ่ม
    sendData();
    updateDisplay();
  }
}
