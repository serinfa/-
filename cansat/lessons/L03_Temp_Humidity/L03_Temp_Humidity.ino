// ============================================================================
//  3차시. 온도와 습도 재기 — AHT20 센서
//
//  배울 것
//    - 라이브러리: 다른 사람이 만들어 둔 코드를 가져다 쓰기
//      (라이브러리 매니저에서 "Adafruit AHTX0" 설치)
//    - 변수(float)에 소수점 값 저장하기
//    - 시리얼 플로터로 그래프 그리기  (도구 → 시리얼 플로터)
//
//  연결: AHT20+BMP280 모듈 → 쉴드 IIC 단자
// ============================================================================
#include <Adafruit_AHTX0.h>

Adafruit_AHTX0 aht;

void setup() {
  Serial.begin(115200);
  delay(500);

  if (aht.begin()) {
    Serial.println("AHT20 센서 준비 완료!");
  } else {
    Serial.println("AHT20 센서를 찾을 수 없어요. 연결을 확인하세요.");
    while (true) { }    // 여기서 멈춤
  }
}

void loop() {
  sensors_event_t humidity, temp;
  aht.getEvent(&humidity, &temp);         // 센서에서 값 읽어 오기

  float temperature = temp.temperature;               // 온도 (°C)
  float humid = humidity.relative_humidity;           // 습도 (%)

  // 시리얼 플로터에서 그래프로 보이도록  "이름:값" 형식으로 출력
  Serial.print("온도:");
  Serial.print(temperature);
  Serial.print(" 습도:");
  Serial.println(humid);

  // 👉 도전 1: 센서를 손으로 감싸거나 입김을 불어 보세요. 그래프가 어떻게 변하나요?
  // 👉 도전 2: 온도가 30도보다 높으면 "너무 더워요!" 를 출력해 보세요.
  // 👉 도전 3: 화씨 온도도 출력해 보세요.  화씨 = 섭씨 × 1.8 + 32

  delay(500);
}
