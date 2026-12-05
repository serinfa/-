// ============================================================================
//  캔위성 GPS 점검 (GpsTest) — NEO-7M
//
//  GPS 는 연결이 맞아도 위치를 잡을 때까지 1~5분 걸려요. 그래서 따로 검사합니다.
//  1초마다 상태를 알려 주고, LED 매트릭스에도 결과를 보여 줘요.
//
//  연결: GPS TX → 보드 D0(RX),  GPS RX → D1(TX, 없어도 됨),  VCC → 5V,  GND → GND
//  사용법
//    1) 이 폴더(GpsTest)째 Arduino IDE 로 열고 업로드
//    2) 하늘이 보이는 곳(창가, 야외)에 두고 시리얼 모니터 115200 으로 보기
//    3) 시리얼 모니터에 r 을 보내면 GPS 원래 문장($GPGGA …)을 보고/숨길 수 있어요
//
//  LED 매트릭스 (USB 없이 배터리만 꽂아도 볼 수 있어요)
//    [✗ 깜빡임]        GPS 글자가 안 들어옴 → 배선(TX→D0), 전원 확인
//    [✗ 계속]          글자는 오는데 깨짐 → 속도(9600) 확인
//    [숫자 + 도는 점]  연결은 정상, 위치 찾는 중 (숫자 = 잡은 위성 수)
//    [✓] ↔ [숫자]      위치 잡음! 정상 (숫자 = 잡은 위성 수)
//
//  필요한 라이브러리: TinyGPSPlus
// ============================================================================
#include <Arduino_LED_Matrix.h>
#include <TinyGPSPlus.h>

const long GPS_BAUD = 9600;

ArduinoLEDMatrix matrix;
TinyGPSPlus gps;
bool showRaw = false;

enum GpsState { NO_DATA, BAD_DATA, SEARCHING, FIXED };
GpsState state = NO_DATA;
unsigned long lastCharTime = 0;     // 마지막으로 글자가 들어온 시각
unsigned long firstFixTime = 0;     // 처음 위치를 잡은 시각 (0 = 아직)

// ---------------------------------------------------------------- LED 매트릭스
const uint8_t ICON_OK[8] = {   // ✓
  0b00000000, 0b00000001, 0b00000011, 0b10000110, 0b11001100, 0b01111000, 0b00110000, 0b00000000};
const uint8_t ICON_NG[8] = {   // ✗
  0b10000001, 0b11000011, 0b01100110, 0b00111100, 0b00111100, 0b01100110, 0b11000011, 0b10000001};
const uint8_t DIGIT[10][5] = {
  {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 3, 1, 7}, {5, 5, 7, 1, 1},
  {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 2, 2}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
// 도는 점: 3x3 고리 둘레 8칸 (행, 열)
const uint8_t SPIN[8][2] = {{2, 9}, {2, 10}, {2, 11}, {3, 11}, {4, 11}, {4, 10}, {4, 9}, {3, 9}};

uint8_t frame[8][12];

void drawIcon(const uint8_t icon[8], int col) {
  for (int r = 0; r < 8; r++)
    for (int c = 0; c < 8; c++)
      if (icon[r] & (0x80 >> c)) frame[r][col + c] = 1;
}

void drawDigit(int d, int col) {
  for (int r = 0; r < 5; r++)
    for (int c = 0; c < 3; c++)
      if (DIGIT[d][r] & (4 >> c)) frame[r + 1][col + c] = 1;
}

// 0~99 를 두 자리로 (한 자리면 한 글자만)
void drawNumber(int n, int col) {
  if (n > 99) n = 99;
  if (n >= 10) { drawDigit(n / 10, col); drawDigit(n % 10, col + 4); }
  else drawDigit(n, col + 2);
}

int satellites() { return gps.satellites.isValid() ? (int)gps.satellites.value() : 0; }

unsigned long ledNext = 0;
int ledStep = 0;
void ledTick() {
  if (millis() < ledNext) return;
  memset(frame, 0, sizeof(frame));
  switch (state) {
    case NO_DATA:                         // ✗ 깜빡임
      if (ledStep % 2 == 0) drawIcon(ICON_NG, 2);
      ledNext = millis() + 500;
      break;
    case BAD_DATA:                        // ✗ 계속
      drawIcon(ICON_NG, 2);
      ledNext = millis() + 500;
      break;
    case SEARCHING:                       // 위성 수 + 도는 점
      drawNumber(satellites(), 0);
      frame[SPIN[ledStep % 8][0]][SPIN[ledStep % 8][1]] = 1;
      ledNext = millis() + 150;
      break;
    case FIXED:                           // ✓ (1.5초) ↔ 위성 수 (1초)
      if (ledStep % 2 == 0) { drawIcon(ICON_OK, 2); ledNext = millis() + 1500; }
      else { drawNumber(satellites(), 2); ledNext = millis() + 1000; }
      break;
  }
  matrix.renderBitmap(frame, 8, 12);
  ledStep++;
}

// ---------------------------------------------------------------- 상태 판단
uint32_t lastPassed = 0;
unsigned long lastGoodTime = 0;     // 마지막으로 올바른 문장이 들어온 시각

void updateState() {
  if (gps.passedChecksum() != lastPassed) { lastPassed = gps.passedChecksum(); lastGoodTime = millis(); }
  GpsState before = state;
  if (lastCharTime == 0 || millis() - lastCharTime > 2000) state = NO_DATA;
  else if (lastGoodTime == 0 || millis() - lastGoodTime > 3000) state = BAD_DATA;
  else if (gps.location.isValid() && gps.location.age() < 3000) state = FIXED;
  else state = SEARCHING;

  if (state == FIXED && firstFixTime == 0) firstFixTime = millis();
  if (state != before) { ledStep = 0; ledNext = 0; }
}

// ---------------------------------------------------------------- 1초마다 알림
void printStatus() {
  unsigned long sec = millis() / 1000;
  Serial.print("["); Serial.print(sec); Serial.print("초] ");
  switch (state) {
    case NO_DATA:
      Serial.println("[실패] GPS 글자가 안 들어와요. GPS TX → D0, VCC → 5V, GND 확인");
      return;
    case BAD_DATA:
      Serial.print("[실패] 글자는 오는데 깨져 있어요 (틀린 문장 ");
      Serial.print(gps.failedChecksum());
      Serial.println("개). GPS 속도가 9600 인지 확인");
      return;
    case SEARCHING:
      Serial.print("[연결 정상] 위치 찾는 중... 위성 ");
      Serial.print(satellites());
      Serial.println("개  (하늘이 보이는 곳에서 1~5분 기다리기)");
      return;
    case FIXED:
      break;
  }
  Serial.print("[정상] 위성 "); Serial.print(satellites());
  Serial.print("개  위도 "); Serial.print(gps.location.lat(), 6);
  Serial.print("  경도 "); Serial.print(gps.location.lng(), 6);
  if (gps.altitude.isValid()) { Serial.print("  높이 "); Serial.print(gps.altitude.meters(), 1); Serial.print("m"); }
  if (gps.hdop.isValid()) {
    Serial.print("  정확도(HDOP) "); Serial.print(gps.hdop.hdop(), 1);
    Serial.print(gps.hdop.hdop() < 2 ? " 좋음" : gps.hdop.hdop() < 5 ? " 보통" : " 나쁨");
  }
  if (gps.time.isValid()) {
    int h = (gps.time.hour() + 9) % 24;     // 한국 시간 = 세계 표준시 + 9
    Serial.print("  시각 ");
    if (h < 10) Serial.print('0');
    Serial.print(h); Serial.print(':');
    if (gps.time.minute() < 10) Serial.print('0');
    Serial.print(gps.time.minute());
  }
  Serial.println();
}

// ---------------------------------------------------------------- 시작
void setup() {
  Serial.begin(115200);
  unsigned long t0 = millis();
  while (!Serial && millis() - t0 < 3000) {}   // 시리얼 모니터를 기다림 (최대 3초)

  matrix.begin();
  memset(frame, 1, sizeof(frame));             // LED 점검: 1초 동안 모두 켜짐
  matrix.renderBitmap(frame, 8, 12);
  Serial1.begin(GPS_BAUD);
  delay(1000);

  Serial.println();
  Serial.println("========== 캔위성 GPS 점검 ==========");
  Serial.println("하늘이 보이는 곳에 두세요. 처음 위치를 잡는 데 1~5분 걸려요.");
  Serial.println("r 을 보내면 GPS 원래 문장을 보거나 숨길 수 있어요.");
}

unsigned long lastPrint = 0;
bool fixAnnounced = false;

void loop() {
  while (Serial1.available()) {
    char c = Serial1.read();
    lastCharTime = millis();
    if (showRaw) Serial.write(c);
    gps.encode(c);
  }

  updateState();
  ledTick();

  if (state == FIXED && !fixAnnounced) {
    fixAnnounced = true;
    Serial.print(">>> 위치를 잡았어요! 켜고 나서 ");
    Serial.print(firstFixTime / 1000);
    Serial.println("초 걸렸어요 <<<");
  }

  if (!showRaw && millis() - lastPrint >= 1000) {
    lastPrint = millis();
    printStatus();
  }

  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'r' || c == 'R') {
      showRaw = !showRaw;
      Serial.println(showRaw ? "\n--- GPS 원래 문장 보기 (r 을 다시 보내면 숨김) ---" : "\n--- 원래 문장 숨김 ---");
    }
  }
}
