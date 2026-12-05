# CanSat — Arduino UNO R4 WiFi 캔위성 시스템

Arduino UNO R4 WiFi로 만드는 캔위성용 비행 코드와 지상국(수신) 프로그램입니다. 캔위성이 직접 Wi-Fi를 만들고, 휴대폰이나 노트북이 거기에 접속해서 데이터를 받습니다.

```
cansat/
├── firmware/CanSat_R4/          ← 아두이노 스케치 (폴더째 Arduino IDE로 열기)
│   ├── CanSat_R4.ino            메인 코드
│   ├── config.h                 Wi-Fi 이름/비밀번호, 핀, 주기 설정
│   ├── arducam_mini.h           ArduCAM Mini 2MP 드라이버 (R4용)
│   ├── ov2640_regs.h            카메라 레지스터 표
│   ├── dashboard.h              보드에 들어가는 웹 대시보드 (PC용)
│   ├── mobile_dashboard.h       휴대폰 전용 화면
│   └── status_display.h         LED 매트릭스 상태 표시 / 안전한 시리얼 출력
├── lessons/                     ← 캠프용 단계별 코딩 수업 예제 9차시 (lessons/README.md)
├── tests/                       ← 부품 점검 예제: PartsTest(센서 3가지), GpsTest(GPS) (tests/README.md)
├── docs/                        ← 사용자 매뉴얼, 기술 문서, 학생 활동지, 준비 체크리스트, 강의 슬라이드 (docs/README.md)
└── ground_station/
    ├── cansat_ground_station.py PC 지상국 프로그램 (그래프, 사진, CSV 기록)
    ├── mock_cansat.py           하드웨어 없이 시험하는 캔위성 시뮬레이터
    ├── build_installer.bat      Windows 설치 프로그램 만들기 (더블클릭)
    ├── build_windows.bat        설치 없이 실행하는 exe 만들기
    ├── installer/               Inno Setup 설치 스크립트
    ├── icon.ico                 프로그램 아이콘
    └── requirements.txt
```

## 1. 배선

| 부품 | 부품 핀 | UNO R4 WiFi |
|---|---|---|
| **ArduCAM Mini 2MP** (8핀) | CS | **D10** |
| | MOSI | D11 |
| | MISO | D12 |
| | SCK | D13 |
| | SDA | SDA (A4) |
| | SCL | SCL (A5) |
| | VCC / GND | 5V / GND |
| **AHT20 + BMP280** | SDA / SCL | SDA / SCL (I2C 버스 공유) |
| | VCC / GND | 3.3V 또는 5V / GND (모듈 표기 확인) |
| **MPU6050** | SDA / SCL | SDA / SCL (I2C 버스 공유) |
| | VCC / GND | 5V / GND (GY-521 모듈 기준) |
| **NEO-7M GPS** | TX | **D0 (RX)** |
| | RX | D1 (TX) — 연결하지 않아도 됨 |
| | VCC / GND | 5V / GND |

I2C 장치 주소는 서로 겹치지 않으므로 SDA와 SCL을 모두 같은 선에 묶으면 됩니다.
카메라는 0x30, AHT20은 0x38, BMP280은 0x76 또는 0x77, MPU6050은 0x68입니다.
부팅하면 시리얼 모니터에 I2C 스캔 결과가 나오므로 배선을 확인할 때 쓰세요.

> **주의**
> - D0/D1(Serial1)은 USB 시리얼과 따로 동작하므로 업로드할 때 GPS를 빼지 않아도 됩니다.
> - R4의 D1(TX)은 5V 신호입니다. GPS RX가 3.3V 전용이면 D1을 연결하지 않거나 분압 저항을 쓰세요. NMEA 수신에는 GPS TX → D0 한 줄만 있으면 됩니다.
> - 부팅 직후 약 1초 동안 자이로 보정을 하니 캔위성을 움직이지 마세요.

## 2. 아두이노 코드 업로드

1. Arduino IDE → 보드 매니저에서 **Arduino UNO R4 Boards**를 설치합니다.
2. 라이브러리 매니저에서 아래를 설치합니다. 의존 라이브러리를 물어보면 *Install all*을 누르세요.
   - **Adafruit AHTX0**
   - **Adafruit BMP280 Library**
   - **TinyGPSPlus** (Mikal Hart)
   - Wi-Fi 라이브러리 `WiFiS3`는 보드 패키지에 들어 있습니다.
   - **ArduCAM 라이브러리는 설치하지 않아도 됩니다.** 공식 라이브러리는 UNO R4(Renesas)를 지원하지 않아서 컴파일 오류가 나므로, 필요한 기능만 `arducam_mini.h`에 직접 구현했습니다.
3. `firmware/CanSat_R4/CanSat_R4.ino`를 열고 `config.h`에서 Wi-Fi 설정을 확인한 뒤 업로드합니다.
4. 시리얼 모니터(115200bps)에서 센서마다 `[OK]`가 뜨는지 확인합니다.

```
===== CanSat R4 부팅 =====
[I2C] 발견된 주소: 0x30 0x38 0x68 0x77
[OK] AHT20
[OK] BMP280 @0x77
[OK] MPU6050 WHO_AM_I=0x68
[OK] ArduCAM OV2640 320x240
[OK] 지상 기준 기압: 1008.52 hPa
[WiFi] AP 모드  SSID: CANSAT-A1B2  PW: cansat1234  채널: 6
[WiFi] 대시보드 주소: http://192.168.4.1
```

## 3. Wi-Fi 연결 방식 (`config.h`)

| 모드 | 설정 | 접속 방법 |
|---|---|---|
| **AP 모드** (기본, 야외 권장) | `WIFI_MODE WIFI_MODE_AP` | 휴대폰/노트북을 Wi-Fi **CANSAT-xxxx** (비밀번호 `cansat1234`)에 연결 → `http://192.168.4.1`. `xxxx`는 보드마다 다르며 LED 매트릭스에 표시됨 |
| **STA 모드** | `WIFI_MODE WIFI_MODE_STA` + `STA_SSID`, `STA_PASSWORD` | 캔위성과 PC를 같은 공유기나 휴대폰 핫스팟에 연결합니다. 접속하면 시리얼 모니터에 IP가 나옵니다. 20초 안에 접속하지 못하면 자동으로 AP 모드로 바뀝니다. |


### 여러 대를 함께 쓸 때 (체험 캠프, 대회)
보드마다 **Wi-Fi 이름이 자동으로 다르게** 만들어집니다. 그래서 같은 코드를 모든 보드에 올려도 서로 섞이지 않습니다.

| `config.h` 설정 | Wi-Fi 이름 | 쓰는 경우 |
|---|---|---|
| `CANSAT_ID 0` (기본) | `CANSAT-A1B2` (보드 고유번호로 자동 생성) | 모든 보드에 **같은 코드**를 한 번에 올릴 때 |
| `CANSAT_ID 7` | `CANSAT-07` | 번호를 직접 정하고 싶을 때 (보드마다 바꿔서 업로드) |

- **내 캔위성 찾기**: 보드 가운데 **LED 매트릭스**에 이 보드의 번호(`A1B2` 또는 `07`)가 표시됩니다. 휴대폰 Wi-Fi 목록에서 같은 번호의 `CANSAT-…`에 연결하세요.
- **운영 팁**: 처음 켰을 때 LED에 나온 번호를 **스티커로 보드에 붙여 두면** 학생들이 헷갈리지 않습니다. 자동 번호는 보드마다 고정이라 껐다 켜도 같습니다.
- 접속한 화면 맨 위에도 `CANSAT-A1B2`처럼 이름이 나오니, 내 캔위성이 맞는지 확인할 수 있습니다.
- **채널 자동 분산**: 2.4GHz에서 서로 겹치지 않는 채널(1, 6, 11)로 보드를 나눠서 혼신을 줄입니다. 고정하려면 `AP_CHANNEL`에 번호를 넣으세요.
- **한 캔위성에 접속하는 기기는 1~2대로** 해 주세요. 보드는 요청을 한 번에 하나씩 처리하므로, 여러 명이 동시에 보면 모두 느려집니다. 보드가 받을 수 있는 접속 수에도 한계가 있습니다.
- 수십 대를 한 공간에서 켜면 2.4GHz 대역이 붐벼서 사진 전송이 느려질 수 있습니다. 사진은 160x120이나 320x240을 쓰세요.

## 3-1. 배터리 단독 운용 / LED 매트릭스 상태 표시

PC 없이 배터리로만 켜면 시리얼 모니터를 볼 수 없으므로, 보드 가운데 **LED 매트릭스**에 상태를 표시합니다.

```
 윗줄 글자                     맨 아랫줄 점 (켜짐 = 정상)
 ...  부팅 / 공유기 접속 중      ● ● ● ● ●           ●
 A1B2 핫스팟 준비 완료 (=이 보드 번호, 길면 흘러감)   AHT BMP MPU CAM GPS  1초마다 깜빡임 = 정상 동작 중
 STA  공유기 접속 완료
 NO   Wi-Fi 실패
```

- 전원: USB 보조배터리(USB-C), 또는 7.4V 리튬 배터리나 AA 6개를 **VIN**에 연결합니다. 9V 네모 건전지는 Wi-Fi 전류를 감당하지 못하니 쓰지 마세요.
- 일부 보조배터리는 사용 전류가 적으면 몇십 초 뒤 **자동으로 꺼집니다**. LED 매트릭스가 꺼지면 이 경우입니다.
- `WIFI_MODE_STA`로 두면 공유기가 있을 때 `CANSAT-…` 핫스팟이 생기지 않습니다. 야외에서는 `WIFI_MODE_AP`로 두세요.

## 4. 수신 프로그램 (두 가지)

### A. 웹 대시보드 — 설치할 것 없음
캔위성 Wi-Fi에 접속한 뒤 브라우저에서 **http://192.168.4.1** 을 열면 됩니다.
- 고도, 수직속도, 최고고도, 온도, 습도, 기압, 자세(인공수평계), GPS를 실시간으로 표시합니다.
- 고도, 온도, 가속도 그래프를 그립니다.
- 사진 촬영, 해상도 변경, 자동 촬영(5/10/30초), 사진 저장을 할 수 있습니다.
- 받은 데이터를 CSV로 다운로드할 수 있습니다.

### A-1. 안드로이드 / 아이폰 전용 화면
휴대폰 브라우저로 **http://192.168.4.1** 에 접속하면 **휴대폰 화면이 자동으로** 열립니다. `http://192.168.4.1/m`으로 직접 열어도 되고, PC 화면은 `/pc`입니다.
- 아래쪽 탭은 **요약**, **카메라**, **그래프**, **GPS** 네 가지입니다.
  - 요약: 큰 고도 숫자, 온도/습도, 자세
  - 카메라: 큰 촬영 버튼, 자동 촬영, 사진 저장
  - 그래프: 고도/온도/가속도
  - GPS: 좌표 복사, 지도 열기, 발사 지점에서 떨어진 **거리와 방향 화살표**, 이동 궤적. 착륙한 캔위성을 회수할 때 유용합니다.
- **앱처럼 쓰기**: 크롬 메뉴(⋮) → **홈 화면에 추가**를 누르면 홈 화면 아이콘으로 바로 실행됩니다.
- 접속이 자꾸 끊기면 휴대폰이 "인터넷 없음" Wi-Fi를 피하려는 것일 수 있습니다. **모바일 데이터를 끄거나** Wi-Fi 연결 시 "연결 유지"를 선택하세요.

### B. PC 지상국 프로그램 (Python)
그래프 4개(고도, 온도/기압, 자세/가속도, GPS 궤적)를 보여 주고, **CSV와 사진을 자동으로 저장**합니다.

```bash
cd cansat/ground_station
```

```bash
pip install -r requirements.txt
```

```bash
python cansat_ground_station.py
```

PC를 캔위성 Wi-Fi에 연결한 뒤 주소 `192.168.4.1`로 **[연결]**을 누릅니다.
기록은 `ground_station/logs/날짜_시간/` 폴더에 저장됩니다. 이 폴더에는 `telemetry.csv`와 `images/*.jpg`가 들어 있습니다.

### C. PC에 설치하기 (Windows 설치 프로그램)
Python이 없는 PC에도 설치할 수 있습니다. 설치하면 시작 메뉴, 바탕화면 아이콘, 제거 기능이 함께 생깁니다.

**방법 1 — GitHub에서 완성된 설치 파일 받기**
1. GitHub 저장소 → **Actions** 탭 → **CanSat ground station (Windows exe)** → 가장 최근 실행(초록색 체크)을 클릭합니다.
2. 아래쪽 **Artifacts**에서 내려받습니다.
   - **`CanSatGroundStation-Setup`**: 설치 프로그램입니다. 압축을 풀고 `CanSatGroundStation-Setup-1.0.0.exe`를 실행하세요.
   - `CanSatGroundStation-portable`: 설치 없이 바로 실행하는 exe 하나입니다. USB에 넣어 다닐 때 쓰세요.

**방법 2 — 내 PC에서 직접 만들기**
1. [Python](https://www.python.org/downloads/)을 설치합니다. 설치 화면에서 **"Add python.exe to PATH"**를 체크하세요.
2. [Inno Setup 6](https://jrsoftware.org/isdl.php)을 설치합니다.
3. `ground_station` 폴더의 **`build_installer.bat`**을 더블클릭합니다. 설치 파일이 `dist\CanSatGroundStation-Setup-1.0.0.exe`로 만들어집니다.
   - 설치 프로그램 없이 exe 하나만 필요하면 `build_windows.bat`을 쓰세요.

설치 시 참고:
- 기본 설치 위치는 내 계정용(`AppData\Local\Programs`)이라 관리자 권한이 필요 없습니다. 설치 화면에서 "모든 사용자"를 고르면 Program Files에 설치됩니다.
- 기록(CSV, 사진)은 **문서\CanSat_logs**에 저장됩니다. 시작 메뉴의 "CanSat 기록 폴더"로 바로 열 수 있습니다. 프로그램을 제거해도 기록은 지워지지 않습니다.
- 처음 실행하면 "Windows의 PC 보호" 경고가 나올 수 있습니다. **추가 정보 → 실행**을 누르세요. 서명되지 않은 프로그램이라 나오는 경고입니다.
- 제거: Windows 설정 → 앱 → "CanSat 지상국" → 제거

### 하드웨어 없이 시험하기
```bash
python mock_cansat.py
```
시뮬레이터를 켠 뒤 지상국 주소에 `127.0.0.1:8080`을 넣거나 브라우저로 `http://127.0.0.1:8080`을 엽니다.
대기 → 상승(150m) → 낙하산 하강 → 착륙 순서의 가상 비행 데이터가 나옵니다.

## 5. 통신 규약 (HTTP)

| 주소 | 내용 |
|---|---|
| `GET /` | 웹 대시보드 (휴대폰이면 휴대폰 화면) |
| `GET /m`, `GET /pc` | 휴대폰 화면 / PC 화면 강제 |
| `GET /data` | 텔레메트리 JSON |
| `GET /capture` | 사진을 찍어 JPEG로 전송 (320x240 기준 약 1~3초) |
| `GET /zero` | 현재 기압을 고도 0m 기준으로 다시 설정 |
| `GET /res?r=N` | 해상도 0=160x120, 1=320x240, 2=640x480, 3=800x600 |
| `GET /log?from=N` | **저장 후 전송**: 캔위성이 1초마다 저장한 기록(최근 10분)을 N번부터 최대 120개씩 CSV로. 첫 줄 `# next=… end=… oldest=…` |

**저장 후 전송**: 캔위성은 지상국과 연결이 끊겨도 1초마다 측정값을 보드 메모리에 저장합니다(최근 10분, `config.h`의 `LOG_SIZE`). 휴대폰 화면(`/m`)과 PC 지상국 프로그램은 다시 연결되면 놓친 기록을 받아 빈 곳을 채우고, 그 구간을 **보라색**으로 표시합니다. PC 웹 화면(`/pc`)은 실시간 값만 보여 줍니다.

`/data` 예시:
```json
{"pkt":123,"ms":61234,"state":"DESCENT","temp":21.45,"hum":44.8,"btemp":22.10,
 "press":1002.31,"alt":52.40,"alt_abs":89.2,"vs":-5.93,"max_alt":148.7,"ground_hpa":1008.52,
 "ax":0.012,"ay":-0.031,"az":0.987,"gx":1.2,"gy":-0.4,"gz":38.5,"roll":4.1,"pitch":-2.3,"acc":0.988,
 "fix":true,"lat":37.566512,"lon":126.978011,"galt":91.3,"gspd":3.2,"course":45.0,"sats":9,"hdop":1.1,
 "utc":"03:12:45","gps_chars":48211,"aht_ok":true,"bmp_ok":true,"mpu_ok":true,"cam_ok":true,
 "cam_res":"320x240","photos":12,"photo_bytes":9832,"rssi":0}
```

비행 상태(`state`)는 기압 고도로 자동 판정합니다: `STANDBY` → `ASCENT`(8m 이상, 상승 중) → `DESCENT`(최고점에서 3m 하강) → `LANDED`(5m 이하에서 5초 정지). 기준값은 `config.h`에서 바꿀 수 있습니다.

## 6. 문제 해결

| 증상 | 확인할 것 |
|---|---|
| `[실패] 카메라 SPI` | CS가 D10에 연결됐는지, D11/D12/D13 배선 |
| `[실패] 카메라 I2C` | 카메라 SDA/SCL이 연결됐는지 (SPI만 연결하면 안 됨) |
| BMP280 실패 | I2C 스캔에 0x76/0x77이 보이는지. 보이지 않으면 배선이나 전원 확인 |
| GPS "데이터 없음" | GPS TX → D0인지 (TX끼리 연결하면 안 됨), 보레이트 9600 |
| GPS "위성 찾는 중" | 실외에서 처음 FIX까지 1~5분 걸림. 모듈 LED가 깜빡이면 FIX된 것 |
| 사진이 느림 | 해상도를 160x120이나 320x240으로 낮추고, 휴대폰과 캔위성 사이 거리를 줄임 |
| 대시보드 접속 안 됨 | 휴대폰이 "인터넷 없음"이라며 Wi-Fi를 끊을 수 있음 → "연결 유지" 선택, 모바일 데이터 끄기 |

> Wi-Fi(2.4GHz) 도달 거리는 환경에 따라 다르지만 보통 수십~100m 정도입니다. 높은 고도까지 날린다면 데이터를 SD 카드에 저장하거나 LoRa 같은 장거리 무선을 함께 쓰는 것을 고려하세요.

---
카메라 레지스터 표(`ov2640_regs.h`)는 [ArduCAM Arduino 라이브러리](https://github.com/ArduCAM/Arduino)(MIT License)에서 가져왔습니다.
