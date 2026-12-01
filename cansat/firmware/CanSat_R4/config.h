// ============================================================================
//  CanSat_R4 설정 파일 — 필요한 값만 여기서 바꾸세요.
// ============================================================================
#pragma once

// ---------------------------------------------------------------------------
// 1) Wi-Fi 모드
//    WIFI_MODE_AP  : 캔위성이 직접 Wi-Fi(핫스팟)를 만듭니다. (야외 발사 권장)
//                    노트북/휴대폰을 이 Wi-Fi에 접속 → http://192.168.4.1
//    WIFI_MODE_STA : 기존 공유기/휴대폰 핫스팟에 접속합니다.
//                    접속 실패 시 자동으로 AP 모드로 전환됩니다.
// ---------------------------------------------------------------------------
#define WIFI_MODE_AP  0
#define WIFI_MODE_STA 1
#define WIFI_MODE     WIFI_MODE_AP

// AP 모드에서 캔위성이 만드는 Wi-Fi 이름 = AP_SSID_PREFIX + 캔위성 번호
//   CANSAT_ID = 0     → 보드 고유번호로 자동 생성 (예: CANSAT-A1B2)
//                       체험 캠프처럼 여러 대에 "같은 코드"를 올려도 이름이 모두 달라집니다.
//   CANSAT_ID = 1~99  → 직접 정한 번호 (예: 7 → CANSAT-07). 보드마다 다르게 바꿔서 업로드.
//   이 보드의 이름은 LED 매트릭스(가운데 빨간 LED)에 표시됩니다.
#define CANSAT_ID       0
#define AP_SSID_PREFIX  "CANSAT-"
#define AP_PASSWORD     "cansat1234"      // 8자 이상
// 0 = 자동: 번호에 따라 채널 1/6/11 로 나눠서 여러 대가 서로 덜 방해합니다.
#define AP_CHANNEL      0

// STA 모드에서 접속할 공유기/핫스팟
#define STA_SSID      "MyRouter"
#define STA_PASSWORD  "MyPassword"
#define STA_TIMEOUT_MS 20000UL

#define HTTP_PORT     80

// ---------------------------------------------------------------------------
// 2) 핀 배치 (UNO R4 WiFi)
//    ArduCAM Mini 2MP : CS=D10, MOSI=D11, MISO=D12, SCK=D13, SDA/SCL(I2C)
//    AHT20+BMP280     : SDA/SCL(I2C)
//    MPU6050          : SDA/SCL(I2C)
//    NEO-7M GPS       : GPS TX -> D0(RX1),  GPS RX <- D1(TX1) (선택)
// ---------------------------------------------------------------------------
#define CAM_CS_PIN    10
#define GPS_BAUD      9600

// ---------------------------------------------------------------------------
// 3) 카메라 기본 해상도  0=160x120  1=320x240  2=640x480  3=800x600
//    해상도가 클수록 전송 시간이 깁니다. 비행 중에는 1(320x240) 권장.
// ---------------------------------------------------------------------------
#define CAM_DEFAULT_RES 1

// ---------------------------------------------------------------------------
// 4) 고도 계산
// ---------------------------------------------------------------------------
#define SEA_LEVEL_HPA       1013.25f   // 절대 고도 계산용 해면 기압 (당일 기상값으로 바꾸면 정확)
#define GROUND_SAMPLES      40         // 부팅 시 지상 기준 기압 평균 샘플 수

// 비행 방식에 맞춰 상태 판정 기준을 고르세요 (상대 고도 기준, m)
//   FLIGHT_PROFILE 1 = 운동장 테스트: 손으로 던지기, 구령대·계단에서 떨어뜨리기 (높이 1~10m)
//   FLIGHT_PROFILE 0 = 드론·로켓 비행 (높이 수십 m 이상)
#define FLIGHT_PROFILE      1

#if FLIGHT_PROFILE == 1
#define LAUNCH_ALT_M        1.5f       // 이 고도 이상 + 빠르게 상승(1m/s 이상) → ASCENT
#define APOGEE_DROP_M       0.8f       // 최고점 대비 이만큼 내려가면 → DESCENT
#define LANDED_ALT_M        1.0f       // 이 고도 이하 + 5초 정지 → LANDED
#else
#define LAUNCH_ALT_M        8.0f
#define APOGEE_DROP_M       3.0f
#define LANDED_ALT_M        5.0f
#endif

// ---------------------------------------------------------------------------
// 5) 주기 (ms)
// ---------------------------------------------------------------------------
#define IMU_PERIOD_MS       20         // 50 Hz
#define BARO_PERIOD_MS      100        // 10 Hz
#define AHT_PERIOD_MS       2000       // AHT20은 측정에 ~80ms 걸려서 느리게
#define SERIAL_PERIOD_MS    1000       // 시리얼 모니터 출력
