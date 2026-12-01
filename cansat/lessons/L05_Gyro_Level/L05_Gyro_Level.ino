// ============================================================================
//  5차시. 기울기 재기 — MPU6050 자이로/가속도 센서  +  LED 수평계 만들기
//
//  배울 것
//    - 가속도 센서는 중력(1g)이 어느 방향으로 작용하는지 알려 준다
//    - 그걸로 보드가 얼마나 기울었는지(roll, pitch) 계산할 수 있다
//    - LED 매트릭스에 물방울(점)이 기울기 따라 움직이는 "수평계" 만들기
//
//  라이브러리: 필요 없음 (센서 레지스터를 직접 읽어요 — 호환 칩도 동작)
//  연결: MPU6050 → 쉴드 IIC 단자
// ============================================================================
#include <Wire.h>
#include "Arduino_LED_Matrix.h"

const int MPU = 0x68;      // MPU6050 의 I2C 주소
ArduinoLEDMatrix matrix;

// 센서에서 2바이트(높은 자리 → 낮은 자리 순서)를 읽어 하나의 숫자로 합치기
int16_t read16() {
  int16_t high = Wire.read();
  int16_t low  = Wire.read();
  return (high << 8) | low;
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  matrix.begin();
  delay(500);

  // MPU6050 깨우기 (처음엔 잠자는 상태)
  Wire.beginTransmission(MPU);
  Wire.write(0x6B);      // 전원 관리 레지스터
  Wire.write(0);         // 0 = 깨어나!
  Wire.endTransmission();
}

void loop() {
  // 가속도 X, Y, Z 읽기 (레지스터 0x3B 부터 6바이트)
  Wire.beginTransmission(MPU);
  Wire.write(0x3B);
  Wire.endTransmission(false);
  Wire.requestFrom(MPU, 6);
  int16_t rawX = read16();
  int16_t rawY = read16();
  int16_t rawZ = read16();

  // 숫자를 g 단위로 바꾸기 (기본 설정 ±2g 에서 16384 = 1g)
  float ax = rawX / 16384.0;
  float ay = rawY / 16384.0;
  float az = rawZ / 16384.0;

  // 기울기 각도 계산 (도 단위)
  float roll  = atan2(ay, az) * 180.0 / PI;
  float pitch = atan2(-ax, sqrt(ay * ay + az * az)) * 180.0 / PI;

  Serial.print("roll:");
  Serial.print(roll);
  Serial.print(" pitch:");
  Serial.println(pitch);

  // ---- LED 수평계: 기울어진 쪽으로 점이 굴러가요 ----
  // 각도 -45 ~ +45 도를 LED 칸 번호로 바꾸기 (map 함수)
  int x = map((int)constrain(roll,  -45, 45), -45, 45, 0, 10);
  int y = map((int)constrain(pitch, -45, 45), -45, 45, 0, 6);

  uint8_t frame[8][12] = {0};
  frame[y][x] = 1;     frame[y][x + 1] = 1;        // 2x2 크기의 점
  frame[y + 1][x] = 1; frame[y + 1][x + 1] = 1;
  matrix.renderBitmap(frame, 8, 12);

  // 👉 도전 1: 점이 반대로 움직이면 x 나 y 계산을 거꾸로 바꿔 보세요.  (힌트: 10 - x)
  // 👉 도전 2: 보드가 거의 수평(roll, pitch 모두 ±5도 이내)이면 LED 전체를 켜 보세요.
  // 👉 도전 3: 가속도 크기 sqrt(ax²+ay²+az²) 를 출력하고, 보드를 살짝 던졌다 받을 때
  //            값이 어떻게 변하는지 시리얼 플로터로 관찰해 보세요. (자유낙하하면 0g 에 가까워져요!)

  delay(50);
}
