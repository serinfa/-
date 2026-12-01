// ============================================================================
//  2차시. 센서 찾기 — I2C 통신과 주소
//
//  배울 것
//    - I2C: 선 2개(SDA, SCL)에 센서 여러 개를 함께 연결하는 통신 방법
//    - 센서마다 "주소"(집 주소 같은 번호)가 있어서 서로 구별된다
//    - 연결이 잘 됐는지 확인하는 방법
//
//  연결 (쉴드의 IIC 단자에 꽂기)
//    AHT20+BMP280 모듈, MPU6050, 카메라의 SDA/SCL/VCC/GND
//
//  예상 결과
//    0x30 = 카메라   0x38 = AHT20(온습도)   0x68 = MPU6050(자이로)   0x76/0x77 = BMP280(기압)
// ============================================================================
#include <Wire.h>

// 주소를 보고 어떤 센서인지 이름 알려 주기
const char* sensorName(int address) {
  if (address == 0x30) return "카메라 (OV2640)";
  if (address == 0x38) return "온습도 센서 (AHT20)";
  if (address == 0x68) return "자이로 센서 (MPU6050)";
  if (address == 0x76 || address == 0x77) return "기압 센서 (BMP280)";
  return "모르는 장치";
}

void setup() {
  Serial.begin(115200);
  Wire.begin();          // I2C 시작
  delay(500);            // 센서가 깨어날 시간
}

void loop() {
  Serial.println("---- I2C 센서 찾는 중 ----");
  int found = 0;

  // 주소 1번부터 126번까지 차례로 "누구 있어요?" 하고 불러 봅니다.
  for (int address = 1; address < 127; address++) {
    Wire.beginTransmission(address);
    int answer = Wire.endTransmission();   // 0 이면 대답이 있음!

    if (answer == 0) {
      found++;
      Serial.print("찾았다! 주소 0x");
      if (address < 16) Serial.print("0");
      Serial.print(address, HEX);
      Serial.print("  → ");
      Serial.println(sensorName(address));
    }
  }

  Serial.print("모두 ");
  Serial.print(found);
  Serial.println("개 발견\n");

  // 👉 도전: 센서 선을 하나 빼면 어떻게 되나요? 다시 꽂으면?
  delay(3000);
}
