const int ledPin = 13;
volatile bool timerFlag = false;   // flag บอกว่า interrupt เกิดขึ้นแล้ว
unsigned long blinkCount = 0;      // นับจำนวนครั้งที่ LED toggle

void setup()
{
  pinMode(ledPin, OUTPUT);
  Serial.begin(9600);        // เปิด Serial เพื่อดูผลลัพธ์

  // initialize timer1
  noInterrupts();           // disable all interrupts

  TCCR1A = 0;
  TCCR1B = 0;

  TCNT1  = 0;
  OCR1A = 31250;            // compare match register 16MHz/1024/2sec

  TCCR1B |= (1 << WGM12);   // CTC mode
  TCCR1B |= (1 << CS12) ;   // 1024 prescaler (CS12=1, CS10=1)
  TCCR1B |= (1 << CS10) ;
  TIMSK1 |= (1 << OCIE1A);  // enable timer compare interrupt

  interrupts();             // enable all interrupts
}

ISR(TIMER1_COMPA_vect)                  // timer compare interrupt service routine
{
  digitalWrite(ledPin, digitalRead(ledPin) ^ 1);   // toggle LED pin
  timerFlag = true;                                 // แจ้ง loop() ว่า toggle แล้ว
}

void loop()
{
  if (timerFlag) {              // เช็คว่ามี interrupt เกิดขึ้นหรือยัง
    timerFlag = false;          // เคลียร์ flag ทันที
    blinkCount++;

    Serial.print("CTC รอบที่: ");
    Serial.println(blinkCount);
  }

  // ตรงนี้ใส่โค้ดอื่นของ loop() ได้ตามต้องการ ไม่ต้องรอ interrupt
}