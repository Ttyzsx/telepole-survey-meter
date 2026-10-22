/*
 * ทดสอบเส้นทางบลูทูธอย่างเดียว — ไม่มีจอ ไม่มีหัววัด ไม่มีปุ่ม
 *
 * ใช้แยกปัญหา: ถ้าสเก็ตช์นี้ขึ้นเลขในแอป terminal แปลว่า HC-05 กับสายถูกหมด
 * ปัญหาของสเก็ตช์ตัวเต็มจึงอยู่ที่ส่วนอื่น (จอ OLED เริ่มไม่สำเร็จแล้วโค้ดค้าง)
 *
 * การต่อขา (เหมือนสเก็ตช์ตัวเต็ม)
 *   D4  <- TXD ของ HC-05
 *   D3  -> RXD ของ HC-05
 *   D13    LED บนบอร์ด กะพริบทุกครั้งที่ส่ง
 */

#include <SoftwareSerial.h>

const byte BT_RX = 4;  // Arduino RX รับจาก HC-05 TX
const byte BT_TX = 3;  // Arduino TX ส่งไป HC-05 RX
const unsigned long SEND_EVERY_MS = 1000UL;

SoftwareSerial bluetooth(BT_RX, BT_TX);

unsigned long counter = 0;
unsigned long lastSendTime = 0;

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  Serial.begin(9600);
  bluetooth.begin(9600);
}

void loop() {
  if ((millis() - lastSendTime) < SEND_EVERY_MS) return;
  lastSendTime += SEND_EVERY_MS;
  counter++;

  bluetooth.print(F("test="));
  bluetooth.println(counter);
  Serial.print(F("test="));
  Serial.println(counter);

  digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
}
