// ============================================================================
//  캔위성 부품 점검 (PartsTest)
//
//  센서 3가지를 하나씩 검사해서 [통과] / [주의] / [실패] 로 알려 줍니다.
//    1 AHT20 (온도·습도)   2 BMP280 (기압·고도)   3 MPU6050 (기울기)
//  GPS 는 위치를 잡는 데 시간이 걸려서 따로 검사해요 → ../GpsTest
//
//  사용법
//    1) 아래 CANSAT_ID 를 스티커 번호로 바꾸고, 이 폴더(PartsTest)째 Arduino IDE 로 열어 업로드
//    2) 휴대폰: Wi-Fi 'CANSAT-번호' (비밀번호 cansat1234) 에 접속 → 브라우저에 192.168.4.1
//         결과표, 실시간 센서 값, [다시 검사] 버튼이 나와요
//    3) PC: 시리얼 모니터 115200 → 결과표 확인. 글자를 보내 다시 검사
//         a = 전체 다시   1~3 = 하나만   m = 센서 값 실시간 보기 (아무 글자나 보내면 멈춤)
//
//  LED 매트릭스 결과 (USB 없이 배터리만 꽂아도 볼 수 있어요)
//    맨 처음 1초 동안 LED 가 모두 켜짐 → 꺼진 칸이 있으면 LED 매트릭스 불량
//    다음 2초 동안 캔위성 번호(= Wi-Fi 이름 CANSAT-번호)
//    그다음 아래 화면이 계속 돌아가며 나와요
//      [번호 ✓] [번호 ✗] …  부품마다 1초씩 (예: 왼쪽 숫자 2 + 오른쪽 ✗ = BMP280 실패)
//      [큰 ✓]  모두 정상   /   [큰 !]  주의만 있음   /   [큰 ✗]  실패가 있음   (2초)
//
//  필요한 라이브러리: Adafruit AHTX0, Adafruit BMP280 Library
//  test_wifi.h 탭은 Wi-Fi 도우미예요. 지우지 마세요.
// ============================================================================
#include <Wire.h>
#include <Arduino_LED_Matrix.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>
#include "test_wifi.h"

#define CANSAT_ID 1              // 👉 스티커 번호로 바꾸세요! (1~99)  Wi-Fi 이름 = CANSAT-01

uint8_t MPU_ADDR = 0x68;         // 보통 0x68, 모듈의 AD0 핀이 HIGH 면 0x69 (검사할 때 자동으로 찾음)

enum Result { NOT_RUN, PASS, WARN, FAIL };
const int PARTS = 3;
const char* PART_NAME[PARTS + 1] = {"", "AHT20 온도·습도", "BMP280 기압", "MPU6050 기울기"};
Result result[PARTS + 1];
String detail[PARTS + 1];

ArduinoLEDMatrix matrix;
Adafruit_AHTX0 aht;
Adafruit_BMP280 bmp;
bool bmpOk = false;
bool mpuOk = false;
String i2cFound = "";            // I2C 에서 찾은 주소들
void updateLive();
void handleWeb();

// 실시간 센서 값 (0.5초마다 갱신, 휴대폰 화면용)
float liveTemp = NAN, liveHum = NAN, livePress = NAN, liveRoll = NAN, livePitch = NAN, liveAccel = NAN;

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
// 8x8 그림 (1 = 켜짐)
const uint8_t ICON_OK[8] = {   // ✓
  0b00000000, 0b00000001, 0b00000011, 0b10000110, 0b11001100, 0b01111000, 0b00110000, 0b00000000};
const uint8_t ICON_NG[8] = {   // ✗
  0b10000001, 0b11000011, 0b01100110, 0b00111100, 0b00111100, 0b01100110, 0b11000011, 0b10000001};
const uint8_t ICON_WARN[8] = { // !
  0b00011000, 0b00011000, 0b00011000, 0b00011000, 0b00011000, 0b00000000, 0b00011000, 0b00011000};
// 3x5 숫자 (각 줄 3비트)
const uint8_t DIGIT[10][5] = {
  {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 3, 1, 7}, {5, 5, 7, 1, 1},
  {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 2, 2}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};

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

void drawNumber(int n, int col) {     // 0~99
  if (n >= 10) { drawDigit(n / 10 % 10, col); drawDigit(n % 10, col + 4); }
  else drawDigit(n, col + 2);
}

void showNumber(int n) {
  memset(frame, 0, sizeof(frame));
  drawNumber(n, 2);
  matrix.renderBitmap(frame, 8, 12);
}

void showAllOn() {
  memset(frame, 1, sizeof(frame));
  matrix.renderBitmap(frame, 8, 12);
}

const uint8_t* iconFor(Result r) {
  if (r == PASS) return ICON_OK;
  if (r == WARN) return ICON_WARN;
  return ICON_NG;
}

// LED 화면을 차례로 바꿔 줌: 부품 1, 2, 3 (각 1초) → 종합 결과 (2초) → 다시 처음
int ledStep = 0;
unsigned long ledNext = 0;
void ledTick() {
  if (millis() < ledNext) return;
  memset(frame, 0, sizeof(frame));
  if (ledStep < PARTS) {
    int n = ledStep + 1;
    drawDigit(n, 0);
    if (result[n] != NOT_RUN) drawIcon(iconFor(result[n]), 4);
    ledNext = millis() + 1000;
  } else {
    Result all = PASS;
    for (int n = 1; n <= PARTS; n++) {
      if (result[n] == FAIL || result[n] == NOT_RUN) all = FAIL;
      else if (result[n] == WARN && all == PASS) all = WARN;
    }
    drawIcon(iconFor(all), 2);
    ledNext = millis() + 2000;
  }
  matrix.renderBitmap(frame, 8, 12);
  ledStep = (ledStep + 1) % (PARTS + 1);
}

// 새 결과가 나오면 처음부터 다시 보여 주기
void showResults() {
  ledStep = 0;
  ledNext = 0;
  ledTick();
}

// ---------------------------------------------------------------- 검사들
void scanI2C() {
  Serial.print("I2C 에서 찾은 주소:");
  i2cFound = "";
  int found = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.print(" 0x"); Serial.print(addr, HEX);
      i2cFound += "0x" + String(addr, HEX) + " ";
      found++;
    }
  }
  if (found == 0) Serial.print(" 없음! (SDA/SCL, 전원선 확인)");
  Serial.println();
  Serial.println("  기대하는 주소: 0x38 AHT20, 0x68 MPU6050(또는 0x69), 0x76 또는 0x77 BMP280 (0x30 은 카메라)");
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
  // 0x68 먼저, 안 되면 0x69 시도
  MPU_ADDR = 0x68;
  if (!mpuWrite(0x6B, 0x80)) {
    MPU_ADDR = 0x69;
    if (!mpuWrite(0x6B, 0x80)) { MPU_ADDR = 0x68; report(3, FAIL, "응답 없음 (주소 0x68/0x69, IIC 단자 배선 확인)"); return; }
  }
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
  // WHO_AM_I 로 칩 이름 알아보기 (호환 칩도 같은 방법으로 읽을 수 있어요)
  const char* chip = "호환 칩";
  if (who == 0x68) chip = "MPU6050";
  else if (who == 0x70) chip = "MPU6500";
  else if (who == 0x71 || who == 0x73) chip = "MPU9250 계열";
  else if (who == 0x19) chip = "MPU6886";
  else if (who == 0x72) chip = "MPU6050 복제 칩";
  else if (who == 0x12) chip = "ICM-20602";
  else if (who == 0xAF) chip = "ICM-20608";
  else if (who == 0x98) chip = "ICM-20689";
  String s = "가속도 합 " + String(total, 2) + " g (가만히 두면 약 1), 주소 0x" + String(MPU_ADDR, HEX) +
             ", " + chip + " (WHO_AM_I 0x" + String(who, HEX) + ")";
  if (total == 0) report(3, FAIL, s + "  값이 모두 0");
  else if (total < 0.8 || total > 1.2) report(3, WARN, s + "  캔위성을 가만히 두고 다시 검사");
  else report(3, PASS, s);
}

void runTest(int n) {
  switch (n) {
    case 1: testAHT(); break;
    case 2: testBMP(); break;
    case 3: testMPU(); break;
  }
  showResults();
}

void printSummary() {
  int pass = 0, warn = 0, fail = 0;
  for (int n = 1; n <= PARTS; n++) {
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
  Serial.println("다시 검사: a = 전체, 1~3 = 하나만, m = 센서 값 실시간 보기");
  Serial.println("------------------------------------------------");
}

void runAll() {
  Serial.println();
  Serial.println("========== 캔위성 부품 점검 ==========");
  scanI2C();
  Serial.println();
  for (int n = 1; n <= PARTS; n++) runTest(n);
  printSummary();
}

// 센서 값을 계속 보여 주기. 손으로 기울이고, 입김을 불고, 들어 올려 보세요
void liveMonitor() {
  Serial.println("실시간 보기 (아무 글자나 보내면 멈춰요)");
  while (Serial.available()) Serial.read();
  if (!bmpOk) testBMP();
  if (!mpuOk) testMPU();
  while (!Serial.available()) {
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
      Serial.print(" 앞뒤 "); Serial.print(pitch, 0);
    }
    Serial.println();
    unsigned long t0 = millis();
    while (millis() - t0 < 500 && !Serial.available()) { ledTick(); updateLive(); handleWeb(); }
  }
  while (Serial.available()) Serial.read();
  Serial.println("실시간 보기를 멈췄어요");
}

// ---------------------------------------------------------------- 실시간 값 읽기
unsigned long liveNext = 0;
void updateLive() {
  if (millis() < liveNext) return;
  liveNext = millis() + 500;
  sensors_event_t hum, temp;
  if (result[1] != FAIL && aht.getEvent(&hum, &temp)) { liveTemp = temp.temperature; liveHum = hum.relative_humidity; }
  if (bmpOk) livePress = bmp.readPressure() / 100.0f;
  float a[3], g[3];
  if (mpuOk && mpuReadAll(a, g)) {
    liveRoll = atan2(a[1], a[2]) * 57.3;
    livePitch = atan2(-a[0], sqrt(a[1] * a[1] + a[2] * a[2])) * 57.3;
    liveAccel = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
  }
}

// ---------------------------------------------------------------- 휴대폰 화면
// 숫자가 없으면(NAN) null 로 적기
String num(float v, int digits) { return isnan(v) ? String("null") : String(v, digits); }

const char* resultCode(Result r) {
  switch (r) { case PASS: return "PASS"; case WARN: return "WARN"; case FAIL: return "FAIL"; default: return "NONE"; }
}

String buildJson() {
  String j = "{\"name\":\"";
  j += testSsid;
  j += "\",\"i2c\":\"" + i2cFound + "\",\"parts\":[";
  for (int n = 1; n <= PARTS; n++) {
    if (n > 1) j += ",";
    j += "{\"n\":" + String(n) + ",\"name\":\"" + PART_NAME[n] + "\",\"r\":\"" + resultCode(result[n]) +
         "\",\"detail\":\"" + detail[n] + "\"}";
  }
  j += "],\"live\":{\"temp\":" + num(liveTemp, 1) + ",\"hum\":" + num(liveHum, 0) + ",\"press\":" + num(livePress, 1) +
       ",\"roll\":" + num(liveRoll, 0) + ",\"pitch\":" + num(livePitch, 0) + ",\"accel\":" + num(liveAccel, 2) + "}}";
  return j;
}

const char PAGE[] = R"HTML(<!doctype html><html lang="ko"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>부품 점검</title>
<style>
:root{--bg:#f4f2ec;--card:#fff;--ink:#1d2433;--soft:#5b6475;--line:#e2ded4;--ok:#1d8a4c;--warn:#b86e00;--bad:#c63b3b}
@media(prefers-color-scheme:dark){:root{--bg:#12161d;--card:#1c222c;--ink:#e9ecf1;--soft:#9aa3b2;--line:#2d3542;--ok:#47c07d;--warn:#f0a63a;--bad:#ef6a6a}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.5 system-ui,sans-serif}
main{max-width:560px;margin:0 auto;padding:16px}
h1{font-size:22px;margin:0}.sub{color:var(--soft);margin:2px 0 14px;font-size:14px}
.all{border-radius:16px;padding:18px;text-align:center;font-size:24px;font-weight:700;color:#fff;margin-bottom:14px}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:14px;margin-bottom:10px;display:flex;gap:12px;align-items:flex-start}
.mark{flex:none;width:44px;height:44px;border-radius:50%;display:grid;place-items:center;font-size:24px;font-weight:700;color:#fff}
.body{flex:1;min-width:0}.body b{display:block}.body p{margin:2px 0 0;color:var(--soft);font-size:14px;word-break:keep-all}
button{font:inherit;font-weight:600;border:1px solid var(--line);background:var(--card);color:var(--ink);border-radius:10px;padding:8px 12px}
.big{width:100%;padding:14px;font-size:18px;background:var(--ink);color:var(--bg);border:none;margin:4px 0 16px}
.live{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px}
.v{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:10px;text-align:center}
.v span{display:block;color:var(--soft);font-size:13px}.v b{font-size:20px}
h2{font-size:16px;margin:8px 0}.foot{color:var(--soft);font-size:13px;margin-top:14px}
.PASS{background:var(--ok)}.WARN{background:var(--warn)}.FAIL{background:var(--bad)}.NONE{background:var(--soft)}
</style></head><body><main>
<h1 id="name">캔위성 부품 점검</h1><p class="sub">AHT20 · BMP280 · MPU6050</p>
<div class="all NONE" id="all">검사 중…</div>
<div id="parts"></div>
<button class="big" onclick="run(0)">전체 다시 검사</button>
<h2>실시간 센서 값</h2>
<div class="live">
<div class="v"><span>온도</span><b id="temp">-</b></div>
<div class="v"><span>습도</span><b id="hum">-</b></div>
<div class="v"><span>기압</span><b id="press">-</b></div>
<div class="v"><span>좌우 기울기</span><b id="roll">-</b></div>
<div class="v"><span>앞뒤 기울기</span><b id="pitch">-</b></div>
<div class="v"><span>가속도 합</span><b id="accel">-</b></div>
</div>
<p class="foot">캔위성을 기울이거나 입김을 불어 값이 바뀌는지 보세요.<br>I2C 주소: <span id="i2c">-</span></p>
</main><script>
const MARK={PASS:'✓',WARN:'!',FAIL:'✗',NONE:'·'};
const $=id=>document.getElementById(id);
function f(v,u){return v===null?'-':v+u}
async function load(){
 try{
  const d=await (await fetch('/data')).json();
  $('name').textContent=d.name+' 부품 점검';
  let html='',all='PASS';
  for(const p of d.parts){
   if(p.r==='FAIL'||p.r==='NONE')all='FAIL';else if(p.r==='WARN'&&all==='PASS')all='WARN';
   html+=`<div class="card"><div class="mark ${p.r}">${MARK[p.r]}</div><div class="body"><b>${p.n}. ${p.name}</b><p>${p.detail||''}</p></div><button onclick="run(${p.n})">다시</button></div>`;
  }
  $('parts').innerHTML=html;
  const a=$('all');a.className='all '+all;
  a.textContent={PASS:'✓ 모두 정상',WARN:'! 주의 항목 확인',FAIL:'✗ 실패한 부품이 있어요'}[all];
  const l=d.live;
  $('temp').textContent=f(l.temp,'°C');$('hum').textContent=f(l.hum,'%');$('press').textContent=f(l.press,'');
  $('roll').textContent=f(l.roll,'°');$('pitch').textContent=f(l.pitch,'°');$('accel').textContent=f(l.accel,'g');
  $('i2c').textContent=d.i2c||'없음';
 }catch(e){$('all').className='all NONE';$('all').textContent='연결 끊김 · Wi-Fi 확인';}
}
async function run(n){$('all').className='all NONE';$('all').textContent='검사 중…';
 try{await fetch('/run?n='+n);}catch(e){} load();}
load();setInterval(load,1000);
</script></body></html>)HTML";

void handleWeb() {
  WiFiClient client;
  String path;
  if (!nextTestRequest(client, path)) return;
  if (path.startsWith("/data")) {
    String j = buildJson();
    sendTestReply(client, "application/json", j.c_str());
  } else if (path.startsWith("/run")) {
    int i = path.indexOf("n=");
    int n = i >= 0 ? path.substring(i + 2).toInt() : 0;
    Serial.println();
    Serial.println(n >= 1 && n <= PARTS ? "[휴대폰] 부품 다시 검사" : "[휴대폰] 전체 다시 검사");
    if (n >= 1 && n <= PARTS) { runTest(n); printSummary(); }
    else runAll();
    sendTestReply(client, "text/plain", "ok");
  } else {
    sendTestReply(client, "text/html; charset=utf-8", PAGE);
  }
}

// ---------------------------------------------------------------- 시작
void setup() {
  Serial.begin(115200);
  unsigned long t0 = millis();
  while (!Serial && millis() - t0 < 3000) {}   // 시리얼 모니터를 기다림 (최대 3초, 배터리만 꽂으면 그냥 진행)

  matrix.begin();
  showAllOn();               // LED 매트릭스 점검: 1초 동안 모두 켜짐
  Wire.begin();
  delay(1000);               // 센서가 깨어날 시간 + LED 확인 시간
  showNumber(CANSAT_ID);     // 캔위성 번호 2초 (Wi-Fi 이름 = CANSAT-번호)
  delay(2000);

  runAll();
  startTestWifi(CANSAT_ID);  // 휴대폰 화면용 Wi-Fi (약 2초)
}

void loop() {
  ledTick();                 // LED 결과 화면 바꾸기
  updateLive();              // 실시간 센서 값
  handleWeb();               // 휴대폰 요청 처리

  if (!Serial.available()) return;
  char c = Serial.read();
  if (c == 'a' || c == 'A') runAll();
  else if (c >= '1' && c <= '0' + PARTS) { Serial.println(); runTest(c - '0'); printSummary(); }
  else if (c == 'm' || c == 'M') liveMonitor();
}
