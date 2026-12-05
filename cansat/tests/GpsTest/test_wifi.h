// ============================================================================
//  점검 예제용 Wi-Fi 도우미 (PartsTest, GpsTest 에 같은 파일이 들어 있어요)
//
//  캔위성이 직접 Wi-Fi 를 만들고(AP), 휴대폰이 접속하면 결과 화면을 보내 줍니다.
//    Wi-Fi 이름: CANSAT-번호 (스티커 번호 = CANSAT_ID)   비밀번호: cansat1234
//    주소: 192.168.4.1
// ============================================================================
#pragma once
#include <WiFiS3.h>

const char* TEST_WIFI_PASSWORD = "cansat1234";

WiFiServer testServer(80);
char testSsid[20];
bool testWifiOk = false;

// Wi-Fi 시작. 번호에 따라 채널 1/6/11 로 나눠서 여러 대가 덜 부딪히게 함 (완성 코드와 같은 규칙)
bool startTestWifi(int id) {
  snprintf(testSsid, sizeof(testSsid), "CANSAT-%02d", id);
  if (WiFi.status() == WL_NO_MODULE) {
    Serial.println("[Wi-Fi] 모듈 응답 없음! 휴대폰 화면 없이 계속합니다");
    return false;
  }
  static const uint8_t CHANNELS[3] = {1, 6, 11};
  WiFi.config(IPAddress(192, 168, 4, 1));
  if (WiFi.beginAP(testSsid, TEST_WIFI_PASSWORD, CHANNELS[id % 3]) != WL_AP_LISTENING) {
    Serial.println("[Wi-Fi] 시작 실패! 휴대폰 화면 없이 계속합니다");
    return false;
  }
  delay(1500);
  testServer.begin();
  testWifiOk = true;
  Serial.print("[Wi-Fi] 휴대폰에서 '"); Serial.print(testSsid);
  Serial.print("' (비밀번호 "); Serial.print(TEST_WIFI_PASSWORD);
  Serial.println(") 에 접속 → 브라우저에 192.168.4.1");
  return true;
}

// 들어온 요청이 있으면 주소(예: "/data")를 돌려줌. 없으면 false
// 요청 머리말을 빈 줄까지 다 읽어 줘야 브라우저가 답장을 잘 받아요
bool nextTestRequest(WiFiClient& client, String& path) {
  if (!testWifiOk) return false;
  client = testServer.available();
  if (!client) return false;
  String line = "";
  bool firstDone = false;
  int lineLength = 0;
  unsigned long t0 = millis();
  while (client.connected() && millis() - t0 < 1500) {
    if (!client.available()) continue;
    char c = client.read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (!firstDone) firstDone = true;
      else if (lineLength == 0) break;           // 빈 줄 = 요청 끝
      lineLength = 0;
      continue;
    }
    if (!firstDone && line.length() < 120) line += c;
    lineLength++;
  }
  // "GET /data HTTP/1.1" 에서 가운데 주소만 꺼내기
  int s1 = line.indexOf(' ');
  int s2 = line.indexOf(' ', s1 + 1);
  if (s1 < 0 || s2 < 0) { client.stop(); return false; }
  path = line.substring(s1 + 1, s2);
  return true;
}

void sendTestReply(WiFiClient& client, const char* type, const char* body) {
  size_t len = strlen(body);
  client.print("HTTP/1.1 200 OK\r\nContent-Type: ");
  client.print(type);
  client.print("\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: ");
  client.print((unsigned long)len);
  client.print("\r\n\r\n");
  // 큰 글을 조금씩 나눠 보내기
  for (size_t i = 0; i < len; i += 512) {
    size_t n = len - i < 512 ? len - i : 512;
    client.write((const uint8_t*)body + i, n);
  }
  delay(2);
  client.stop();
}
