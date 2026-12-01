// ============================================================================
//  8차시. 휴대폰으로 센서 값 받기 — 나만의 지상국 만들기
//
//  배울 것
//    - 지금까지 배운 센서(온습도, 기압/고도, 기울기, GPS)를 한 코드에 합치기
//    - Wi-Fi 웹페이지로 센서 값 보여 주기 (1초마다 자동 새로고침)
//    - 이것이 캔위성 "텔레메트리"(원격 측정)의 기본 원리!
//
//  라이브러리: Adafruit AHTX0, Adafruit BMP280 Library, TinyGPSPlus
//  연결: 모든 I2C 센서 → IIC 단자,  GPS TX → D0
//  사용법: TEAM_NUMBER 바꾸기 → 업로드 → 휴대폰 Wi-Fi "CANSAT-조번호" 연결 → 192.168.4.1
// ============================================================================
#include <WiFiS3.h>
#include <Wire.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>
#include <TinyGPSPlus.h>

#define TEAM_NUMBER 1           // 👉 우리 조 번호로 바꾸세요!

char ssid[20];
WiFiServer server(80);
Adafruit_AHTX0 aht;
Adafruit_BMP280 bmp;
TinyGPSPlus gps;
const int MPU = 0x68;

float groundPressure = 1013.25;
float temperature, humidity, pressure, altitude, maxAltitude = 0, roll, pitch;

// 센서에서 2바이트(높은 자리 → 낮은 자리 순서)를 읽어 하나의 숫자로 합치기
int16_t read16() {
  int16_t high = Wire.read();
  int16_t low  = Wire.read();
  return (high << 8) | low;
}

// ---------- 센서 읽기 (3~6차시에서 배운 코드) ----------
void readSensors() {
  sensors_event_t h, t;
  aht.getEvent(&h, &t);
  temperature = t.temperature;
  humidity = h.relative_humidity;

  pressure = bmp.readPressure() / 100.0;
  altitude = 44330.0 * (1.0 - pow(pressure / groundPressure, 0.1903));
  if (altitude > maxAltitude) maxAltitude = altitude;

  Wire.beginTransmission(MPU);
  Wire.write(0x3B);
  Wire.endTransmission(false);
  Wire.requestFrom(MPU, 6);
  float ax = read16() / 16384.0;
  float ay = read16() / 16384.0;
  float az = read16() / 16384.0;
  roll  = atan2(ay, az) * 180.0 / PI;
  pitch = atan2(-ax, sqrt(ay * ay + az * az)) * 180.0 / PI;
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(9600);       // GPS
  Wire.begin();
  delay(500);

  aht.begin();
  if (!bmp.begin(0x77)) bmp.begin(0x76);
  Wire.beginTransmission(MPU); Wire.write(0x6B); Wire.write(0); Wire.endTransmission();

  // 지금 위치를 0m 기준으로
  delay(500);
  float sum = 0;
  for (int i = 0; i < 20; i++) { sum += bmp.readPressure() / 100.0; delay(50); }
  groundPressure = sum / 20;

  sprintf(ssid, "CANSAT-%02d", TEAM_NUMBER);
  WiFi.config(IPAddress(192, 168, 4, 1));
  WiFi.beginAP(ssid, "cansat1234");
  delay(2000);
  server.begin();
  Serial.print("Wi-Fi: "); Serial.print(ssid); Serial.println("  →  192.168.4.1");
}

// 한 줄짜리 표 만들기 도우미
void row(WiFiClient& c, const char* name, float value, const char* unit, int digits = 1) {
  c.print("<tr><td>"); c.print(name); c.print("</td><td><b>");
  c.print(value, digits); c.print("</b> "); c.print(unit); c.println("</td></tr>");
}

void loop() {
  while (Serial1.available()) gps.encode(Serial1.read());   // GPS 는 항상 읽어 두기

  WiFiClient client = server.available();
  if (!client) return;
  client.readStringUntil('\n');      // 요청 내용은 이번엔 사용 안 함

  readSensors();

  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: text/html; charset=utf-8");
  client.println("Connection: close");
  client.println();
  client.println("<html><head><meta name='viewport' content='width=device-width'>");
  client.println("<meta http-equiv='refresh' content='1'>");     // 1초마다 새로고침
  client.println("<style>body{font-family:sans-serif;font-size:22px;background:#0f1419;color:#eee}"
                 "td{padding:6px 12px}b{font-size:30px;color:#4fa3ff}</style></head><body>");
  client.print("<h2>🛰 "); client.print(ssid); client.println("</h2><table>");
  row(client, "고도", altitude, "m");
  row(client, "최고 고도", maxAltitude, "m");
  row(client, "온도", temperature, "°C");
  row(client, "습도", humidity, "%");
  row(client, "기압", pressure, "hPa");
  row(client, "Roll", roll, "°");
  row(client, "Pitch", pitch, "°");
  row(client, "위성 수", gps.satellites.value(), "개", 0);
  if (gps.location.isValid()) {
    client.print("<tr><td>위치</td><td>");
    client.print(gps.location.lat(), 6); client.print(", ");
    client.print(gps.location.lng(), 6); client.println("</td></tr>");
  }
  client.println("</table></body></html>");
  delay(10);
  client.stop();

  // 👉 도전 1: 고도가 10m 를 넘으면 글자를 빨간색으로 표시해 보세요.
  // 👉 도전 2: "/zero" 주소로 접속하면 지금 위치를 다시 0m 로 맞추게 해 보세요.  (7차시 참고)
  // 👉 도전 3: 비행 상태(대기/상승/하강)를 판단해서 웹페이지에 보여 주세요.
}
