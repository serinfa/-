// ============================================================================
//  배터리 단독 운용용 상태 표시
//   1) Log  : USB(PC)가 연결돼 있을 때만 시리얼로 출력합니다.
//             보조배터리처럼 전원만 있고 PC가 없을 때 시리얼 출력 때문에
//             프로그램이 멈추는 일을 막습니다.
//   2) LED 매트릭스(보드 가운데 12x8 빨간 LED)에 상태 표시
//        윗줄 글자 : "..." 부팅/접속 중,  "AP" 핫스팟 준비 완료,
//                    "STA" 공유기 접속 완료,  "NO" Wi-Fi 실패
//        맨 아랫줄 : 점 5개 = AHT20, BMP280, MPU6050, 카메라, GPS (켜짐 = 정상)
//                    오른쪽 끝 점은 1초마다 깜빡임 (프로그램이 살아 있다는 표시)
// ============================================================================
#pragma once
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

  // text: 최대 3글자 (A, P, S, T, N, O, . 만 지원)
  // ok  : 센서 5개 상태 배열 (nullptr 이면 표시 안 함)
  void show(const char* text, const bool* ok, bool beat) {
    uint8_t f[8][12];
    memset(f, 0, sizeof(f));
    int col = 0;
    for (const char* p = text; *p && col <= 9; p++, col += 4) {
      const uint8_t* g = glyph(*p);
      for (int r = 0; r < 5; r++)
        for (int c = 0; c < 3; c++)
          if (g[r] & (0b100 >> c)) f[r + 1][col + c] = 1;
    }
    if (ok) for (int i = 0; i < 5; i++) f[7][i * 2] = ok[i] ? 1 : 0;
    f[7][11] = beat ? 1 : 0;
    _m.renderBitmap(f, 8, 12);
  }

private:
  ArduinoLEDMatrix _m;

  static const uint8_t* glyph(char ch) {
    // 3x5 글꼴 (각 줄 3비트)
    static const uint8_t A[5]   = {0b010, 0b101, 0b111, 0b101, 0b101};
    static const uint8_t P[5]   = {0b110, 0b101, 0b110, 0b100, 0b100};
    static const uint8_t S[5]   = {0b011, 0b100, 0b010, 0b001, 0b110};
    static const uint8_t T[5]   = {0b111, 0b010, 0b010, 0b010, 0b010};
    static const uint8_t N[5]   = {0b101, 0b111, 0b111, 0b101, 0b101};
    static const uint8_t O[5]   = {0b010, 0b101, 0b101, 0b101, 0b010};
    static const uint8_t DOT[5] = {0b000, 0b000, 0b000, 0b000, 0b010};
    static const uint8_t SP[5]  = {0, 0, 0, 0, 0};
    switch (ch) {
      case 'A': return A;   case 'P': return P;   case 'S': return S;
      case 'T': return T;   case 'N': return N;   case 'O': return O;
      case '.': return DOT;
      default:  return SP;
    }
  }
};
