// ============================================================================
//  캔위성 GPS 점검 (GpsTest) — NEO-7M
//
//  GPS 는 연결이 맞아도 위치를 잡을 때까지 1~5분 걸려요. 그래서 따로 검사합니다.
//  1초마다 상태를 알려 주고, LED 매트릭스에도 결과를 보여 줘요.
//
//  연결: GPS TX → 보드 D0(RX),  GPS RX → D1(TX, 없어도 됨),  VCC → 5V,  GND → GND
//  사용법
//    1) 아래 CANSAT_ID 를 스티커 번호로 바꾸고, 이 폴더(GpsTest)째 Arduino IDE 로 열어 업로드
//    2) 하늘이 보이는 곳(창가, 야외)에 두기
//    3) 휴대폰: Wi-Fi 'CANSAT-번호' (비밀번호 cansat1234) 에 접속 → 브라우저에 192.168.4.1
//       PC: 시리얼 모니터 115200. r 을 보내면 GPS 원래 문장($GPGGA …)을 보고/숨길 수 있어요
//
//  LED 매트릭스 (USB 없이 배터리만 꽂아도 볼 수 있어요)
//    켜면 1초 모두 켜짐(LED 점검) → 2초 캔위성 번호 → 아래 상태
//    [✗ 깜빡임]        GPS 글자가 안 들어옴 → 배선(TX→D0), 전원 확인
//    [✗ 계속]          글자는 오는데 깨짐 → 속도(9600) 확인
//    [숫자 + 도는 점]  연결은 정상, 위치 찾는 중 (숫자 = 잡은 위성 수)
//    [✓] ↔ [숫자]      위치 잡음! 정상 (숫자 = 잡은 위성 수)
//
//  필요한 라이브러리: TinyGPSPlus
//  test_wifi.h 탭은 Wi-Fi 도우미예요. 지우지 마세요.
// ============================================================================
#include <Arduino_LED_Matrix.h>
#include <TinyGPSPlus.h>
#include "test_wifi.h"

#define CANSAT_ID 1              // 👉 스티커 번호로 바꾸세요! (1~99)  Wi-Fi 이름 = CANSAT-01

const long GPS_BAUD = 9600;

ArduinoLEDMatrix matrix;
TinyGPSPlus gps;
bool showRaw = false;

enum GpsState { NO_DATA, BAD_DATA, SEARCHING, FIXED };
GpsState state = NO_DATA;
unsigned long lastCharTime = 0;     // 마지막으로 글자가 들어온 시각
unsigned long firstFixTime = 0;     // 처음 위치를 잡은 시각 (0 = 아직)
String nmeaLine = "";               // 지금 받는 중인 GPS 문장
String lastGGA = "";                // 마지막 $GPGGA 문장 (휴대폰 화면에 보여 줌)
void handleWeb();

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

// ---------------------------------------------------------------- 휴대폰 화면
const char* stateCode() {
  switch (state) { case NO_DATA: return "NO_DATA"; case BAD_DATA: return "BAD_DATA";
                   case SEARCHING: return "SEARCHING"; default: return "FIXED"; }
}

String buildJson() {
  bool fix = (state == FIXED);
  String j = "{\"name\":\"";
  j += testSsid;
  j += "\",\"state\":\"" + String(stateCode()) + "\",\"sats\":" + String(satellites());
  j += ",\"uptime\":" + String(millis() / 1000);
  j += ",\"first_fix\":" + (firstFixTime ? String(firstFixTime / 1000) : String("null"));
  j += ",\"chars\":" + String(gps.charsProcessed()) + ",\"good\":" + String(gps.passedChecksum()) +
       ",\"bad\":" + String(gps.failedChecksum());
  j += ",\"lat\":" + (fix ? String(gps.location.lat(), 6) : String("null"));
  j += ",\"lng\":" + (fix ? String(gps.location.lng(), 6) : String("null"));
  j += ",\"alt\":" + (fix && gps.altitude.isValid() ? String(gps.altitude.meters(), 1) : String("null"));
  j += ",\"hdop\":" + (gps.hdop.isValid() ? String(gps.hdop.hdop(), 1) : String("null"));
  String t = "null";
  if (gps.time.isValid()) {
    char buf[12];
    snprintf(buf, sizeof(buf), "\"%02d:%02d:%02d\"", (gps.time.hour() + 9) % 24, gps.time.minute(), gps.time.second());
    t = buf;
  }
  j += ",\"time\":" + t;
  j += ",\"nmea\":\"" + lastGGA + "\"}";
  return j;
}

const char PAGE[] = R"HTML(<!doctype html><html lang="ko"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>GPS 점검</title>
<style>
:root{--bg:#f4f2ec;--card:#fff;--ink:#1d2433;--soft:#5b6475;--line:#e2ded4;--ok:#1d8a4c;--wait:#2f6fde;--bad:#c63b3b}
@media(prefers-color-scheme:dark){:root{--bg:#12161d;--card:#1c222c;--ink:#e9ecf1;--soft:#9aa3b2;--line:#2d3542;--ok:#47c07d;--wait:#5b92f0;--bad:#ef6a6a}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.5 system-ui,sans-serif}
main{max-width:560px;margin:0 auto;padding:16px}
h1{font-size:22px;margin:0 0 12px}
.st{border-radius:16px;padding:18px;color:#fff;margin-bottom:14px}
.st b{display:block;font-size:24px}.st p{margin:4px 0 0;font-size:15px;opacity:.95}
.FIXED{background:var(--ok)}.SEARCHING{background:var(--wait)}.NO_DATA,.BAD_DATA{background:var(--bad)}.NONE{background:var(--soft)}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.v{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:10px}
.v span{display:block;color:var(--soft);font-size:13px}.v b{font-size:20px;word-break:break-all}
.wide{grid-column:1/3}
.v b.sats{font-size:48px;font-weight:800;line-height:1}
pre{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:10px;font-size:12px;white-space:pre-wrap;word-break:break-all;margin:8px 0 0}
.foot{color:var(--soft);font-size:13px;margin-top:12px}
</style></head><body><main>
<h1 id="name">GPS 점검</h1>
<div class="st NONE" id="st"><b>연결 중…</b><p></p></div>
<div class="grid">
<div class="v"><span>잡은 위성</span><b class="sats" id="sats">-</b></div>
<div class="v"><span>첫 위치까지</span><b id="ff">-</b><span id="up"></span></div>
<div class="v wide"><span>위도, 경도</span><b id="pos">-</b></div>
<div class="v"><span>높이</span><b id="alt">-</b></div>
<div class="v"><span>정확도 (HDOP)</span><b id="hdop">-</b></div>
<div class="v"><span>한국 시각</span><b id="time">-</b></div>
<div class="v"><span>받은 문장 (정상/깨짐)</span><b id="cnt">-</b></div>
</div>
<pre id="nmea">GPS 원래 문장이 여기에 나와요</pre>
<p class="foot">하늘이 보이는 곳에 두세요. 처음 위치를 잡는 데 1~5분 걸려요.</p>
</main><script>
const $=id=>document.getElementById(id);
const TXT={
 NO_DATA:['✗ GPS 글자가 안 들어와요','GPS TX → D0, VCC → 5V, GND 배선을 확인하세요.'],
 BAD_DATA:['✗ 글자가 깨져서 와요','GPS 속도가 9600 인지 확인하세요.'],
 SEARCHING:['연결 정상 · 위치 찾는 중','배선은 정상이에요. 하늘이 보이는 곳에서 기다리세요.'],
 FIXED:['✓ 위치를 잡았어요','GPS 가 정상이에요!']};
function hd(h){return h===null?'-':h+(h<2?' 좋음':h<5?' 보통':' 나쁨')}
async function load(){
 try{
  const d=await (await fetch('/data')).json();
  $('name').textContent=d.name+' GPS 점검';
  const s=$('st');s.className='st '+d.state;
  s.innerHTML='<b>'+TXT[d.state][0]+'</b><p>'+TXT[d.state][1]+'</p>';
  $('sats').textContent=d.sats;
  $('ff').textContent=d.first_fix===null?'아직':d.first_fix+'초';
  $('up').textContent='켜진 지 '+d.uptime+'초';
  $('pos').textContent=d.lat===null?'-':d.lat+', '+d.lng;
  $('alt').textContent=d.alt===null?'-':d.alt+' m';
  $('hdop').textContent=hd(d.hdop);
  $('time').textContent=d.time||'-';
  $('cnt').textContent=d.good+' / '+d.bad;
  if(d.nmea)$('nmea').textContent=d.nmea;
 }catch(e){const s=$('st');s.className='st NONE';s.innerHTML='<b>연결 끊김</b><p>Wi-Fi 연결을 확인하세요.</p>';}
}
load();setInterval(load,1000);
</script></body></html>)HTML";

void handleWeb() {
  WiFiClient client;
  String path;
  if (!nextTestRequest(client, path)) return;
  if (path.startsWith("/data")) {
    String j = buildJson();
    sendTestReply(client, "application/json", j.c_str());
  } else {
    sendTestReply(client, "text/html; charset=utf-8", PAGE);
  }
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
  memset(frame, 0, sizeof(frame));             // 캔위성 번호 2초 (Wi-Fi 이름 = CANSAT-번호)
  drawNumber(CANSAT_ID, 2);
  matrix.renderBitmap(frame, 8, 12);
  delay(2000);

  Serial.println();
  Serial.println("========== 캔위성 GPS 점검 ==========");
  Serial.println("하늘이 보이는 곳에 두세요. 처음 위치를 잡는 데 1~5분 걸려요.");
  Serial.println("r 을 보내면 GPS 원래 문장을 보거나 숨길 수 있어요.");
  startTestWifi(CANSAT_ID);                    // 휴대폰 화면용 Wi-Fi
}

unsigned long lastPrint = 0;
bool fixAnnounced = false;

void loop() {
  while (Serial1.available()) {
    char c = Serial1.read();
    lastCharTime = millis();
    if (showRaw) Serial.write(c);
    gps.encode(c);
    // GGA 문장(위치·위성 수)을 하나 골라 휴대폰에 보여 주기
    if (c == '\n') {
      if (nmeaLine.indexOf("GGA") > 0) lastGGA = nmeaLine;
      nmeaLine = "";
    } else if (c != '\r' && c != '"' && c != '\\' && nmeaLine.length() < 100) {
      nmeaLine += c;
    }
  }

  updateState();
  ledTick();
  handleWeb();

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
