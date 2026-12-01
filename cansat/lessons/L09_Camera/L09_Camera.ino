// ============================================================================
//  9차시. 캔위성 카메라 — 사진 찍어서 휴대폰으로 보내기
//
//  배울 것
//    - 카메라는 I2C 로 "설정"하고, SPI 로 "사진 데이터"를 받는다 (통신 2가지를 함께 사용)
//    - 사진은 JPEG 형식: FF D8 로 시작해서 FF D9 로 끝나는 숫자(바이트)들의 묶음
//    - 큰 데이터를 조금씩 나눠서 Wi-Fi 또는 USB 시리얼로 보내기
//
//  이 폴더의 다른 탭(arducam_mini.h, ov2640_regs.h)은 카메라 드라이버예요. 그대로 두세요.
//  연결: 카메라 CS → D10,  MOSI → D11,  MISO → D12,  SCK → D13  (쉴드 SPI 단자)
//        카메라 SDA/SCL → 쉴드 IIC 단자
//  사용법 1 (Wi-Fi): TEAM_NUMBER 바꾸기 → 업로드 → "CANSAT-조번호" 연결 → 브라우저에 http://192.168.4.1
//  사용법 2 (USB):   업로드 → 시리얼 모니터 닫기 → 크롬으로 serial_camera.html 열기 → [연결] → [찰칵!]
//                    시리얼 모니터에서 h 를 보내면 사진의 숫자(FF D8 …)를 볼 수 있어요
// ============================================================================
#include <WiFiS3.h>
#include <Wire.h>
#include <SPI.h>
#include "arducam_mini.h"

#define TEAM_NUMBER 1           // 👉 우리 조 번호로 바꾸세요!

char ssid[20];
WiFiServer server(80);
ArduCamMini camera(10);         // CS 핀 = D10
int photoCount = 0;
bool wifiOk = false;

void setup() {
  Serial.begin(115200);
  Wire.begin();
  SPI.begin();
  delay(500);

  // 카메라 시작 (해상도 1 = 320x240).  0=160x120, 2=640x480, 3=800x600
  int err = camera.begin(1);
  if (err == 0) Serial.println("카메라 준비 완료!");
  else if (err == 1) Serial.println("카메라 SPI 연결 확인 (D10~D13)");
  else Serial.println("카메라 I2C 연결 확인 (SDA/SCL)");

  sprintf(ssid, "CANSAT-%02d", TEAM_NUMBER);
  if (WiFi.status() == WL_NO_MODULE) {
    Serial.println("Wi-Fi 모듈 응답 없음! 보드를 다시 꽂아 보세요");
    return;
  }
  WiFi.config(IPAddress(192, 168, 4, 1));
  if (WiFi.beginAP(ssid, "cansat1234") != WL_AP_LISTENING) {
    Serial.println("Wi-Fi 시작 실패! RESET 버튼을 눌러 보세요");
    return;
  }
  delay(2000);
  server.begin();
  wifiOk = true;
  Serial.print("Wi-Fi: "); Serial.print(ssid);
  Serial.print("  →  http://"); Serial.println(WiFi.localIP());
  Serial.println("시리얼 모니터에 h 를 보내면 사진 숫자를, serial_camera.html 로는 사진을 볼 수 있어요");
}

// 브라우저가 보낸 요청을 끝까지 읽기.  첫 줄(예: "GET /photo HTTP/1.1")을 돌려줌
// 나머지 줄(머리말)도 빈 줄이 나올 때까지 읽어 줘야 브라우저가 답장을 잘 받아요.
String readRequest(WiFiClient& client) {
  String first = "";
  bool firstDone = false;
  int lineLength = 0;
  unsigned long t0 = millis();
  while (client.connected() && millis() - t0 < 2000) {
    if (!client.available()) continue;
    char c = client.read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (!firstDone) firstDone = true;
      else if (lineLength == 0) break;      // 빈 줄 = 요청 끝
      lineLength = 0;
      continue;
    }
    if (!firstDone && first.length() < 100) first += c;
    lineLength++;
  }
  return first;
}

// 사진 찍어서 out 으로 보내기 (out = Wi-Fi 손님 또는 USB 시리얼)
// 보낸 바이트 수를 돌려줌. 0 이면 실패
uint32_t streamPhoto(Print& out) {
  uint32_t length = camera.capture(nullptr);      // 찰칵! 사진 크기(바이트) 를 돌려줌
  if (length == 0) return 0;

  uint8_t buffer[512];      // 512 바이트씩 나눠서 보내기
  int count = 0;
  uint8_t before = 0, now = 0;
  bool started = false;
  uint32_t sent = 0;

  camera.beginBurst();
  for (uint32_t i = 0; i < length; i++) {
    before = now;
    now = camera.readByte();
    if (!started) {                                    // JPEG 시작(FF D8) 찾기
      if (before == 0xFF && now == 0xD8) { started = true; buffer[0] = 0xFF; buffer[1] = 0xD8; count = 2; }
      continue;
    }
    buffer[count++] = now;
    bool end = (before == 0xFF && now == 0xD9);        // JPEG 끝(FF D9)
    if (count == 512 || end) {
      out.write(buffer, count);
      sent += count;
      count = 0;
    }
    if (end) break;
  }
  camera.endBurst();

  photoCount++;
  return sent;
}

void printSize(uint32_t sent) {
  Serial.print("사진 #"); Serial.print(photoCount);
  Serial.print("  크기: "); Serial.print(sent); Serial.println(" 바이트");
}

// Wi-Fi 로 사진 보내기
void sendPhoto(WiFiClient& client) {
  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: image/jpeg");
  client.println("Connection: close");
  client.println();
  printSize(streamPhoto(client));
}

// 시리얼 모니터에서 사진의 "숫자" 앞부분만 보기 (h 입력)
// 처음 32 바이트만 16진수로 찍고, 나머지는 개수만 셉니다
class HexPeek : public Print {
public:
  uint32_t n = 0;
  uint8_t last2[2] = {0, 0};
  size_t write(uint8_t b) override {
    if (n < 32) {
      if (b < 0x10) Serial.print('0');
      Serial.print(b, HEX); Serial.print(n % 16 == 15 ? "\n" : " ");
    }
    last2[0] = last2[1]; last2[1] = b;
    n++;
    return 1;
  }
  using Print::write;
};

// USB 시리얼로 들어온 명령 처리
//   c : 사진을 찍어서 시리얼로 보내기 (serial_camera.html 이 받아서 보여 줌)
//   h : 사진 앞부분 숫자를 시리얼 모니터에 보여 주기
void handleSerial() {
  if (!Serial.available()) return;
  char cmd = Serial.read();
  if (cmd == 'c') {
    Serial.println("JPEG_START");          // 여기서부터 사진이에요 (표시)
    uint32_t sent = streamPhoto(Serial);
    Serial.println();
    Serial.println("JPEG_END");            // 사진 끝 (표시)
    if (sent == 0) Serial.println("사진 찍기 실패! 카메라 연결 확인");
    else printSize(sent);
  } else if (cmd == 'h') {
    HexPeek peek;
    uint32_t sent = streamPhoto(peek);
    if (sent == 0) { Serial.println("사진 찍기 실패! 카메라 연결 확인"); return; }
    Serial.println("...");
    Serial.print("마지막 두 숫자: ");
    Serial.print(peek.last2[0], HEX); Serial.print(' '); Serial.println(peek.last2[1], HEX);
    printSize(sent);
    Serial.println("FF D8 로 시작해서 FF D9 로 끝나면 JPEG 사진이에요!");
  }
}

void loop() {
  handleSerial();                // USB 로 온 명령 먼저 확인
  if (!wifiOk) return;

  WiFiClient client = server.available();
  if (!client) return;
  String request = readRequest(client);
  if (request.length() == 0) { client.stop(); return; }   // 빈 접속은 무시
  Serial.print("요청: "); Serial.println(request);

  if (request.indexOf("GET /photo") >= 0) {
    sendPhoto(client);
  } else {
    // 사진을 보여 주는 웹페이지
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: text/html; charset=utf-8");
    client.println("Connection: close");
    client.println();
    client.println("<html><head><meta name='viewport' content='width=device-width'></head>"
                   "<body style='font-family:sans-serif;text-align:center;background:#0f1419;color:#eee'>");
    client.print("<h2>📷 "); client.print(ssid); client.println("</h2>");
    // 주소 뒤에 시간을 붙여서 매번 새 사진을 받아 오게 함
    client.println("<img id='p' style='width:100%;max-width:640px;background:#000' src='/photo'>");
    client.println("<p><button style='font-size:28px;padding:16px 40px' "
                   "onclick=\"p.src='/photo?'+Date.now()\">찰칵!</button></p>");
    client.println("</body></html>");
  }
  delay(10);
  client.stop();

  // 👉 도전 1: setup 의 camera.begin(1) 숫자를 바꿔 해상도를 바꿔 보세요. 사진 크기와 속도는?
  // 👉 도전 2: 웹페이지에 "5초마다 자동 촬영" 기능을 넣어 보세요.
  //            힌트: <script>setInterval(()=>p.src='/photo?'+Date.now(), 5000)</script>
  // 👉 도전 3: 웹페이지에 지금까지 찍은 사진 수(photoCount)를 보여 주세요.
}
