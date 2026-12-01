// ============================================================================
//  4차시. 기압으로 높이 재기 — BMP280 센서
//
//  배울 것
//    - 높이 올라갈수록 공기 압력(기압)이 낮아진다 (약 8~9m 마다 1hPa)
//    - 처음 켰을 때 기압을 "기준(0m)"으로 저장하고, 지금과 비교해 높이 계산
//    - 캔위성이 고도를 재는 원리!
//
//  라이브러리: "Adafruit BMP280 Library" 설치
//  연결: AHT20+BMP280 모듈 → 쉴드 IIC 단자
// ============================================================================
#include <Adafruit_BMP280.h>

Adafruit_BMP280 bmp;
float groundPressure;      // 출발 지점(0m)의 기압

void setup() {
  Serial.begin(115200);
  delay(500);

  // 모듈에 따라 주소가 0x77 또는 0x76
  if (!bmp.begin(0x77) && !bmp.begin(0x76)) {
    Serial.println("BMP280 센서를 찾을 수 없어요. 연결을 확인하세요.");
    while (true) { }
  }
  bmp.setSampling(Adafruit_BMP280::MODE_NORMAL, Adafruit_BMP280::SAMPLING_X2,
                  Adafruit_BMP280::SAMPLING_X16, Adafruit_BMP280::FILTER_X16,
                  Adafruit_BMP280::STANDBY_MS_63);

  // 기준 기압: 20번 재서 평균 내기 (한 번만 재면 오차가 커요)
  delay(500);
  float sum = 0;
  for (int i = 0; i < 20; i++) {
    sum = sum + bmp.readPressure() / 100.0;   // Pa → hPa
    delay(50);
  }
  groundPressure = sum / 20;

  Serial.print("기준 기압(0m): ");
  Serial.print(groundPressure);
  Serial.println(" hPa");
}

void loop() {
  float pressure = bmp.readPressure() / 100.0;    // 지금 기압 (hPa)

  // 기압 → 높이 공식 (국제 표준 대기)
  float altitude = 44330.0 * (1.0 - pow(pressure / groundPressure, 0.1903));

  Serial.print("고도(m):");
  Serial.print(altitude);
  Serial.print(" 기압차(hPa):");
  Serial.println(groundPressure - pressure);

  // 👉 도전 1: 보드를 들고 계단을 한 층 올라가 보세요. 몇 m 로 나오나요? (한 층 ≈ 3m)
  // 👉 도전 2: 지금까지의 최고 고도를 기억하는 변수 maxAltitude 를 만들어 출력해 보세요.
  // 👉 도전 3: 고도가 2m 넘게 올라가면 "상승 중!" 을 출력해 보세요.

  delay(200);
}
