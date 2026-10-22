/*
 * หา baud ที่ HC-05 ใช้จริง
 * ส่ง "BAUD=xxxx" ไปที่ HC-05 วนทีละความเร็ว ความเร็วละ 3 บรรทัด
 * บรรทัดที่มือถืออ่านออกเป็นตัวหนังสือชัด ๆ คือ baud ที่ถูกต้อง
 * ความเร็วที่ไม่ตรงจะขึ้นเป็นตัวมั่วหรือไม่ขึ้นเลย ซึ่งเป็นเรื่องปกติ
 * ต่อสายเหมือนโค้ด Geiger: D3 <- HC-05 TX, D4 -> HC-05 RX
 */
#include <SoftwareSerial.h>

SoftwareSerial bt(3, 4); // RX=D3, TX=D4 (ตามแผ่น PCB)

const long BAUDS[] = {9600, 38400, 19200, 57600, 4800, 115200};
const byte BAUD_COUNT = sizeof(BAUDS) / sizeof(BAUDS[0]);
const byte LINES_PER_BAUD = 3;
const unsigned long LINE_GAP_MS = 700UL;

void setup() {
  Serial.begin(9600);
  Serial.println(F("BT BAUD SCAN"));
}

void loop() {
  for (byte i = 0; i < BAUD_COUNT; i++) {
    bt.begin(BAUDS[i]);
    bt.stopListening();
    for (byte n = 0; n < LINES_PER_BAUD; n++) {
      bt.print(F("BAUD="));
      bt.println(BAUDS[i]);
      Serial.print(F("sent BAUD="));
      Serial.println(BAUDS[i]);
      delay(LINE_GAP_MS);
    }
    bt.end();
  }
}
