/*
 * ทดสอบ HC-05 กับ Pro Mini อย่างเดียว (ไม่ต้องต่อ Geiger/OLED)
 * ส่ง "test N" ทุก 1 วินาที ทั้ง Bluetooth และ Serial Monitor
 *   มือถือได้ test 0,1,2...      -> ฮาร์ดแวร์ใช้ได้ กลับไปใช้ geiger_promini
 *   Serial ได้ มือถือไม่ได้       -> เช็กสาย TX/RX, วงจรแบ่งแรงดัน, ไฟ HC-05, แอป
 *   Serial เป็นตัวมั่ว             -> Tools > Processor เลือกผิดรุ่น
 */
#include <SoftwareSerial.h>

SoftwareSerial bt(3, 4); // RX=D3, TX=D4 (ตามแผ่น PCB)

void setup() {
  Serial.begin(9600);
  bt.begin(9600);
  Serial.print(F("BT TEST: F_CPU="));
  Serial.print(F_CPU / 1000000UL);
  Serial.println(F("MHz"));
}

void loop() {
  static unsigned long n = 0;
  bt.print(F("test "));
  bt.println(n);
  Serial.print(F("test "));
  Serial.println(n);
  n++;
  delay(1000);
}
