// ============================================================================
//  캔위성 부품 점검 (PartsTest)
//
//  부품 6가지를 하나씩 검사해서 [통과] / [주의] / [실패] 로 알려 줍니다.
//    1 AHT20 (온도·습도)   2 BMP280 (기압·고도)   3 MPU6050 (기울기)
//    4 카메라 (ArduCAM)    5 GPS (NEO-7M)          6 Wi-Fi 모듈
//
//  사용법
//    1) 이 폴더(PartsTest)째 Arduino IDE 로 열고 업로드
//    2) 시리얼 모니터 115200 → 결과표 확인
//    3) 시리얼 모니터에 글자를 보내 다시 검사
//         a = 전체 다시   1~6 = 하나만   m = 센서 값 실시간 보기 (아무 글자나 보내면 멈춤)
//
//  LED 매트릭스 결과 (USB 없이 배터리만 꽂아도 볼 수 있어요)
//    맨 처음 1초 동안 LED 가 모두 켜짐 → 꺼진 칸이 있으면 LED 매트릭스 불량
//    그다음 막대 6개 = 부품 1~6 (왼쪽부터)
//      막대가 꽉 참 = 통과,   반만 참 = 주의,   바닥 점 하나 = 실패
//
//  필요한 라이브러리: Adafruit AHTX0, Adafruit BMP280 Library, TinyGPSPlus
//  arducam_mini.h, ov2640_regs.h 탭은 카메라 드라이버입니다. 지우지 마세요.
// ============================================================================
#include <Wire.h>
#include <SPI.h>
#include <WiFiS3.h>
#include <Arduino_LED_Matrix.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>
#include <TinyGPSPlus.h>
#include "arducam_mini.h"

const uint8_t CAM_CS = 10;       // 카메라 CS 핀
const uint8_t MPU_ADDR = 0x68;
const long GPS_BAUD = 9600;

enum Result { NOT_RUN, PASS, WARN, FAIL };
const char* PART_NAME[7] = {"", "AHT20 온도·습도", "BMP280 기압", "MPU6050 기울기",
                            "카메라", "GPS", "Wi-Fi 모듈"};
Result result[7];
String detail[7];

ArduinoLEDMatrix matrix;
Adafruit_AHTX0 aht;
Adafruit_BMP280 bmp;
TinyGPSPlus gps;
ArduCamMini camera(CAM_CS);
bool bmpOk = false;
bool mpuOk = false;

// ---------------------------------------------------------------- 도우미
const char* resultText(Result r) {
  switch (r) {
    case PASS: return "[통과]";
    case WARN: return "[주의]";
    case FAIL: return "[실패]";
    default:   return "[ -- ]";
  }
}

void report(int n, Result r, const String& text) {
  result[n] = r;
  detail[n] = text;
  Serial.print(n); Serial.print(". ");
  Serial.print(resultText(r)); Serial.print(' ');
  Serial.print(PART_NAME[n]); Serial.print("  ");
  Serial.println(text);
}

bool mpuWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool mpuRead(uint8_t reg, uint8_t* buf, uint8_t n) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)MPU_ADDR, (size_t)n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

// 가속도(g) 와 자이로(도/초) 읽기. 실패하면 false
bool mpuReadAll(float a[3], float g[3]) {
  uint8_t b[14];
  if (!mpuRead(0x3B, b, 14)) return false;
  for (int i = 0; i < 3; i++) {
    a[i] = (int16_t)((b[2 * i] << 8) | b[2 * i + 1]) / 4096.0f;        // ±8g
    g[i] = (int16_t)((b[8 + 2 * i] << 8) | b[9 + 2 * i]) / 65.5f;      // ±500dps
  }
  return true;
}

// ---------------------------------------------------------------- LED 매트릭스
void showAllOn() {
  uint8_t frame[8][12];
  memset(frame, 1, sizeof(frame));
  matrix.renderBitmap(frame, 8, 12);
}

// 막대 6개: 부품마다 1칸 막대 + 1칸 띄움 (왼쪽부터 부품 1~6)
void showResults() {
  uint8_t frame[8][12];
  memset(frame, 0, sizeof(frame));
  for (int n = 1; n <= 6; n++) {
    int col = (n - 1) * 2;          // 0, 2, 4, 6, 8, 10
    int top = 8;                    // 실행 안 함 = 아무것도 안 켬
    if (result[n] == PASS) top = 0;
    else if (result[n] == WARN) top = 4;
    else if (result[n] == FAIL) top = 7;
    for (int row = top; row < 8; row++) frame[row][col] = 1;
  }
  matrix.renderBitmap(frame, 8, 12);
}

// ---------------------------------------------------------------- 검사들
void scanI2C() {
  Serial.print("I2C 에서 찾은 주소:");
  int found = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.print(" 0x"); Serial.print(addr, HEX);
      found++;
    }
  }
  if (found == 0) Serial.print(" 없음! (SDA/SCL, 전원선 확인)");
  Serial.println();
  Serial.println("  기대하는 주소: 0x30 카메라, 0x38 AHT20, 0x68 MPU6050, 0x76 또는 0x77 BMP280");
}

void testAHT() {
  if (!aht.begin()) { report(1, FAIL, "응답 없음 (주소 0x38, IIC 단자 배선 확인)"); return; }
  sensors_event_t hum, temp;
  aht.getEvent(&hum, &temp);
  float t = temp.temperature, h = hum.relative_humidity;
  String s = String(t, 1) + " C, 습도 " + String(h, 0) + " %";
  if (t < -20 || t > 60 || h < 0 || h > 100) report(1, WARN, s + "  값이 이상해요");
  else report(1, PASS, s);
}

void testBMP() {
  bmpOk = false;
  const uint8_t addrs[2] = {0x77, 0x76};
  uint8_t addr = 0;
  for (uint8_t i = 0; i < 2 && !bmpOk; i++) {
    if (bmp.begin(addrs[i], BMP280_CHIPID) || bmp.begin(addrs[i], 0x60)) { bmpOk = true; addr = addrs[i]; }
  }
  if (!bmpOk) { report(2, FAIL, "응답 없음 (주소 0x76/0x77 확인)"); return; }
  delay(100);
  float p = bmp.readPressure() / 100.0f;
  float t = bmp.readTemperature();
  String s = String(p, 1) + " hPa, " + String(t, 1) + " C  (주소 0x" + String(addr, HEX) + ")";
  if (p < 800 || p > 1100) report(2, WARN, s + "  기압 값이 이상해요");
  else report(2, PASS, s);
}

void testMPU() {
  mpuOk = false;
  if (!mpuWrite(0x6B, 0x80)) { report(3, FAIL, "응답 없음 (주소 0x68 확인)"); return; }
  delay(100);
  mpuWrite(0x6B, 0x01);       // 깨우기
  delay(50);
  mpuWrite(0x1B, 0x08);       // 자이로 ±500dps
  mpuWrite(0x1C, 0x10);       // 가속도 ±8g
  delay(50);
  uint8_t who = 0;
  mpuRead(0x75, &who, 1);
  float a[3], g[3];
  if (!mpuReadAll(a, g)) { report(3, FAIL, "값을 읽을 수 없어요"); return; }
  mpuOk = true;
  float total = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
  String s = "가속도 합 " + String(total, 2) + " g (가만히 두면 약 1), WHO_AM_I 0x" + String(who, HEX);
  if (total == 0) report(3, FAIL, s + "  값이 모두 0");
  else if (total < 0.8 || total > 1.2) report(3, WARN, s + "  캔위성을 가만히 두고 다시 검사");
  else report(3, PASS, s);
}

void testCamera() {
  uint8_t err = camera.begin(1);    // 320x240
  if (err == 1) { report(4, FAIL, "SPI 응답 없음 (CS→D10, MOSI→D11, MISO→D12, SCK→D13)"); return; }
  if (err == 2) { report(4, FAIL, "I2C 응답 없음 (카메라 SDA/SCL 확인)"); return; }
  delay(300);                       // 첫 사진 전에 노출 맞추기
  uint32_t len = camera.capture(nullptr);
  if (len == 0) { report(4, FAIL, "사진 찍기 실패 (시간 초과)"); return; }

  // 사진이 FF D8 로 시작해서 FF D9 로 끝나는지 확인
  camera.beginBurst();
  uint8_t before = 0, now = 0;
  bool start = false, end = false;
  uint32_t size = 0;
  for (uint32_t i = 0; i < len; i++) {
    before = now;
    now = camera.readByte();
    if (!start) { if (before == 0xFF && now == 0xD8) { start = true; size = 2; } continue; }
    size++;
    if (before == 0xFF && now == 0xD9) { end = true; break; }
  }
  camera.endBurst();
  String s = "320x240 사진 " + String(size) + " 바이트";
  if (start && end) report(4, PASS, s);
  else report(4, WARN, "사진 모양이 깨졌어요 (시작 " + String(start ? "O" : "X") + ", 끝 " + String(end ? "O" : "X") + ")");
}

void testGPS() {
  // 3초 동안 GPS 가 보내는 글자를 받아 봄 (GPS 는 1초에 한 번 문장을 보내요)
  uint32_t charsBefore = gps.charsProcessed();
  uint32_t okBefore = gps.passedChecksum();
  unsigned long t0 = millis();
  while (millis() - t0 < 3000) {
    while (Serial1.available()) gps.encode(Serial1.read());
  }
  uint32_t chars = gps.charsProcessed() - charsBefore;
  uint32_t good = gps.passedChecksum() - okBefore;
  if (chars == 0) { report(5, FAIL, "글자가 안 들어와요 (GPS TX → D0, 전원 확인)"); return; }
  if (good == 0) { report(5, FAIL, "글자는 오는데 깨져 있어요 (속도 9600 확인)"); return; }
  int sats = gps.satellites.isValid() ? gps.satellites.value() : 0;
  if (gps.location.isValid()) {
    report(5, PASS, "위치 잡힘  위성 " + String(sats) + "개  " +
                    String(gps.location.lat(), 5) + ", " + String(gps.location.lng(), 5));
  } else {
    report(5, WARN, "연결은 정상, 아직 위치 못 잡음 (위성 " + String(sats) +
                    "개). 하늘이 보이는 곳에서 1~5분 기다리기");
  }
}

void testWiFi() {
  if (WiFi.status() == WL_NO_MODULE) { report(6, FAIL, "Wi-Fi 모듈 응답 없음 (USB 다시 꽂기)"); return; }
  String s = "펌웨어 " + String(WiFi.firmwareVersion());
  int n = WiFi.scanNetworks();
  if (n < 0) { report(6, WARN, s + ", 주변 Wi-Fi 검색 실패"); return; }
  int cansats = 0;
  for (int i = 0; i < n; i++) if (String(WiFi.SSID(i)).startsWith("CANSAT-")) cansats++;
  report(6, PASS, s + ", 주변 Wi-Fi " + String(n) + "개 (그중 CANSAT " + String(cansats) + "개)");
}

void runTest(int n) {
  switch (n) {
    case 1: testAHT(); break;
    case 2: testBMP(); break;
    case 3: testMPU(); break;
    case 4: testCamera(); break;
    case 5: testGPS(); break;
    case 6: testWiFi(); break;
  }
  showResults();
}

void printSummary() {
  int pass = 0, warn = 0, fail = 0;
  for (int n = 1; n <= 6; n++) {
    if (result[n] == PASS) pass++;
    else if (result[n] == WARN) warn++;
    else if (result[n] == FAIL) fail++;
  }
  Serial.println("------------------------------------------------");
  Serial.print("결과: 통과 "); Serial.print(pass);
  Serial.print("  주의 "); Serial.print(warn);
  Serial.print("  실패 "); Serial.println(fail);
  if (fail == 0 && warn == 0) Serial.println("모든 부품이 정상이에요!");
  else if (fail == 0) Serial.println("부품은 연결됐어요. [주의] 항목만 다시 확인하세요.");
  else Serial.println("[실패] 항목의 배선을 확인하고, 시리얼 모니터에 번호를 보내 다시 검사하세요.");
  Serial.println("다시 검사: a = 전체, 1~6 = 하나만, m = 센서 값 실시간 보기");
  Serial.println("------------------------------------------------");
}

void runAll() {
  Serial.println();
  Serial.println("========== 캔위성 부품 점검 ==========");
  scanI2C();
  Serial.println();
  for (int n = 1; n <= 6; n++) runTest(n);
  printSummary();
}

// 센서 값을 계속 보여 주기. 손으로 기울이고, 입김을 불고, 들어 올려 보세요
void liveMonitor() {
  Serial.println("실시간 보기 (아무 글자나 보내면 멈춰요)");
  while (Serial.available()) Serial.read();
  if (!bmpOk) testBMP();
  if (!mpuOk) testMPU();
  while (!Serial.available()) {
    while (Serial1.available()) gps.encode(Serial1.read());
    sensors_event_t hum, temp;
    if (aht.getEvent(&hum, &temp)) {
      Serial.print("온도 "); Serial.print(temp.temperature, 1);
      Serial.print("C 습도 "); Serial.print(hum.relative_humidity, 0); Serial.print("%  ");
    }
    if (bmpOk) { Serial.print("기압 "); Serial.print(bmp.readPressure() / 100.0f, 1); Serial.print("hPa  "); }
    float a[3], g[3];
    if (mpuOk && mpuReadAll(a, g)) {
      float roll = atan2(a[1], a[2]) * 57.3;
      float pitch = atan2(-a[0], sqrt(a[1] * a[1] + a[2] * a[2])) * 57.3;
      Serial.print("기울기 좌우 "); Serial.print(roll, 0);
      Serial.print(" 앞뒤 "); Serial.print(pitch, 0); Serial.print("  ");
    }
    Serial.print("GPS 위성 "); Serial.println(gps.satellites.isValid() ? (int)gps.satellites.value() : 0);
    unsigned long t0 = millis();
    while (millis() - t0 < 500 && !Serial.available()) {
      while (Serial1.available()) gps.encode(Serial1.read());
    }
  }
  while (Serial.available()) Serial.read();
  Serial.println("실시간 보기를 멈췄어요");
}

// ---------------------------------------------------------------- 시작
void setup() {
  Serial.begin(115200);
  unsigned long t0 = millis();
  while (!Serial && millis() - t0 < 3000) {}   // 시리얼 모니터를 기다림 (최대 3초, 배터리만 꽂으면 그냥 진행)

  matrix.begin();
  showAllOn();               // LED 매트릭스 점검: 1초 동안 모두 켜짐
  Serial1.begin(GPS_BAUD);
  Wire.begin();
  SPI.begin();
  delay(1000);               // 센서·카메라가 깨어날 시간 + LED 확인 시간

  runAll();
}

void loop() {
  while (Serial1.available()) gps.encode(Serial1.read());   // GPS 는 계속 읽어 두기

  if (!Serial.available()) return;
  char c = Serial.read();
  if (c == 'a' || c == 'A') runAll();
  else if (c >= '1' && c <= '6') { Serial.println(); runTest(c - '0'); printSummary(); }
  else if (c == 'm' || c == 'M') liveMonitor();
}
