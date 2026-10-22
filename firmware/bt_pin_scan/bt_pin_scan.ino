/*
 * หาว่า HC-05 ต่ออยู่กับขาไหนของ Arduino (ใช้เมื่อไม่แน่ใจว่าแผ่น PCB เดินลายไปขาไหน)
 *
 * ขั้น 1 (30 วินาที, ปลอดภัย: ทุกขาเป็น input อย่างเดียว)
 *   เปิดแอป Serial Bluetooth Terminal เชื่อม HC-05 แล้วพิมพ์อะไรก็ได้ส่งไปหลาย ๆ ครั้ง
 *   ขาที่มีสัญญาณวิ่งเข้ามาคือขาที่ต่อกับ TXD ของ HC-05 (= BT_RX ในโค้ด)
 *   ผลขึ้นที่ Serial Monitor (USB) 9600
 *
 * ขั้น 2 (วนไปเรื่อย ๆ)
 *   ส่ง "TX=Dx BAUD=yyyy" ออกทีละขา ขาที่ข้อความขึ้นในแอปมือถือ
 *   คือขาที่ต่อกับ RXD ของ HC-05 (= BT_TX ในโค้ด) และ BAUD ที่ขึ้นคือความเร็วที่ถูกต้อง
 *
 * ระหว่างทดสอบห้ามกดปุ่มเมนู เพราะปุ่มต่อลง GND ขณะที่ขั้น 2 กำลังส่งสัญญาณออกขานั้น
 * ไม่แตะ D2 (สัญญาณ Geiger) และ D6 (buzzer) และไม่แตะ D0/D1 (USB)
 */
#include <SoftwareSerial.h>

const byte CANDIDATES[] = {3, 4, 5, 7, 8, 9, 10, 11, 12};
const byte CANDIDATE_COUNT = sizeof(CANDIDATES) / sizeof(CANDIDATES[0]);
const byte DUMMY_RX = A3;                 // SoftwareSerial ต้องมีขา RX แต่ขั้น 2 ไม่ได้ใช้
const unsigned long LISTEN_MS = 30000UL;
const unsigned long REPORT_EVERY_MS = 5000UL;
const unsigned int MIN_EDGES = 20;        // กันสัญญาณรบกวนนับเป็นข้อมูลจริง
const long BAUDS[] = {9600, 38400};
const byte BAUD_COUNT = sizeof(BAUDS) / sizeof(BAUDS[0]);
const byte LINES_PER_PIN = 2;
const unsigned long LINE_GAP_MS = 400UL;

int hc05TxPin = -1;

// ขั้น 1: นับขอบขาลงของทุกขา ขาที่ HC-05 ส่งข้อมูลเข้ามาจะมีขอบขาลงเยอะ
int findHc05TxPin() {
  byte last[CANDIDATE_COUNT];
  unsigned int edges[CANDIDATE_COUNT];

  for (byte i = 0; i < CANDIDATE_COUNT; i++) {
    // pull-up ภายในอ่อนมาก (~30k) ไม่ทำอันตรายขา TX ของ HC-05 และกันขาลอยมั่ว
    pinMode(CANDIDATES[i], INPUT_PULLUP);
    last[i] = digitalRead(CANDIDATES[i]);
    edges[i] = 0;
  }

  unsigned long start = millis();
  unsigned long lastReport = start;
  while (millis() - start < LISTEN_MS) {
    for (byte i = 0; i < CANDIDATE_COUNT; i++) {
      byte reading = digitalRead(CANDIDATES[i]);
      if (last[i] == HIGH && reading == LOW) edges[i]++;
      last[i] = reading;
      if (edges[i] >= MIN_EDGES) return CANDIDATES[i];
    }
    if (millis() - lastReport >= REPORT_EVERY_MS) {
      Serial.println(F("  ...waiting: type text in the phone app and send"));
      lastReport = millis();
    }
  }
  return -1;
}

// ขั้น 2: ส่งข้อความบอกเลขขาของตัวเองออกไปที่ขานั้น
void sendOnPin(byte pin, long baud) {
  SoftwareSerial port(DUMMY_RX, pin);
  port.begin(baud);
  port.stopListening();
  for (byte n = 0; n < LINES_PER_PIN; n++) {
    port.print(F("TX=D"));
    port.print(pin);
    port.print(F(" BAUD="));
    port.println(baud);
    delay(LINE_GAP_MS);
  }
  port.end();
  pinMode(pin, INPUT_PULLUP);   // เลิกจ่ายไฟออกขานี้ทันทีที่ส่งเสร็จ
}

void setup() {
  Serial.begin(9600);
  Serial.println(F("BT PIN SCAN"));
  Serial.print(F("F_CPU="));
  Serial.print(F_CPU / 1000000UL);
  Serial.println(F("MHz"));
  Serial.println(F("STEP 1 (30s): connect HC-05 in Serial Bluetooth Terminal, type text, send"));

  hc05TxPin = findHc05TxPin();
  if (hc05TxPin >= 0) {
    Serial.print(F(">>> HC-05 TXD is wired to D"));
    Serial.print(hc05TxPin);
    Serial.println(F("  (use this as BT_RX)"));
  } else {
    Serial.println(F(">>> no data seen from HC-05 (not connected, or app did not send)"));
  }

  Serial.println(F("STEP 2: watch the phone app. The line that shows up = BT_TX pin + baud"));
}

void loop() {
  for (byte b = 0; b < BAUD_COUNT; b++) {
    for (byte i = 0; i < CANDIDATE_COUNT; i++) {
      byte pin = CANDIDATES[i];
      if (pin == hc05TxPin) continue;   // ห้ามจ่ายไฟออกขาที่ HC-05 กำลังส่งเข้ามา
      Serial.print(F("sending on D"));
      Serial.print(pin);
      Serial.print(F(" @ "));
      Serial.println(BAUDS[b]);
      sendOnPin(pin, BAUDS[b]);
    }
  }
}
