// ============================================================================
//  배터리 단독 운용용 상태 표시
//   1) Log  : USB(PC)가 연결돼 있을 때만 시리얼로 출력합니다.
//             보조배터리처럼 전원만 있고 PC가 없을 때 시리얼 출력 때문에
//             프로그램이 멈추는 일을 막습니다.
//   2) LED 매트릭스(보드 가운데 12x8 빨간 LED)에 상태 표시
//        윗줄 글자 : "..." 부팅/접속 중
//                    "07", "A1B2" 등  → 핫스팟 준비 완료, 이 캔위성의 번호
//                                         (Wi-Fi 이름 CANSAT-07 / CANSAT-A1B2 의 뒷부분)
//                                         3글자보다 길면 옆으로 흘러가며 표시
//                    "STA" 공유기 접속 완료,  "NO" Wi-Fi 실패
//        맨 아랫줄 : 점 5개 = AHT20, BMP280, MPU6050, 카메라, GPS (켜짐 = 정상)
//                    오른쪽 끝 점은 1초마다 깜빡임 (프로그램이 살아 있다는 표시)
// ============================================================================
#pragma once
#define STATUS_DISPLAY_VERSION 2   // 숫자/A~F 글꼴 + 흘러가는 표시
#include <Arduino.h>
#include "Arduino_LED_Matrix.h"   // UNO R4 WiFi 보드 패키지에 기본 포함

class SafeSerial : public Print {
public:
  size_t write(uint8_t c) override { return Serial ? Serial.write(c) : 1; }
  size_t write(const uint8_t* b, size_t n) override { return Serial ? Serial.write(b, n) : n; }
};
SafeSerial Log;

class StatusDisplay {
public:
  void begin() { _m.begin(); show("...", nullptr, false); }

  // text: 표시할 글자 (0-9, A-F, N, O, P, R, S, T, '.', '-')
  //       3글자(12칸) 이하면 고정, 더 길면 왼쪽으로 흘러감 (호출할 때마다 1칸)
  // ok  : 센서 5개 상태 배열 (nullptr 이면 표시 안 함)
  void show(const char* text, const bool* ok, bool beat) {
    uint8_t f[8][12];
    memset(f, 0, sizeof(f));
    int len = (int)strlen(text);
    int width = len * 4;                       // 글자 3칸 + 간격 1칸
    bool scroll = width > 13;
    if (text != _last) { _last = text; _offset = 0; }
    int period = width + 4;                    // 한 바퀴 돌고 4칸 쉬기
    for (int x = 0; x < 12; x++) {
      int col = scroll ? (x + _offset) % period : x;
      int ci = col / 4, cx = col % 4;
      if (ci >= len || cx == 3) continue;
      const uint8_t* g = glyph(text[ci]);
      for (int r = 0; r < 5; r++)
        if (g[r] & (0b100 >> cx)) f[r + 1][x] = 1;
    }
    if (scroll) _offset = (_offset + 1) % period;
    if (ok) for (int i = 0; i < 5; i++) f[7][i * 2] = ok[i] ? 1 : 0;
    f[7][11] = beat ? 1 : 0;
    _m.renderBitmap(f, 8, 12);
  }

private:
  ArduinoLEDMatrix _m;
  const char* _last = nullptr;
  int _offset = 0;

  static const uint8_t* glyph(char ch) {
    // 3x5 글꼴 (각 줄 3비트, 왼쪽이 높은 비트)
    static const uint8_t G_DIG[10][5] = {
      {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 3, 1, 7}, {5, 5, 7, 1, 1},
      {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 2, 2}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
    static const uint8_t G_HEX[6][5] = {   // A B C D E F
      {2, 5, 7, 5, 5}, {6, 5, 6, 5, 6}, {3, 4, 4, 4, 3}, {6, 5, 5, 5, 6}, {7, 4, 6, 4, 7}, {7, 4, 6, 4, 4}};
    static const uint8_t G_N[5]   = {5, 7, 7, 5, 5};
    static const uint8_t G_O[5]   = {2, 5, 5, 5, 2};
    static const uint8_t G_P[5]   = {6, 5, 6, 4, 4};
    static const uint8_t G_R[5]   = {6, 5, 6, 5, 5};
    static const uint8_t G_S[5]   = {3, 4, 2, 1, 6};
    static const uint8_t G_T[5]   = {7, 2, 2, 2, 2};
    static const uint8_t G_DOT[5] = {0, 0, 0, 0, 2};
    static const uint8_t G_DASH[5]= {0, 0, 7, 0, 0};
    static const uint8_t G_SP[5]  = {0, 0, 0, 0, 0};
    if (ch >= '0' && ch <= '9') return G_DIG[ch - '0'];
    if (ch >= 'A' && ch <= 'F') return G_HEX[ch - 'A'];
    switch (ch) {
      case 'N': return G_N;   case 'O': return G_O;   case 'P': return G_P;
      case 'R': return G_R;   case 'S': return G_S;   case 'T': return G_T;
      case '.': return G_DOT; case '-': return G_DASH;
      default:  return G_SP;
    }
  }
};
