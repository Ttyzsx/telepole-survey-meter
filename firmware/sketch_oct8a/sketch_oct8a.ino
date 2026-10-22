/*
 * Geiger Counter - Arduino Uno + LND712 + OLED SSD1306 + HC-05
 *
 * การต่อขา
 *   D2  <- Signal จากวงจรหัววัด Geiger
 *   D3  <- ปุ่ม SELECT (ขาอีกด้านของปุ่มต่อ GND)
 *   D4  <- ปุ่ม UP     (ขาอีกด้านของปุ่มต่อ GND)
 *   D5  <- ปุ่ม DOWN   (ขาอีกด้านของปุ่มต่อ GND)
 *   D6  -> Buzzer
 *   D7  <- TX ของ HC-05
 *   D8  -> RX ของ HC-05 (ควรผ่านวงจรแบ่งแรงดัน 5V เป็นประมาณ 3.3V)
 *   A4  <-> SDA ของ OLED
 *   A5  <-> SCL ของ OLED
 *
 * ไลบรารีที่ใช้: Adafruit GFX และ Adafruit SSD1306
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <SoftwareSerial.h>

#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64
#define OLED_ADDR     0x3C

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

const byte GEIGER_PIN = 2;
const byte BUTTON_SEL = 8;
const byte BUTTON_UP  = 9;
const byte BUTTON_DN  = 5;
const byte BUZZER_PIN = 6;
const byte BT_RX      = 3;  // Arduino RX รับจาก HC-05 TX
const byte BT_TX      = 4;  // Arduino TX ส่งไป HC-05 RX

SoftwareSerial bluetooth(BT_RX, BT_TX); // RX, TX

const unsigned long SAMPLE_TIME_MS = 10000UL;
const float CPM_MULTIPLIER = 60000.0 / SAMPLE_TIME_MS;

const float DEFAULT_CONV_FACTOR = 0.00833;
const float DEFAULT_BACKGROUND = 20.0;
const float DEFAULT_ALERT_THRESHOLD = 1.0;

volatile unsigned long pulseCount = 0;
unsigned long lastSampleTime = 0;

float cpm = 0.0;
float doseRate = 0.0;
float convFactor = DEFAULT_CONV_FACTOR;
float background = DEFAULT_BACKGROUND;
float alertThreshold = DEFAULT_ALERT_THRESHOLD;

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

// ทำงานทุกครั้งที่ได้รับพัลส์จากหัววัด
void countPulse() {
  pulseCount++;
}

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

void updateDisplay() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);

  display.setCursor(0, 0);
  display.print(F("CPM: "));
  display.println(cpm, 0);

  display.print(F("Dose: "));
  display.print(doseRate, 3);
  display.println(F(" uSv/h"));

  display.print(F("Alert: "));
  display.print(alertThreshold, 2);
  display.println(F(" uSv/h"));

  display.print(F("BG: "));
  display.print(background, 0);
  display.print(F("  CF: "));
  display.println(convFactor, 5);

  display.drawLine(0, 42, 127, 42, SSD1306_WHITE);
  display.setCursor(0, 47);

  switch (menuMode) {
    case 0:
      display.println(F("SELECT: settings"));
      break;
    case 1:
      display.print(F("> Conv: "));
      display.println(convFactor, 5);
      display.println(F("  UP/DOWN adjust"));
      break;
    case 2:
      display.print(F("> BG: "));
      display.println(background, 0);
      display.println(F("  UP/DOWN adjust"));
      break;
    case 3:
      display.print(F("> Alert: "));
      display.println(alertThreshold, 2);
      display.println(F("  UP/DOWN adjust"));
      break;
  }

  display.display();
}

// ส่งรูปแบบ cpm=123;uSv/h=1.23 ทุกครั้งที่คำนวณค่ารอบใหม่
// ใช้ print(float) โดยตรง จึงไม่มีปัญหา %f ของ snprintf บน Arduino Uno
void sendBluetoothData() {
  bluetooth.print(F("cpm="));
  bluetooth.print(cpm, 0);
  bluetooth.print(F(";uSv/h="));
  bluetooth.println(doseRate, 3);

  // ส่งไป Serial Monitor ด้วยเพื่อใช้ตรวจสอบ
  Serial.print(F("cpm="));
  Serial.print(cpm, 0);
  Serial.print(F(";uSv/h="));
  Serial.println(doseRate, 3);
}

void handleButtons() {
  bool screenNeedsUpdate = false;

  if (wasPressed(selectButton)) {
    menuMode = (menuMode + 1) % 4;
    screenNeedsUpdate = true;
  }

  if (wasPressed(upButton)) {
    if (menuMode == 1) {
      convFactor += 0.00010;
      screenNeedsUpdate = true;
    } else if (menuMode == 2) {
      background += 1.0;
      screenNeedsUpdate = true;
    } else if (menuMode == 3) {
      alertThreshold += 0.1;
      screenNeedsUpdate = true;
    }
  }

  if (wasPressed(downButton)) {
    if (menuMode == 1) {
      convFactor -= 0.00010;
      if (convFactor < 0.00010) convFactor = 0.00010;
      screenNeedsUpdate = true;
    } else if (menuMode == 2) {
      background -= 1.0;
      if (background < 0.0) background = 0.0;
      screenNeedsUpdate = true;
    } else if (menuMode == 3) {
      alertThreshold -= 0.1;
      if (alertThreshold < 0.1) alertThreshold = 0.1;
      screenNeedsUpdate = true;
    }
  }

  // ทำให้เห็นผลจากการกดทันที ไม่ต้องรอรอบวัด 10 วินาที
  if (screenNeedsUpdate) {
    updateDisplay();
  }
}

void takeMeasurement() {
  unsigned long counts;

  // สำเนาค่าที่ ISR ใช้อย่างปลอดภัย แล้วเริ่มนับรอบใหม่
  noInterrupts();
  counts = pulseCount;
  pulseCount = 0;
  interrupts();

  cpm = counts * CPM_MULTIPLIER;

  float adjustedCPM = cpm - background;
  if (adjustedCPM < 0.0) adjustedCPM = 0.0;
  doseRate = adjustedCPM * convFactor;

  updateDisplay();
  sendBluetoothData();
}

void handleAlert() {
  if (doseRate >= alertThreshold) {
    if ((millis() - lastAlertTime) >= ALERT_REPEAT_MS) {
      tone(BUZZER_PIN, ALERT_FREQUENCY, ALERT_BEEP_MS);
      lastAlertTime = millis();
    }
  }
}

void setup() {
  Serial.begin(9600);
  bluetooth.begin(9600); // ค่าเริ่มต้นทั่วไปของ HC-05 ใน data mode

  pinMode(GEIGER_PIN, INPUT);
  pinMode(BUTTON_SEL, INPUT_PULLUP);
  pinMode(BUTTON_UP, INPUT_PULLUP);
  pinMode(BUTTON_DN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);

  // อ่านสถานะเริ่มต้นจริง ป้องกันการมองว่าเป็นการกดตอนเปิดเครื่อง
  selectButton.lastReading = selectButton.stableState = digitalRead(BUTTON_SEL);
  upButton.lastReading = upButton.stableState = digitalRead(BUTTON_UP);
  downButton.lastReading = downButton.stableState = digitalRead(BUTTON_DN);

  Wire.begin();
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println(F("OLED SSD1306 not found at 0x3C"));
    while (true) {
      tone(BUZZER_PIN, 500, 100);
      delay(1000);
    }
  }

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(F("Geiger Counter"));
  display.println(F("OLED + Bluetooth OK"));
  display.println(F("Starting..."));
  display.display();

  attachInterrupt(digitalPinToInterrupt(GEIGER_PIN), countPulse, RISING);

  delay(1200);
  lastSampleTime = millis();
  lastAlertTime = millis() - ALERT_REPEAT_MS;
  updateDisplay();
}

void loop() {
  handleButtons();
  handleAlert();

  unsigned long now = millis();
  if ((now - lastSampleTime) >= SAMPLE_TIME_MS) {
    sendBluetoothData();
    // บวกช่วงเวลาคงที่เพื่อลดการคลาดเคลื่อนของรอบวัด
    lastSampleTime += SAMPLE_TIME_MS;
    takeMeasurement();

  }
}
