// ============================================================================
//  CanSat_R4 — Arduino UNO R4 WiFi 캔위성 비행 소프트웨어
//
//  센서
//    - ArduCAM Mini 2MP (OV2640, SPI + I2C)  : JPEG 사진
//    - AHT20 + BMP280 (I2C)                    : 온도 / 습도 / 기압 / 고도
//    - MPU6050 호환 (I2C)                      : 가속도 / 자이로 / 자세(roll, pitch)
//    - NEO-7M GPS (Serial1, 9600bps)           : 위도 / 경도 / GPS 고도 / 속도
//
//  통신 (Wi-Fi, 기본: 캔위성이 직접 AP를 만듦)
//    http://192.168.4.1/            웹 대시보드 (휴대폰/노트북 브라우저)
//    http://192.168.4.1/data        텔레메트리 JSON
//    http://192.168.4.1/capture     JPEG 사진 촬영 후 전송
//    http://192.168.4.1/zero        현재 위치를 고도 0m 기준으로 재설정
//    http://192.168.4.1/res?r=0..3  카메라 해상도 변경
//
//  필요한 라이브러리 (라이브러리 매니저에서 설치)
//    - Adafruit AHTX0, Adafruit BMP280 Library (의존성 함께 설치)
//    - TinyGPSPlus (Mikal Hart)
//    * ArduCAM 라이브러리는 필요 없음 (R4 미지원 → arducam_mini.h 로 대체)
// ============================================================================
#include <WiFiS3.h>
#include <Wire.h>
#include <SPI.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>
#include <TinyGPSPlus.h>
#include <math.h>

#include "config.h"

// config.h 가 예전 버전이라 새 설정이 없을 때 쓰는 기본값
// (Wi-Fi 설정을 지키려고 예전 config.h 를 그대로 쓰는 경우에도 컴파일되도록)
#ifndef CANSAT_ID
#define CANSAT_ID 0              // 0 = 보드 고유번호로 자동 이름 (CANSAT-A1B2)
#endif
#ifndef AP_SSID_PREFIX
#define AP_SSID_PREFIX "CANSAT-"
#endif
#ifndef LOG_SIZE
#define LOG_SIZE 600             // 저장 후 전송: 최근 10분 (1초에 1개)
#endif
#ifndef LOG_PERIOD_MS
#define LOG_PERIOD_MS 1000
#endif
#include "arducam_mini.h"
#include "dashboard.h"
#include "mobile_dashboard.h"
#include "status_display.h"

// 탭 파일 중 하나만 예전 버전이면 이상하게 동작하므로 컴파일 단계에서 막습니다.
#if !defined(STATUS_DISPLAY_VERSION) || STATUS_DISPLAY_VERSION < 2
#error "status_display.h 가 예전 버전입니다. GitHub 에서 최신 status_display.h 로 바꾸세요."
#endif

// ---------------------------------------------------------------------------
//  전역 객체
// ---------------------------------------------------------------------------
Adafruit_AHTX0  aht;
Adafruit_BMP280 bmp;          // 기본 Wire 사용
TinyGPSPlus     gps;
ArduCamMini     cam(CAM_CS_PIN);
WiFiServer      server(HTTP_PORT);

const uint8_t MPU_ADDR = 0x68;

// 센서 상태
bool ahtOk = false, bmpOk = false, mpuOk = false, camOk = false;
uint8_t mpuWhoAmI = 0;
uint8_t bmpAddr = 0;

// ---------------------------------------------------------------------------
//  텔레메트리 데이터
// ---------------------------------------------------------------------------
struct Telemetry {
  // 환경
  float ahtTemp = NAN, humidity = NAN;
  float bmpTemp = NAN, pressure = NAN;      // hPa
  float altitude = NAN;                     // 지상 기준 상대 고도 (m)
  float altitudeAbs = NAN;                  // 해면 기준 고도 (m)
  float vSpeed = 0;                         // 수직 속도 (m/s)
  float maxAlt = 0;
  // IMU
  float ax = 0, ay = 0, az = 0;             // g
  float gx = 0, gy = 0, gz = 0;             // deg/s
  float roll = 0, pitch = 0;                // deg
  float accMag = 0;                         // g
  float mpuTemp = NAN;
} tlm;

enum FlightState : uint8_t { ST_STANDBY, ST_ASCENT, ST_DESCENT, ST_LANDED };
const char* STATE_NAMES[] = {"STANDBY", "ASCENT", "DESCENT", "LANDED"};
FlightState flightState = ST_STANDBY;

float groundPressure = SEA_LEVEL_HPA;
float gyroBias[3] = {0, 0, 0};
uint32_t packetCount = 0;
uint32_t photoCount = 0;
uint32_t lastPhotoBytes = 0;
uint32_t landedSince = 0;
IPAddress myIP;
bool apMode = true;
StatusDisplay statusLed;
const char* wifiText = "...";   // LED 매트릭스에 표시할 Wi-Fi 상태
char cansatTag[8] = "R4";       // 이 캔위성의 번호 (Wi-Fi 이름 뒷부분)
char apSsid[32] = "CANSAT-R4";  // 실제 AP 이름
uint16_t cansatNum = 0;

// ---------------------------------------------------------------------------
//  GPS 수신은 다른 작업 중에도 계속 해야 버퍼가 넘치지 않습니다.
// ---------------------------------------------------------------------------
void serviceGps() {
  while (Serial1.available()) gps.encode(Serial1.read());
}

// ============================================================================
//  MPU6050 (호환 칩도 동작하도록 레지스터 직접 접근, WHO_AM_I 검사 안 함)
// ============================================================================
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

bool mpuBegin() {
  if (!mpuWrite(0x6B, 0x80)) return false;  // 리셋
  delay(100);
  mpuWrite(0x6B, 0x01);                     // 깨우기, PLL(X 자이로) 클럭
  delay(50);
  mpuWrite(0x1A, 0x03);                     // DLPF 44Hz
  mpuWrite(0x19, 0x04);                     // 샘플레이트 200Hz
  mpuWrite(0x1B, 0x08);                     // 자이로 ±500 dps
  mpuWrite(0x1C, 0x10);                     // 가속도 ±8 g (낙하산 전개 충격 대비)
  mpuRead(0x75, &mpuWhoAmI, 1);
  return true;
}

bool mpuReadRaw(float a[3], float g[3], float* tempC) {
  uint8_t b[14];
  if (!mpuRead(0x3B, b, 14)) return false;
  int16_t r[7];
  for (int i = 0; i < 7; i++) r[i] = (int16_t)((b[2 * i] << 8) | b[2 * i + 1]);
  for (int i = 0; i < 3; i++) a[i] = r[i] / 4096.0f;        // ±8g → 4096 LSB/g
  for (int i = 0; i < 3; i++) g[i] = r[4 + i] / 65.5f;      // ±500dps → 65.5 LSB/dps
  *tempC = r[3] / 340.0f + 36.53f;
  return true;
}

void mpuCalibrateGyro() {
  // 부팅 시 캔위성을 가만히 두세요 (약 1초)
  float sum[3] = {0, 0, 0}, a[3], g[3], t;
  int n = 0;
  for (int i = 0; i < 200; i++) {
    if (mpuReadRaw(a, g, &t)) {
      for (int k = 0; k < 3; k++) sum[k] += g[k];
      n++;
    }
    delay(5);
  }
  if (n > 0) for (int k = 0; k < 3; k++) gyroBias[k] = sum[k] / n;
}

void updateImu() {
  static uint32_t lastUs = micros();
  float a[3], g[3], t;
  if (!mpuOk || !mpuReadRaw(a, g, &t)) return;

  uint32_t nowUs = micros();
  float dt = (nowUs - lastUs) * 1e-6f;
  lastUs = nowUs;
  if (dt <= 0 || dt > 0.5f) dt = IMU_PERIOD_MS / 1000.0f;

  tlm.ax = a[0]; tlm.ay = a[1]; tlm.az = a[2];
  tlm.gx = g[0] - gyroBias[0];
  tlm.gy = g[1] - gyroBias[1];
  tlm.gz = g[2] - gyroBias[2];
  tlm.mpuTemp = t;
  tlm.accMag = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);

  // 상보 필터: 자이로 적분 + 가속도 기울기 보정
  float accRoll  = atan2f(a[1], a[2]) * RAD_TO_DEG;
  float accPitch = atan2f(-a[0], sqrtf(a[1] * a[1] + a[2] * a[2])) * RAD_TO_DEG;
  // 자유낙하/충격 중에는 가속도 기울기가 의미 없으므로 자이로만 사용
  float k = (tlm.accMag > 0.7f && tlm.accMag < 1.3f) ? 0.98f : 1.0f;
  tlm.roll  = k * (tlm.roll  + tlm.gx * dt) + (1 - k) * accRoll;
  tlm.pitch = k * (tlm.pitch + tlm.gy * dt) + (1 - k) * accPitch;
}

// ============================================================================
//  기압 / 온습도
// ============================================================================
float pressureToAltitude(float hPa, float refHPa) {
  return 44330.0f * (1.0f - powf(hPa / refHPa, 0.1903f));
}

void calibrateGround() {
  if (!bmpOk) return;
  float sum = 0;
  int n = 0;
  for (int i = 0; i < GROUND_SAMPLES; i++) {
    float p = bmp.readPressure();
    if (!isnan(p) && p > 10000) { sum += p / 100.0f; n++; }
    delay(30);
  }
  if (n > 0) groundPressure = sum / n;
  tlm.maxAlt = 0;
  tlm.vSpeed = 0;
  flightState = ST_STANDBY;
}

void updateBaro() {
  if (!bmpOk) return;
  static uint32_t lastMs = 0;
  static float lastAlt = NAN;

  float p = bmp.readPressure();
  if (isnan(p) || p < 10000) return;
  tlm.pressure = p / 100.0f;
  tlm.bmpTemp = bmp.readTemperature();
  tlm.altitude = pressureToAltitude(tlm.pressure, groundPressure);
  tlm.altitudeAbs = pressureToAltitude(tlm.pressure, SEA_LEVEL_HPA);

  uint32_t now = millis();
  if (!isnan(lastAlt) && lastMs != 0) {
    float dt = (now - lastMs) / 1000.0f;
    if (dt > 0) {
      float v = (tlm.altitude - lastAlt) / dt;
      tlm.vSpeed = 0.8f * tlm.vSpeed + 0.2f * v;    // 저역 통과 필터
    }
  }
  lastAlt = tlm.altitude;
  lastMs = now;
  if (tlm.altitude > tlm.maxAlt) tlm.maxAlt = tlm.altitude;

  // 비행 상태 판정
  switch (flightState) {
    case ST_STANDBY:
      if (tlm.altitude > LAUNCH_ALT_M && tlm.vSpeed > 1.0f) {
        flightState = ST_ASCENT;                       // 빠르게 올라감 (던지기, 드론)
      } else if (tlm.maxAlt > LAUNCH_ALT_M && tlm.altitude < tlm.maxAlt - APOGEE_DROP_M &&
                 tlm.vSpeed < -1.0f) {
        flightState = ST_DESCENT;                      // 높은 곳(구령대 등)에 들고 가서 떨어뜨림
      }
      break;
    case ST_ASCENT:
      if (tlm.altitude < tlm.maxAlt - APOGEE_DROP_M) flightState = ST_DESCENT;
      break;
    case ST_DESCENT:
      if (tlm.altitude < LANDED_ALT_M && fabsf(tlm.vSpeed) < 0.5f) {
        if (landedSince == 0) landedSince = now;
        if (now - landedSince > 5000) flightState = ST_LANDED;
      } else {
        landedSince = 0;
      }
      break;
    case ST_LANDED:
      break;
  }
}

void updateAht() {
  if (!ahtOk) return;
  sensors_event_t hum, temp;
  if (aht.getEvent(&hum, &temp)) {      // 내부에서 ~80ms 대기
    tlm.ahtTemp = temp.temperature;
    tlm.humidity = hum.relative_humidity;
  }
}

// ============================================================================
//  JSON 작성기 (고정 버퍼, printf %f 에 의존하지 않음)
// ============================================================================
class JsonWriter {
public:
  char buf[1100];
  size_t n = 0;
  bool first = true;

  void begin() { n = 0; first = true; put('{'); }
  void end() { put('}'); buf[n] = 0; }

  void num(const char* k, double v, uint8_t dec) {
    key(k);
    if (isnan(v) || isinf(v)) { putStr("null"); return; }
    if (v < 0) { put('-'); v = -v; }
    double scale = 1;
    for (uint8_t i = 0; i < dec; i++) scale *= 10;
    uint64_t x = (uint64_t)(v * scale + 0.5);
    uint64_t ip = x / (uint64_t)scale;
    uint64_t fp = x % (uint64_t)scale;
    putU(ip);
    if (dec) {
      put('.');
      char tmp[12];
      for (int i = dec - 1; i >= 0; i--) { tmp[i] = '0' + (fp % 10); fp /= 10; }
      for (uint8_t i = 0; i < dec; i++) put(tmp[i]);
    }
  }
  void integer(const char* k, long v) {
    key(k);
    if (v < 0) { put('-'); v = -v; }
    putU((uint64_t)v);
  }
  void boolean(const char* k, bool v) { key(k); putStr(v ? "true" : "false"); }
  void str(const char* k, const char* v) {
    key(k); put('"');
    for (; *v; v++) { if (*v == '"' || *v == '\\') put('\\'); put(*v); }
    put('"');
  }

private:
  void put(char c) { if (n < sizeof(buf) - 1) buf[n++] = c; }
  void putStr(const char* s) { while (*s) put(*s++); }
  void putU(uint64_t v) {
    char tmp[21]; int i = 0;
    do { tmp[i++] = '0' + (v % 10); v /= 10; } while (v);
    while (i--) put(tmp[i]);
  }
  void key(const char* k) {
    if (!first) put(',');
    first = false;
    put('"'); putStr(k); put('"'); put(':');
  }
};

JsonWriter json;

// ============================================================================
//  저장 후 전송 (store-and-forward)
//  지상국이 안 보이는 동안에도 1초마다 기록 → 다시 연결되면 /log 로 내려보냄
// ============================================================================
struct __attribute__((packed)) LogRec {
  uint16_t t;            // 부팅 후 시간 (초)
  int16_t  alt;          // 고도 0.1 m 단위
  int16_t  temp;         // 온도 0.1 °C 단위
  uint8_t  hum;          // 습도 % (255 = 없음)
  int8_t   roll, pitch;  // 기울기 (도)
  uint8_t  acc;          // 가속도 크기 0.02 g 단위
  uint8_t  flags;        // bit0 = GPS 위치 있음, bit4~7 = 위성 수 (최대 15)
  int16_t  north, east;  // 첫 GPS 위치에서 북쪽/동쪽 거리, 0.1 m 단위
};
LogRec flightLog[LOG_SIZE];
uint32_t logSeq = 0;                  // 다음에 쓸 기록 번호 (계속 증가)
double logLat0 = NAN, logLon0 = NAN;  // 위치 기록의 기준점 (첫 GPS 위치)
const int16_t LOG_NONE = -32768;

int16_t clip16(double v) {
  if (isnan(v)) return LOG_NONE;
  if (v > 32767) return 32767;
  if (v < -32767) return -32767;
  return (int16_t)lround(v);
}

void recordLog() {
  LogRec& r = flightLog[logSeq % LOG_SIZE];
  r.t = (uint16_t)(millis() / 1000);
  r.alt = clip16(tlm.altitude * 10.0);
  r.temp = clip16(tlm.ahtTemp * 10.0);
  r.hum = isnan(tlm.humidity) ? 255 : (uint8_t)constrain(lroundf(tlm.humidity), 0L, 100L);
  r.roll = (int8_t)constrain(lroundf(tlm.roll), -127L, 127L);
  r.pitch = (int8_t)constrain(lroundf(tlm.pitch), -127L, 127L);
  r.acc = (uint8_t)constrain(lroundf(tlm.accMag * 50.0f), 0L, 255L);
  bool fix = gps.location.isValid() && gps.location.age() < 3000;
  uint8_t sats = gps.satellites.isValid() ? (uint8_t)min((uint32_t)15, gps.satellites.value()) : 0;
  r.flags = (fix ? 1 : 0) | (sats << 4);
  r.north = r.east = 0;
  if (fix) {
    double lat = gps.location.lat(), lon = gps.location.lng();
    if (isnan(logLat0)) { logLat0 = lat; logLon0 = lon; }
    r.north = clip16((lat - logLat0) * 1105400.0);                          // 1도 ≈ 110.54 km
    r.east  = clip16((lon - logLon0) * 1113200.0 * cos(logLat0 * DEG_TO_RAD));
  }
  logSeq++;
}

// 소수점 숫자를 글자로 (printf 의 %f 를 쓰지 않음)
void appendFixed(char* b, size_t& n, double v, int dec) {
  if (v < 0) { b[n++] = '-'; v = -v; }
  double scale = 1;
  for (int i = 0; i < dec; i++) scale *= 10;
  uint64_t x = (uint64_t)(v * scale + 0.5);
  n += sprintf(b + n, "%lu", (unsigned long)(x / (uint64_t)scale));
  if (dec) {
    uint64_t fp = x % (uint64_t)scale;
    b[n++] = '.';
    for (int i = dec - 1; i >= 0; i--) { b[n + i] = '0' + (fp % 10); fp /= 10; }
    n += dec;
  }
  b[n] = 0;
}

void appendTenth(char* b, size_t& n, int16_t v) {   // 0.1 단위 정수 → "12.3", 없으면 빈칸
  if (v != LOG_NONE) appendFixed(b, n, v / 10.0, 1);
}

void buildTelemetryJson() {
  packetCount++;
  json.begin();
  json.integer("pkt", packetCount);
  json.integer("ms", millis());
  json.str("name", apMode ? apSsid : STA_SSID);
  json.str("id", cansatTag);
  json.str("state", STATE_NAMES[flightState]);
  // 환경
  json.num("temp", tlm.ahtTemp, 2);
  json.num("hum", tlm.humidity, 1);
  json.num("btemp", tlm.bmpTemp, 2);
  json.num("press", tlm.pressure, 2);
  json.num("alt", tlm.altitude, 2);
  json.num("alt_abs", tlm.altitudeAbs, 1);
  json.num("vs", tlm.vSpeed, 2);
  json.num("max_alt", tlm.maxAlt, 2);
  json.num("ground_hpa", groundPressure, 2);
  // IMU
  json.num("ax", tlm.ax, 3); json.num("ay", tlm.ay, 3); json.num("az", tlm.az, 3);
  json.num("gx", tlm.gx, 2); json.num("gy", tlm.gy, 2); json.num("gz", tlm.gz, 2);
  json.num("roll", tlm.roll, 1); json.num("pitch", tlm.pitch, 1);
  json.num("acc", tlm.accMag, 3);
  // GPS
  bool fix = gps.location.isValid() && gps.location.age() < 3000;
  json.boolean("fix", fix);
  json.num("lat", fix ? gps.location.lat() : NAN, 6);
  json.num("lon", fix ? gps.location.lng() : NAN, 6);
  json.num("galt", gps.altitude.isValid() ? gps.altitude.meters() : NAN, 1);
  json.num("gspd", gps.speed.isValid() ? gps.speed.kmph() : NAN, 1);
  json.num("course", gps.course.isValid() ? gps.course.deg() : NAN, 1);
  json.integer("sats", gps.satellites.isValid() ? (long)gps.satellites.value() : 0);
  json.num("hdop", gps.hdop.isValid() ? gps.hdop.hdop() : NAN, 1);
  char tbuf[12] = "--:--:--";
  if (gps.time.isValid())
    snprintf(tbuf, sizeof(tbuf), "%02d:%02d:%02d", gps.time.hour(), gps.time.minute(), gps.time.second());
  json.str("utc", tbuf);
  json.integer("gps_chars", (long)gps.charsProcessed());
  // 시스템
  json.boolean("aht_ok", ahtOk);
  json.boolean("bmp_ok", bmpOk);
  json.boolean("mpu_ok", mpuOk);
  json.boolean("cam_ok", camOk);
  json.str("cam_res", ArduCamMini::resName(cam.resolution()));
  json.integer("photos", photoCount);
  json.integer("photo_bytes", lastPhotoBytes);
  json.integer("rssi", apMode ? 0 : WiFi.RSSI());
  json.integer("log_seq", logSeq);
  json.integer("log_size", LOG_SIZE);
  json.end();
}

// ============================================================================
//  Wi-Fi
// ============================================================================
// 캔위성 이름 만들기: CANSAT_ID 가 0 이면 MCU 고유번호(128bit)로 4자리 16진수 생성
void makeCansatName() {
#if CANSAT_ID > 0
  cansatNum = CANSAT_ID;
  snprintf(cansatTag, sizeof(cansatTag), "%02u", (unsigned)CANSAT_ID);
#else
  const bsp_unique_id_t* uid = R_BSP_UniqueIdGet();   // RA4M1 칩마다 다른 번호
  uint32_t h = 2166136261UL;                            // FNV-1a 해시
  for (int i = 0; i < 4; i++) {
    uint32_t w = uid->unique_id_words[i];
    for (int b = 0; b < 4; b++) { h ^= (w >> (8 * b)) & 0xFF; h *= 16777619UL; }
  }
  cansatNum = (uint16_t)(h ^ (h >> 16));
  snprintf(cansatTag, sizeof(cansatTag), "%04X", cansatNum);
#endif
  snprintf(apSsid, sizeof(apSsid), "%s%s", AP_SSID_PREFIX, cansatTag);
}

void startAccessPoint() {
  apMode = true;
  static const uint8_t CHANNELS[3] = {1, 6, 11};
  uint8_t ch = AP_CHANNEL ? AP_CHANNEL : CHANNELS[cansatNum % 3];
  WiFi.config(IPAddress(192, 168, 4, 1));
  int st = WiFi.beginAP(apSsid, AP_PASSWORD, ch);
  if (st != WL_AP_LISTENING) {
    Log.println(F("[WiFi] AP 시작 실패"));
    wifiText = "NO";
  } else {
    wifiText = cansatTag;          // LED 에 이 캔위성 번호 표시
  }
  delay(2000);
  myIP = WiFi.localIP();
  Log.print(F("[WiFi] AP 모드  SSID: ")); Log.print(apSsid);
  Log.print(F("  PW: ")); Log.print(AP_PASSWORD);
  Log.print(F("  채널: ")); Log.println(ch);
}

bool connectStation() {
  apMode = false;
  Log.print(F("[WiFi] 접속 시도: ")); Log.println(STA_SSID);
  uint32_t t0 = millis();
  // WiFi.begin() 은 내부에서 몇 초간 접속을 기다립니다. 실패하면 다시 시도.
  while (WiFi.begin(STA_SSID, STA_PASSWORD) != WL_CONNECTED) {
    if (millis() - t0 > STA_TIMEOUT_MS) return false;
    Log.print('.');
    delay(1000);
  }
  // IP 할당 대기
  t0 = millis();
  while (WiFi.localIP() == IPAddress(0, 0, 0, 0) && millis() - t0 < 10000) delay(200);
  myIP = WiFi.localIP();
  Log.println();
  wifiText = "STA";
  return true;
}

void setupWifi() {
  if (WiFi.status() == WL_NO_MODULE) {
    Log.println(F("[WiFi] 모듈 응답 없음! (보드 확인)"));
    wifiText = "NO";
    return;
  }
  Log.print(F("[WiFi] 펌웨어: ")); Log.println(WiFi.firmwareVersion());
#if WIFI_MODE == WIFI_MODE_STA
  if (!connectStation()) {
    Log.println(F("[WiFi] 공유기 접속 실패 → AP 모드로 전환"));
    WiFi.disconnect();
    startAccessPoint();
  }
#else
  startAccessPoint();
#endif
  server.begin();
  Log.print(F("[WiFi] 대시보드 주소: http://")); Log.println(myIP);
}

// ============================================================================
//  HTTP 서버
// ============================================================================
void sendHeader(WiFiClient& c, int code, const char* type, long len) {
  c.print(F("HTTP/1.1 "));
  c.print(code);
  c.println(code == 200 ? F(" OK") : F(" Error"));
  c.print(F("Content-Type: ")); c.println(type);
  if (len >= 0) { c.print(F("Content-Length: ")); c.println(len); }
  c.println(F("Access-Control-Allow-Origin: *"));
  c.println(F("Cache-Control: no-store"));
  c.println(F("Connection: close"));
  c.println();
}

void writeAll(WiFiClient& c, const uint8_t* p, size_t len) {
  while (len > 0 && c.connected()) {
    size_t chunk = len > 1024 ? 1024 : len;
    size_t w = c.write(p, chunk);
    if (w == 0) { delay(2); continue; }
    p += w; len -= w;
    serviceGps();
  }
}

void sendText(WiFiClient& c, int code, const char* type, const char* body) {
  size_t len = strlen(body);
  sendHeader(c, code, type, len);
  writeAll(c, (const uint8_t*)body, len);
}

int queryInt(const String& path, const char* key, int def);   // 아래에 있음

// /log?from=번호 → 그 번호부터 최대 120개의 기록을 CSV 로 보냄
// 첫 줄: "# next=다음에 요청할 번호 end=마지막 번호+1 oldest=남아 있는 가장 오래된 번호"
void handleLog(WiFiClient& c, const String& path) {
  uint32_t from = (uint32_t)max(0L, (long)queryInt(path, "from", 0));
  uint32_t oldest = logSeq > LOG_SIZE ? logSeq - LOG_SIZE : 0;
  if (from < oldest || from > logSeq) from = oldest;     // 너무 오래됐거나 보드가 재시작됨
  uint32_t to = min(logSeq, from + 120);

  sendHeader(c, 200, "text/csv", -1);
  char* b = json.buf;            // JSON 버퍼를 빌려 씀 (메모리 절약)
  const size_t CAP = sizeof(json.buf);
  size_t n = 0;
  n += snprintf(b, CAP, "# next=%lu end=%lu oldest=%lu\nseq,t,alt,temp,hum,roll,pitch,acc,fix,sats,lat,lon\n",
                (unsigned long)to, (unsigned long)logSeq, (unsigned long)oldest);
  for (uint32_t s = from; s < to; s++) {
    const LogRec& r = flightLog[s % LOG_SIZE];
    bool fix = r.flags & 1;
    n += sprintf(b + n, "%lu,%u,", (unsigned long)s, (unsigned)r.t);
    appendTenth(b, n, r.alt);  b[n++] = ',';
    appendTenth(b, n, r.temp); b[n++] = ',';
    if (r.hum != 255) n += sprintf(b + n, "%u", (unsigned)r.hum);
    n += sprintf(b + n, ",%d,%d,", (int)r.roll, (int)r.pitch);
    appendFixed(b, n, r.acc / 50.0, 2);
    n += sprintf(b + n, ",%d,%u,", fix ? 1 : 0, (unsigned)(r.flags >> 4));
    if (fix && !isnan(logLat0)) {
      appendFixed(b, n, logLat0 + r.north / 1105400.0, 6);
      b[n++] = ',';
      appendFixed(b, n, logLon0 + r.east / (1113200.0 * cos(logLat0 * DEG_TO_RAD)), 6);
    } else {
      b[n++] = ',';
    }
    b[n++] = '\n';
    if (n > CAP - 128) { writeAll(c, (const uint8_t*)b, n); n = 0; }   // 한 줄은 최대 약 80글자
  }
  if (n) writeAll(c, (const uint8_t*)b, n);
}

void handleCapture(WiFiClient& c) {
  if (!camOk) { sendText(c, 503, "text/plain", "camera not available"); return; }
  uint32_t len = cam.capture(serviceGps);
  if (len == 0) { sendText(c, 500, "text/plain", "capture failed"); return; }

  // JPEG(FFD8 ~ FFD9) 구간만 골라서 전송. 정확한 크기는 끝나야 알 수 있으므로
  // Content-Length 없이 보내고 연결을 닫아 끝을 알립니다.
  sendHeader(c, 200, "image/jpeg", -1);
  static uint8_t out[1024];   // 한 번에 크게 보낼수록 Wi-Fi 전송이 빨라짐
  size_t o = 0;
  uint32_t sent = 0;
  bool inJpeg = false;
  uint8_t prev = 0, cur = 0;

  cam.beginBurst();
  for (uint32_t i = 0; i < len; i++) {
    prev = cur;
    cur = cam.readByte();
    if (!inJpeg) {
      if (prev == 0xFF && cur == 0xD8) { inJpeg = true; out[o++] = 0xFF; out[o++] = 0xD8; }
      continue;
    }
    out[o++] = cur;
    bool eoi = (prev == 0xFF && cur == 0xD9);
    if (o == sizeof(out) || eoi) {
      writeAll(c, out, o);       // CS가 LOW인 동안 Wi-Fi 전송해도 됨 (Wi-Fi는 UART 사용)
      sent += o; o = 0;
    }
    if (eoi) break;
  }
  cam.endBurst();
  photoCount++;
  lastPhotoBytes = sent;
  Log.print(F("[CAM] 사진 전송: ")); Log.print(sent); Log.println(F(" bytes"));
}

// 쿼리스트링에서 값 하나 읽기 ("/res?r=2" → r = 2)
int queryInt(const String& path, const char* key, int def) {
  String k = String(key) + "=";
  int i = path.indexOf(k);
  if (i < 0) return def;
  return path.substring(i + k.length()).toInt();
}

void handleClient() {
  WiFiClient c = server.available();
  if (!c) return;

  // 요청 첫 줄: "GET /path HTTP/1.1"
  String line;
  line.reserve(96);
  uint32_t t0 = millis();
  bool gotLine = false;
  while (c.connected() && millis() - t0 < 1500) {
    if (!c.available()) { serviceGps(); continue; }
    char ch = c.read();
    if (ch == '\n') { gotLine = true; break; }
    if (ch != '\r' && line.length() < 200) line += ch;
  }
  if (!gotLine) { c.stop(); return; }
  // 나머지 헤더는 빈 줄까지 읽으면서, User-Agent 에 "Mobile" 이 있는지만 확인
  // (안드로이드/아이폰 브라우저는 "Mobile" 이 들어감 → 휴대폰 화면 제공)
  static const char MOB[] = "Mobile";
  uint8_t mobMatch = 0;
  bool isMobile = false;
  int blank = 0;
  t0 = millis();
  while (c.connected() && millis() - t0 < 500 && blank < 2) {
    if (!c.available()) continue;
    char ch = c.read();
    if (ch == '\n') blank++;
    else if (ch != '\r') blank = 0;
    if (!isMobile) {
      mobMatch = (ch == MOB[mobMatch]) ? mobMatch + 1 : (ch == MOB[0] ? 1 : 0);
      if (mobMatch == sizeof(MOB) - 1) isMobile = true;
    }
  }

  int s1 = line.indexOf(' ');
  int s2 = line.indexOf(' ', s1 + 1);
  String path = (s1 > 0 && s2 > s1) ? line.substring(s1 + 1, s2) : String("/");

  bool wantMobile = (path == "/m" || path == "/m/") || ((path == "/" || path.startsWith("/index")) && isMobile);
  bool wantPc = (path == "/pc") || ((path == "/" || path.startsWith("/index")) && !isMobile);
  if (wantMobile || wantPc) {
    const char* page = wantMobile ? MOBILE_HTML : DASHBOARD_HTML;
    size_t len = strlen(page);
    sendHeader(c, 200, "text/html; charset=utf-8", len);
    writeAll(c, (const uint8_t*)page, len);
  } else if (path.startsWith("/data")) {
    buildTelemetryJson();
    sendText(c, 200, "application/json", json.buf);
  } else if (path.startsWith("/capture")) {
    handleCapture(c);
  } else if (path.startsWith("/zero")) {
    calibrateGround();
    sendText(c, 200, "application/json", "{\"ok\":true}");
  } else if (path.startsWith("/log")) {
    handleLog(c, path);
  } else if (path.startsWith("/res")) {
    int r = constrain(queryInt(path, "r", 1), 0, 3);
    if (camOk) cam.setResolution(r);
    sendText(c, 200, "application/json", camOk ? "{\"ok\":true}" : "{\"ok\":false}");
  } else {
    sendText(c, 404, "text/plain", "not found");
  }
  delay(1);
  c.stop();
}

// ============================================================================
//  I2C 스캔 (배선 확인용)
// ============================================================================
void scanI2C() {
  Log.print(F("[I2C] 발견된 주소:"));
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) { Log.print(F(" 0x")); Log.print(a, HEX); }
  }
  Log.println();
  Log.println(F("      (0x30=카메라, 0x38=AHT20, 0x76/0x77=BMP280, 0x68=MPU6050)"));
}

void printStatus() {
  Log.print(F("[TLM] alt=")); Log.print(tlm.altitude, 2);
  Log.print(F("m P=")); Log.print(tlm.pressure, 2);
  Log.print(F("hPa T=")); Log.print(tlm.ahtTemp, 1);
  Log.print(F("C H=")); Log.print(tlm.humidity, 0);
  Log.print(F("% roll=")); Log.print(tlm.roll, 0);
  Log.print(F(" pitch=")); Log.print(tlm.pitch, 0);
  Log.print(F(" GPS sats=")); Log.print(gps.satellites.value());
  if (gps.location.isValid()) {
    Log.print(F(" ")); Log.print(gps.location.lat(), 6);
    Log.print(F(",")); Log.print(gps.location.lng(), 6);
  } else if (gps.charsProcessed() < 10) {
    Log.print(F(" (GPS 데이터 없음: 배선 확인)"));
  }
  Log.print(F(" state=")); Log.println(STATE_NAMES[flightState]);
}

// ============================================================================
//  setup / loop
// ============================================================================
void updateStatusLed() {
  bool beat = (millis() / 500) % 2;
  bool ok[5] = {ahtOk, bmpOk, mpuOk, camOk, gps.charsProcessed() > 0};
  statusLed.show(wifiText, ok, beat);   // 긴 글자는 자동으로 흘러가며 표시
}

void setup() {
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 2000) {}   // USB 없이도 부팅되도록 최대 2초만 대기
  statusLed.begin();   // LED 매트릭스에 "..." 표시
  makeCansatName();
  Log.println(F("\n===== CanSat R4 부팅 ====="));
  Log.print(F("[ID] 이 캔위성 이름: ")); Log.println(apSsid);

  Serial1.begin(GPS_BAUD);
  // 주의: UNO R4 에서 Wire.setClock() 을 호출하면 I2C 장치가 안 잡히는 경우가 있어
  //       호출하지 않습니다 (기본값이 이미 100kHz).
  Wire.begin();
  SPI.begin();
  delay(500);   // 전원 인가 직후 센서·카메라가 깨어날 시간

  scanI2C();

  // AHT20
  ahtOk = aht.begin();
  Log.println(ahtOk ? F("[OK] AHT20") : F("[실패] AHT20 (0x38)"));

  // BMP280 (모듈마다 0x77 또는 0x76, 칩 ID 0x58=BMP280 / 0x60=BME280)
  const uint8_t addrs[2] = {0x77, 0x76};
  for (uint8_t i = 0; i < 2 && !bmpOk; i++) {
    if (bmp.begin(addrs[i], BMP280_CHIPID) || bmp.begin(addrs[i], 0x60)) {
      bmpOk = true;
      bmpAddr = addrs[i];
    }
  }
  if (bmpOk) {
    bmp.setSampling(Adafruit_BMP280::MODE_NORMAL,
                    Adafruit_BMP280::SAMPLING_X2,     // 온도
                    Adafruit_BMP280::SAMPLING_X16,    // 기압
                    Adafruit_BMP280::FILTER_X4,
                    Adafruit_BMP280::STANDBY_MS_1);
    Log.print(F("[OK] BMP280 @0x")); Log.println(bmpAddr, HEX);
  } else {
    Log.println(F("[실패] BMP280 (0x76/0x77)"));
  }

  // MPU6050
  mpuOk = mpuBegin();
  if (mpuOk) {
    Log.print(F("[OK] MPU6050 WHO_AM_I=0x")); Log.println(mpuWhoAmI, HEX);
    Log.println(F("     자이로 보정 중... 움직이지 마세요"));
    mpuCalibrateGyro();
  } else {
    Log.println(F("[실패] MPU6050 (0x68)"));
  }

  // 카메라
  uint8_t camErr = cam.begin(CAM_DEFAULT_RES);
  camOk = (camErr == 0);
  if (camOk) { Log.print(F("[OK] ArduCAM OV2640 ")); Log.println(ArduCamMini::resName(cam.resolution())); }
  else if (camErr == 1) Log.println(F("[실패] 카메라 SPI (CS=D10, D11~D13 배선 확인)"));
  else Log.println(F("[실패] 카메라 I2C (SDA/SCL 배선 확인)"));

  // 지상 기준 기압
  delay(200);
  calibrateGround();
  Log.print(F("[OK] 지상 기준 기압: ")); Log.print(groundPressure, 2); Log.println(F(" hPa"));

  setupWifi();
  updateAht();
  Log.println(F("===== 준비 완료 ====="));
}

void loop() {
  static uint32_t tImu = 0, tBaro = 0, tAht = 0, tSer = 0, tLed = 0, tLog = 0;
  uint32_t now = millis();

  serviceGps();

  if (now - tImu >= IMU_PERIOD_MS)   { tImu = now;  updateImu(); }
  if (now - tBaro >= BARO_PERIOD_MS) { tBaro = now; updateBaro(); }
  if (now - tAht >= AHT_PERIOD_MS)   { tAht = now;  updateAht(); }
  if (now - tSer >= SERIAL_PERIOD_MS){ tSer = now;  printStatus(); }
  if (now - tLed >= 120)             { tLed = now;  updateStatusLed(); }
  if (now - tLog >= LOG_PERIOD_MS)   { tLog = now;  recordLog(); }

  handleClient();
}
