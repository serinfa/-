// ============================================================================
//  7차시. 캔위성 Wi-Fi 만들기 — 휴대폰으로 LED 켜고 끄기
//
//  배울 것
//    - 보드가 직접 Wi-Fi(핫스팟, AP 모드)를 만들 수 있다
//    - 휴대폰 브라우저가 보드에 "요청"을 보내면, 보드가 웹페이지로 "응답"한다 (웹 서버)
//    - 주소(/on, /off)에 따라 다른 일을 하게 만들기
//
//  사용법
//    1) TEAM_NUMBER 를 우리 조 번호로 바꾸고 업로드  ← 꼭! (다른 조와 이름이 겹치면 안 돼요)
//    2) 휴대폰 Wi-Fi 에서 "CANSAT-조번호" 에 연결 (비밀번호 cansat1234)
//    3) 휴대폰 브라우저 주소창에  192.168.4.1  입력
// ============================================================================
#include <WiFiS3.h>
#include "Arduino_LED_Matrix.h"

#define TEAM_NUMBER 1           // 👉 우리 조 번호로 바꾸세요! (1 ~ 99)

char ssid[20];
const char* password = "cansat1234";   // 8글자 이상

WiFiServer server(80);          // 80번 = 웹 서버 기본 번호
ArduinoLEDMatrix matrix;

uint8_t allOn[8][12];
uint8_t allOff[8][12];

void setup() {
  Serial.begin(115200);
  matrix.begin();
  memset(allOn, 1, sizeof(allOn));
  memset(allOff, 0, sizeof(allOff));

  sprintf(ssid, "CANSAT-%02d", TEAM_NUMBER);    // 예: CANSAT-01
  WiFi.config(IPAddress(192, 168, 4, 1));
  WiFi.beginAP(ssid, password);
  delay(2000);
  server.begin();

  Serial.print("Wi-Fi 이름: ");
  Serial.println(ssid);
  Serial.println("휴대폰 브라우저에서 192.168.4.1 접속!");
}

void loop() {
  WiFiClient client = server.available();      // 누가 접속했나?
  if (!client) return;                         // 아무도 없으면 다시 처음으로

  // 요청 첫 줄 읽기.  예: "GET /on HTTP/1.1"
  String request = client.readStringUntil('\n');
  Serial.print("요청: ");
  Serial.println(request);

  // 주소에 따라 할 일 정하기
  String message = "버튼을 눌러 보세요";
  if (request.indexOf("GET /on") >= 0) {
    matrix.renderBitmap(allOn, 8, 12);
    message = "LED 를 켰어요 💡";
  } else if (request.indexOf("GET /off") >= 0) {
    matrix.renderBitmap(allOff, 8, 12);
    message = "LED 를 껐어요";
  }

  // 응답 보내기: HTTP 머리말 + 빈 줄 + 웹페이지(HTML)
  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: text/html; charset=utf-8");
  client.println("Connection: close");
  client.println();
  client.println("<html><head><meta name='viewport' content='width=device-width'></head>");
  client.println("<body style='font-family:sans-serif;text-align:center;font-size:24px'>");
  client.print("<h2>");
  client.print(ssid);
  client.println("</h2>");
  client.print("<p>");
  client.print(message);
  client.println("</p>");
  client.println("<p><a href='/on'><button style='font-size:30px;padding:20px'>켜기</button></a>");
  client.println("<a href='/off'><button style='font-size:30px;padding:20px'>끄기</button></a></p>");
  client.println("</body></html>");

  delay(10);
  client.stop();      // 연결 끊기

  // 👉 도전 1: 웹페이지 글자 색이나 배경색을 바꿔 보세요.  (style='background:skyblue')
  // 👉 도전 2: "/heart" 주소를 만들어 1차시의 하트 그림이 나오게 해 보세요.
  // 👉 도전 3: 웹페이지에 지금까지 접속한 횟수를 보여 주세요.
}
