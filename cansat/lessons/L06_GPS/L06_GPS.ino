// ============================================================================
//  6차시. 내 위치 찾기 — NEO-7M GPS
//
//  배울 것
//    - GPS 는 하늘의 위성 신호로 위도/경도를 계산한다
//    - GPS 모듈은 "NMEA" 라는 글자 문장을 계속 보내 준다 ($GPGGA, ...)
//    - TinyGPSPlus 라이브러리로 그 문장에서 위도/경도/위성 수를 꺼낸다
//
//  라이브러리: "TinyGPSPlus" (Mikal Hart) 설치
//  연결: GPS TX → 보드 D0(RX),  GPS VCC → 5V,  GND → GND
//  주의: 실내에서는 위성을 거의 못 잡아요. 창가나 야외에서 1~5분 기다리세요!
// ============================================================================
#include <TinyGPSPlus.h>

TinyGPSPlus gps;
bool showRaw = true;      // 👉 true: GPS 원래 문장 보기 / false: 정리된 값만 보기

void setup() {
  Serial.begin(115200);
  Serial1.begin(9600);    // GPS 는 Serial1(D0, D1) 으로 9600 속도
  Serial.println("GPS 시작! 위성을 찾는 중...");
}

unsigned long lastPrint = 0;

void loop() {
  // GPS 가 보낸 글자를 한 글자씩 읽어서 라이브러리에 넘겨 주기
  while (Serial1.available()) {
    char c = Serial1.read();
    if (showRaw) Serial.write(c);     // 원래 문장 그대로 보기
    gps.encode(c);
  }

  // 1초마다 정리해서 출력
  if (millis() - lastPrint > 1000) {
    lastPrint = millis();
    Serial.println();
    Serial.print("위성 수: ");
    Serial.print(gps.satellites.value());

    if (gps.location.isValid()) {
      Serial.print("  위도: ");
      Serial.print(gps.location.lat(), 6);
      Serial.print("  경도: ");
      Serial.print(gps.location.lng(), 6);
      Serial.print("  고도: ");
      Serial.print(gps.altitude.meters());
      Serial.print("m");
    } else if (gps.charsProcessed() < 10) {
      Serial.print("  GPS 에서 아무 글자도 안 와요 → 배선 확인 (GPS TX → D0)");
    } else {
      Serial.print("  위치 계산 중... (하늘이 보이는 곳으로!)");
    }
    Serial.println();
  }

  // 👉 도전 1: 위치를 찾으면 위도, 경도를 지도 앱에 넣어 내 위치가 맞는지 확인해 보세요.
  // 👉 도전 2: 시각 gps.time.hour(), minute(), second() 를 출력해 보세요. (세계 표준시예요.
  //            한국 시각은 +9시간!)
  // 👉 도전 3: 처음 찾은 위치를 저장해 두고, 지금 위치까지 거리를 출력해 보세요.
  //            TinyGPSPlus::distanceBetween(위도1, 경도1, 위도2, 경도2)  → m 단위
}
