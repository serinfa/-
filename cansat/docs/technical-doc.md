# 캔위성 시스템 기술 문서

Arduino UNO R4 WiFi 캔위성의 펌웨어, 통신 규약, 지상국, 수업 예제를 설명하는 개발·유지보수용 문서입니다. 코드는 GitHub `serinfa/-` 저장소 `claude/nice-pascal-goevqn` 브랜치의 `cansat/` 폴더에 있습니다. 사용법은 사용자 매뉴얼을 보세요.

## 1. 시스템 구성도

![시스템 구성도 · 센서 4종, 보드 1개, 지상국 3종](images/system-diagram.png)

센서 4종은 I2C·UART·SPI로 보드에 연결되고, 보드는 측정값을 저장해 두었다가 Wi-Fi HTTP 요청에 답합니다. 데이터는 지상국이 요청할 때만 오가며, 보드가 먼저 보내지는 않습니다.

## 2. 저장소 구조

| 경로 | 역할 |
| --- | --- |
| `cansat/firmware/CanSat_R4/CanSat_R4.ino` | 메인 펌웨어: 센서, 비행 상태, 저장 후 전송, Wi-Fi, HTTP 서버 |
| `…/config.h` | 사용자 설정 (없는 항목은 `.ino`의 기본값 사용) |
| `…/arducam_mini.h` | ArduCAM Mini 2MP 드라이버 (SPI: FIFO, I2C: OV2640 설정) |
| `…/ov2640_regs.h` | OV2640 레지스터 표 (ArduCAM 라이브러리에서 발췌, MIT) |
| `…/dashboard.h` | PC용 웹 화면 (`/pc`) HTML |
| `…/mobile_dashboard.h` | 휴대폰용 웹 화면 (`/m`) HTML |
| `…/status_display.h` | LED 매트릭스 표시, PC 연결 시에만 시리얼 출력하는 `Log` |
| `cansat/ground_station/cansat_ground_station.py` | PC 지상국 (Tkinter + matplotlib + Pillow) |
| `…/mock_cansat.py` | 보드 없이 시험하는 시뮬레이터 (같은 HTTP 경로, 통신 끊김 흉내) |
| `…/build_windows.bat`, `build_installer.bat`, `installer/` | 단일 exe, Inno Setup 설치 파일 만들기 |
| `cansat/lessons/L01`\~`L09`, `README.md` | 단계별 수업 예제와 선생님용 안내서 |
| `.github/workflows/cansat-ground-station.yml` | Windows에서 exe·설치 파일 빌드, 설치·실행·제거 시험 |

## 3. 하드웨어

| 장치 | 버스 / 핀 | 주소·속도 | 비고 |
| --- | --- | --- | --- |
| ArduCAM Mini 2MP (OV2640) | SPI: CS=D10, MOSI=D11, MISO=D12, SCK=D13 | SPI 8MHz, MODE0 | 사진 데이터 (ArduChip FIFO) |
| ArduCAM Mini 2MP (OV2640) | I2C (Wire) | 0x30 | 센서 레지스터 설정 (SCCB) |
| AHT20 | I2C (Wire) | 0x38 | 측정에 약 80ms 걸려 2초마다 읽음 |
| BMP280 | I2C (Wire) | 0x77 또는 0x76 | 칩 ID 0x58(BMP280)·0x60(BME280) 모두 허용 |
| MPU6050 호환 | I2C (Wire) | 0x68 | WHO\_AM\_I를 검사하지 않아 호환 칩도 동작. ±8g, ±500°/s, DLPF 44Hz |
| NEO-7M GPS | Serial1 (D0=RX) | 9600bps | NMEA를 TinyGPSPlus로 해석 |
| LED 매트릭스 12×8 | 보드 내장 | — | Arduino\_LED\_Matrix (보드 패키지 내장) |
| Wi-Fi | 보드 내장 ESP32-S3 | 2.4GHz | WiFiS3 라이브러리 |

- I2C는 보드의 SDA/SCL(A4/A5)인 `Wire`를 씁니다. Qwiic 단자(`Wire1`)는 쓰지 않습니다.
- `Wire.setClock()`을 호출하면 R4에서 I2C 장치가 잡히지 않은 사례가 있어 호출하지 않습니다 (기본 100kHz).
- 전원: USB-C 5V(보조배터리) 또는 VIN 6\~24V. R4의 D1(TX)은 5V 신호라 GPS RX에는 연결하지 않습니다.

## 4. 펌웨어 구조

**setup() 순서**

1. Serial 시작 (PC를 최대 2초 기다린 뒤 없어도 계속), LED 매트릭스에 `...` 표시
2. 캔위성 이름 만들기 (8장)
3. Serial1(GPS), Wire, SPI 시작 후 500ms 대기, I2C 스캔 결과 출력
4. AHT20 → BMP280(0x77, 0x76 순서) → MPU6050(리셋, 자이로 보정 200회) → 카메라 초기화
5. 지상 기준 기압: 40회 평균 (`GROUND_SAMPLES`)
6. Wi-Fi 시작 (AP 또는 STA, 실패 시 AP로 전환), HTTP 서버 시작

**loop() 작업** — `delay()` 대신 `millis()`로 주기를 확인해 번갈아 실행합니다. GPS는 매 반복과 긴 작업(사진 전송, 요청 대기) 중에도 계속 읽습니다.

| 작업 | 함수 | 주기 | 내용 |
| --- | --- | --- | --- |
| GPS 수신 | `serviceGps()` | 매 반복 | Serial1 버퍼를 TinyGPSPlus에 넘김 |
| 자세 | `updateImu()` | 20ms | 가속도·자이로, 상보 필터(0.98) roll/pitch. 0.7\~1.3g 밖에서는 자이로만 |
| 기압·고도 | `updateBaro()` | 100ms | 기압 → 고도, 수직속도(저역 필터), 최고고도, 비행 상태 |
| 온습도 | `updateAht()` | 2000ms | AHT20 읽기 |
| LED | `updateStatusLed()` | 120ms | 번호 흘리기, 센서 점, 1초 깜빡임 |
| 기록 | `recordLog()` | 1000ms | 저장 후 전송 링 버퍼에 1개 저장 |
| 시리얼 | `printStatus()` | 1000ms | `[TLM]` 한 줄 (PC 연결 시에만) |
| 웹 | `handleClient()` | 매 반복 | 요청 하나를 읽고 응답 |

**고도 계산**: alt = 44330 × (1 − (P / P₀)^0.1903). P₀는 지상 기준 기압(상대 고도)과 1013.25hPa(해면 기준 고도) 두 가지를 씁니다.

**카메라 드라이버**: 공식 ArduCAM 라이브러리는 Renesas(R4)를 지원하지 않아 `arducam_mini.h`에 필요한 기능만 구현했습니다. 촬영은 FIFO 비우기 → 촬영 시작 → 완료 플래그 대기(최대 3초) → 버스트 읽기이며, JPEG의 `FF D8`부터 `FF D9`까지만 1KB씩 Wi-Fi로 보냅니다.

**메모리** (실측): 프로그램 129,524바이트(49%), 전역 변수 21,916바이트(66%). 이 중 저장 후 전송 버퍼가 9,000바이트입니다. JSON과 `/log` 응답은 같은 1,100바이트 버퍼를 나눠 씁니다.

## 5. 설정 레퍼런스 (`config.h`)

`config.h`에 없는 `CANSAT_ID`, `AP_SSID_PREFIX`, `LOG_SIZE`, `LOG_PERIOD_MS`는 `.ino`의 기본값을 씁니다. 그래서 예전 `config.h`로도 컴파일됩니다.

| 항목 | 기본값 | 설명 |
| --- | --- | --- |
| `WIFI_MODE` | `WIFI_MODE_AP` | AP 또는 `WIFI_MODE_STA` |
| `CANSAT_ID` | 0 | 0 = 칩 고유번호로 자동, 1\~99 = 지정 번호 |
| `AP_SSID_PREFIX` | `CANSAT-` | Wi-Fi 이름 앞부분 |
| `AP_PASSWORD` | `cansat1234` | 8자 이상 |
| `AP_CHANNEL` | 0 | 0 = 번호에 따라 1/6/11 자동 |
| `STA_SSID`, `STA_PASSWORD` | `MyRouter`, `MyPassword` | STA 모드 공유기 |
| `STA_TIMEOUT_MS` | 20000 | STA 접속 제한 시간, 넘으면 AP로 전환 |
| `HTTP_PORT` | 80 | 웹 서버 포트 |
| `CAM_CS_PIN` | 10 | 카메라 CS |
| `GPS_BAUD` | 9600 | GPS 통신 속도 |
| `CAM_DEFAULT_RES` | 1 | 0=160x120, 1=320x240, 2=640x480, 3=800x600 |
| `SEA_LEVEL_HPA` | 1013.25 | 해면 기준 고도용 기압 |
| `GROUND_SAMPLES` | 40 | 지상 기준 기압 평균 횟수 |
| `FLIGHT_PROFILE` | 1 | 1 = 운동장(1.5 / 0.8 / 1.0m), 0 = 드론·로켓(8 / 3 / 5m) |
| `IMU_PERIOD_MS` / `BARO_PERIOD_MS` / `AHT_PERIOD_MS` | 20 / 100 / 2000 | 측정 주기 |
| `SERIAL_PERIOD_MS` | 1000 | `[TLM]` 출력 주기 |
| `LOG_SIZE` / `LOG_PERIOD_MS` | 600 / 1000 | 저장 후 전송: 1초마다, 600개(10분) |

## 6. 통신 규약 (HTTP)

보드는 포트 80에서 요청을 하나씩 처리합니다. 모든 응답에 `Access-Control-Allow-Origin: *`, `Cache-Control: no-store`, `Connection: close`가 붙습니다.

| 경로 | 응답 | 설명 |
| --- | --- | --- |
| `GET /` | HTML | User-Agent에 `Mobile`이 있으면 휴대폰 화면, 없으면 PC 화면 |
| `GET /m`, `GET /pc` | HTML | 화면 강제 선택 |
| `GET /data` | JSON | 현재 텔레메트리 (아래 표) |
| `GET /log?from=N` | CSV | 저장 후 전송 기록, N번부터 최대 120개 |
| `GET /capture` | JPEG | 촬영 후 바로 전송. 길이 없이 연결을 닫아 끝을 알림. 실패 시 500/503 |
| `GET /zero` | JSON | 현재 기압을 0m 기준으로 재설정, 최고고도·비행 상태 초기화 |
| `GET /res?r=N` | JSON | 카메라 해상도 0\~3 |

**`/data` JSON 필드** (없는 값은 `null`)

| 분류 | 필드 |
| --- | --- |
| 식별·상태 | `pkt`(응답 번호), `ms`(부팅 후 ms), `name`(Wi-Fi 이름), `id`(번호), `state`(STANDBY/ASCENT/DESCENT/LANDED) |
| 환경 | `temp`, `hum`(AHT20), `btemp`, `press`(hPa), `alt`(상대 m), `alt_abs`(해면 m), `vs`(m/s), `max_alt`, `ground_hpa` |
| 자세 | `ax`, `ay`, `az`(g), `gx`, `gy`, `gz`(°/s), `roll`, `pitch`(°), `acc`(가속도 크기 g) |
| GPS | `fix`, `lat`, `lon`, `galt`, `gspd`(km/h), `course`, `sats`, `hdop`, `utc`, `gps_chars` |
| 시스템 | `aht_ok`, `bmp_ok`, `mpu_ok`, `cam_ok`, `cam_res`, `photos`, `photo_bytes`, `rssi`(STA만), `log_seq`, `log_size` |

**`/log` 응답 형식**

```csv
# next=220 end=700 oldest=100
seq,t,alt,temp,hum,roll,pitch,acc,fix,sats,lat,lon
100,100,0.0,14.6,55,-3,12,1.02,1,9,33.453200,126.560300
```

첫 줄의 `next`는 다음에 요청할 번호, `end`는 마지막 번호+1, `oldest`는 남아 있는 가장 오래된 번호입니다. `from`이 `oldest`보다 작거나 `end`보다 크면(보드 재시작) `oldest`부터 보냅니다. 예시 값은 시험용 가짜 데이터입니다.

## 7. 저장 후 전송 설계

캔위성은 지상국 연결과 관계없이 1초마다 기록 1개를 링 버퍼 `flightLog[LOG_SIZE]`에 씁니다. 기록 번호 `logSeq`는 계속 늘고, 자리는 `seq % LOG_SIZE`입니다. 가득 차면 가장 오래된 기록을 덮습니다.

**기록 형식 (15바이트, packed)**

| 필드 | 형 | 단위 |
| --- | --- | --- |
| `t` | uint16 | 부팅 후 초 |
| `alt` | int16 | 0.1 m (없음 = −32768) |
| `temp` | int16 | 0.1 °C (없음 = −32768) |
| `hum` | uint8 | % (없음 = 255) |
| `roll`, `pitch` | int8 | ° (±127로 제한) |
| `acc` | uint8 | 0.02 g |
| `flags` | uint8 | bit0 = GPS 위치 있음, bit4\~7 = 위성 수(최대 15) |
| `north`, `east` | int16 | 첫 GPS 위치에서 북·동 방향 0.1 m (±3.2 km) |

GPS 위치는 첫 FIX 위치(`logLat0`, `logLon0`)에서의 거리로 저장하고, `/log`를 보낼 때 위도·경도로 되돌립니다 (북: 110,540 m/°, 동: 111,320 × cos(위도) m/°). 600개 × 15바이트 = 9,000바이트입니다.

**지상국 보충 로직** (휴대폰 화면과 PC 프로그램 공통)

1. 약 2초마다 `/log?from=다음번호`를 요청하고, `next`가 `end`에 이를 때까지 최대 15번 반복합니다.
2. `end − seq > 5`인 기록은 “늦게 받음(late)”으로 표시합니다. 끊긴 동안 저장된 기록이며, 화면에는 보라색으로 표시됩니다.
3. `/data`의 `log_seq`가 받은 번호보다 작아지면 보드가 재시작된 것으로 보고 기록을 처음부터 다시 받습니다.
4. 그래프·GPS 궤적·CSV는 이 기록(1초 간격, 최대 3,600개 = 1시간)으로 만듭니다. 실시간 숫자는 `/data`(0.5초 간격)를 씁니다.

## 8. 비행 상태 · Wi-Fi 이름 · LED 표시 규칙

**비행 상태** (`updateBaro()`, 100ms마다)

| 바뀜 | 조건 (운동장 프로파일 값) |
| --- | --- |
| STANDBY → ASCENT | 고도 > 1.5 m 이고 수직속도 > 1 m/s |
| STANDBY → DESCENT | 최고고도 > 1.5 m, 고도 < 최고고도 − 0.8 m, 수직속도 < −1 m/s (높은 곳에서 떨어뜨린 경우) |
| ASCENT → DESCENT | 고도 < 최고고도 − 0.8 m |
| DESCENT → LANDED | 고도 < 1.0 m 이고 |

드론·로켓 프로파일(`FLIGHT_PROFILE 0`)은 1.5 / 0.8 / 1.0 m 대신 8 / 3 / 5 m를 씁니다. 걸어 다니면 계속 STANDBY입니다. `/zero`는 상태를 STANDBY로 되돌립니다.

**Wi-Fi 이름과 채널**

- `CANSAT_ID` > 0: `CANSAT-` + 두 자리 번호 (예: CANSAT-07)
- `CANSAT_ID` = 0: RA4M1 칩 고유번호 128비트(`R_BSP_UniqueIdGet()`)를 FNV-1a로 해시해 16비트로 줄인 뒤 16진수 4자리 (예: CANSAT-A1B2)
- 채널: `AP_CHANNEL`이 0이면 {1, 6, 11}\[번호 % 3\]
- AP IP는 192.168.4.1입니다. STA 접속에 20초 안에 실패하면 AP로 전환합니다.

**LED 매트릭스** (`status_display.h`, 3×5 글꼴)

- 윗줄(1\~5행): `...` 부팅 · 번호(숫자, A\~F) 핫스팟 준비 · `STA` 공유기 접속 · `NO` 실패. 3글자(12칸)보다 길면 120ms마다 한 칸씩 흘러갑니다.
- 맨 아랫줄(8행): 0·2·4·6·8번 칸 = AHT20·BMP280·MPU6050·카메라·GPS 정상, 11번 칸 = 0.5초마다 깜빡임.
- `STATUS_DISPLAY_VERSION < 2`인 예전 `status_display.h`가 섞이면 컴파일 오류로 멈춥니다.

## 9. 지상국 구현과 설치 파일 빌드

| 지상국 | 위치 | 저장 후 전송 | 특징 |
| --- | --- | --- | --- |
| 휴대폰 화면 | 보드 내장 `/m` (`mobile_dashboard.h`) | 지원 | 탭 4개, 그래프·궤적은 기록 기반, 기지 거리·방위, CSV 다운로드 |
| PC 웹 화면 | 보드 내장 `/pc` (`dashboard.h`) | 미지원 | 한 화면 구성, 실시간 값 최대 1시간 보관 |
| PC 지상국 프로그램 | `ground_station/cansat_ground_station.py` | 지원 | 그래프 4개, 기지 기준 m 단위 궤적, CSV·사진 자동 저장 |

- 두 웹 화면은 인터넷 없이 동작하도록 외부 라이브러리 없이 작성했습니다. 자동촬영 간격 제한(해상도별 최소 1/2/5/10초)과 보드 해상도 동기화도 화면에서 처리합니다.
- PC 프로그램은 `/data`를 0.5초마다, `/log`를 2초마다 요청합니다. 기록은 `telemetry.csv`(실시간)와 `cansat_log.csv`(캔위성 기록, late 열 포함)로 나뉠어 저장합니다. exe로 실행하면 저장 위치는 `문서\CanSat_logs`입니다.
- **설치 파일**: GitHub Actions(`windows-latest`)가 PyInstaller로 단일 exe와 폴더형 빌드를 만들고, Inno Setup으로 설치 파일을 만듭니다. 이후 조용한 설치 → 15초 실행 → 제거를 자동으로 시험합니다. 기본 설치 위치는 사용자별(`AppData\Local\Programs`)이고, 설치 화면은 한국어입니다. 버전은 워크플로의 `APP_VERSION`(현재 1.0.0)입니다.

## 10. 수업 예제, 시험 방법, 알려진 제약

**수업 예제** (`cansat/lessons`, 각각 독립된 스케치)

| 예제 | 내용 | 라이브러리 |
| --- | --- | --- |
| L01\_LED\_Hello | setup/loop, LED 그림 | 내장 |
| L02\_I2C\_Scan | I2C 주소 찾기 | 내장 |
| L03\_Temp\_Humidity | AHT20, 시리얼 플로터 | Adafruit AHTX0 |
| L04\_Pressure\_Altitude | BMP280, 기압 → 고도 | Adafruit BMP280 |
| L05\_Gyro\_Level | MPU6050 직접 읽기, LED 수평계 | 내장 |
| L06\_GPS | NMEA 관찰, 위치 | TinyGPSPlus |
| L07\_WiFi\_Hello | AP 웹 서버, LED 켜고 끄기 | 내장 (`TEAM_NUMBER` 수정 필요) |
| L08\_WiFi\_Sensors | 센서 값 웹페이지 | 위 3개 |
| L09\_Camera | 카메라 촬영·전송 | 내장 (드라이버 파일 포함) |

**시험 방법**

- 보드 없이: `python mock_cansat.py` → `http://127.0.0.1:8080` 또는 PC 프로그램에 `127.0.0.1:8080`. `/mock/outage?on=1`로 통신 끊김을, `on=0`으로 복구를 흉내 냅니다.
- 개발 중에는 웹 화면을 헤드리스 브라우저로, 펌웨어는 PC 컴파일러 문법 검사로 확인했습니다. 실제 R4 보드에서는 센서 연결, LED 번호, 메모리 사용량을 확인했습니다.

**알려진 제약과 미확인 사항**

- 저장 후 전송은 최근 10분만 보관합니다. 실제 보드에서의 장시간 안정성(15분 이상)과 보충 동작은 아직 현장 시험이 필요합니다.
- Wi-Fi 통신 거리(야외 30\~80m)는 추정치이며 측정하지 않았습니다.
- 보드는 HTTP 요청을 하나씩 처리합니다. 캔위성 한 대에 1\~2대의 기기만 접속하세요.
- 사진 간격은 전송 시간보다 짧아질 수 없습니다.
- `/log`의 시간 `t`는 uint16이라 약 18시간 뒤 0으로 돌아갑니다.
