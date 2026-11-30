// ============================================================================
//  ArduCAM Mini 2MP (OV2640) 경량 드라이버 — UNO R4 (Renesas) 용
//  공식 ArduCAM 라이브러리는 R4를 지원하지 않아 필요한 기능만 직접 구현했습니다.
//   - SPI : ArduChip(FIFO 제어, 이미지 읽기)
//   - I2C : OV2640 센서 레지스터 설정 (SCCB, 주소 0x30)
// ============================================================================
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include "ov2640_regs.h"

class ArduCamMini {
public:
  // ArduChip 레지스터
  static const uint8_t REG_TEST   = 0x00;
  static const uint8_t REG_FIFO   = 0x04;
  static const uint8_t REG_RESET  = 0x07;
  static const uint8_t REG_TRIG   = 0x41;
  static const uint8_t REG_SIZE1  = 0x42;
  static const uint8_t REG_SIZE2  = 0x43;
  static const uint8_t REG_SIZE3  = 0x44;
  static const uint8_t BURST_READ = 0x3C;

  static const uint8_t FIFO_CLEAR = 0x01;
  static const uint8_t FIFO_START = 0x02;
  static const uint8_t CAP_DONE   = 0x08;

  static const uint32_t MAX_FIFO  = 0x5FFFF;   // 384KB
  static const uint8_t SCCB_ADDR  = 0x30;      // 0x60 >> 1

  explicit ArduCamMini(uint8_t csPin) : _cs(csPin) {}

  // 반환: 0=성공, 1=SPI 실패, 2=I2C(센서) 실패
  uint8_t begin(uint8_t res) {
    pinMode(_cs, OUTPUT);
    digitalWrite(_cs, HIGH);

    // ArduChip(CPLD) 리셋
    writeReg(REG_RESET, 0x80); delay(100);
    writeReg(REG_RESET, 0x00); delay(100);

    // SPI 확인: 테스트 레지스터 쓰고 읽기
    bool spiOk = false;
    for (int i = 0; i < 5 && !spiOk; i++) {
      writeReg(REG_TEST, 0x55);
      spiOk = (readReg(REG_TEST) == 0x55);
      if (!spiOk) delay(200);
    }
    if (!spiOk) return 1;

    // I2C 확인: OV2640 칩 ID (0x26, 0x41/0x42)
    sccbWrite(0xFF, 0x01);
    uint8_t vid = 0, pid = 0;
    sccbRead(0x0A, vid);
    sccbRead(0x0B, pid);
    if (vid != 0x26 || (pid != 0x41 && pid != 0x42)) return 2;

    // JPEG 모드 초기화 (ArduCAM InitCAM 과 동일한 순서)
    sccbWrite(0xFF, 0x01);
    sccbWrite(0x12, 0x80);
    delay(100);
    sccbWriteTable(OV2640_JPEG_INIT);
    sccbWriteTable(OV2640_YUV422);
    sccbWriteTable(OV2640_JPEG);
    sccbWrite(0xFF, 0x01);
    sccbWrite(0x15, 0x00);
    setResolution(res);
    delay(500);
    clearFifoFlag();
    _ok = true;
    return 0;
  }

  bool ok() const { return _ok; }
  uint8_t resolution() const { return _res; }

  void setResolution(uint8_t res) {
    switch (res) {
      case 0:  sccbWriteTable(OV2640_160x120_JPEG); break;
      case 2:  sccbWriteTable(OV2640_640x480_JPEG); break;
      case 3:  sccbWriteTable(OV2640_800x600_JPEG); break;
      default: sccbWriteTable(OV2640_320x240_JPEG); res = 1; break;
    }
    _res = res;
  }

  static const char* resName(uint8_t r) {
    switch (r) {
      case 0: return "160x120";
      case 2: return "640x480";
      case 3: return "800x600";
      default: return "320x240";
    }
  }

  // 촬영 시작 후 완료까지 대기. 반환: FIFO에 저장된 바이트 수 (0 = 실패)
  // idle 콜백은 기다리는 동안 계속 호출됩니다 (GPS 수신 등).
  uint32_t capture(void (*idle)(), uint32_t timeoutMs = 3000) {
    if (!_ok) return 0;
    writeReg(REG_FIFO, FIFO_CLEAR);   // flush + clear done flag
    writeReg(REG_FIFO, FIFO_START);   // start capture
    uint32_t t0 = millis();
    while (!(readReg(REG_TRIG) & CAP_DONE)) {
      if (idle) idle();
      if (millis() - t0 > timeoutMs) return 0;
    }
    uint32_t len = fifoLength();
    if (len == 0 || len >= MAX_FIFO) { clearFifoFlag(); return 0; }
    return len;
  }

  // 버스트 읽기 시작/종료 — 사이에서 readByte() 를 반복 호출
  void beginBurst() {
    SPI.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));
    digitalWrite(_cs, LOW);
    SPI.transfer(BURST_READ);
  }
  uint8_t readByte() { return SPI.transfer(0x00); }
  void endBurst() {
    digitalWrite(_cs, HIGH);
    SPI.endTransaction();
    clearFifoFlag();
  }

private:
  uint8_t _cs;
  uint8_t _res = 1;
  bool _ok = false;

  void writeReg(uint8_t addr, uint8_t val) {
    SPI.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));
    digitalWrite(_cs, LOW);
    SPI.transfer(addr | 0x80);
    SPI.transfer(val);
    digitalWrite(_cs, HIGH);
    SPI.endTransaction();
  }
  uint8_t readReg(uint8_t addr) {
    SPI.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));
    digitalWrite(_cs, LOW);
    SPI.transfer(addr & 0x7F);
    uint8_t v = SPI.transfer(0x00);
    digitalWrite(_cs, HIGH);
    SPI.endTransaction();
    return v;
  }
  void clearFifoFlag() { writeReg(REG_FIFO, FIFO_CLEAR); }
  uint32_t fifoLength() {
    uint32_t l1 = readReg(REG_SIZE1);
    uint32_t l2 = readReg(REG_SIZE2);
    uint32_t l3 = readReg(REG_SIZE3) & 0x7F;
    return ((l3 << 16) | (l2 << 8) | l1) & 0x07FFFFF;
  }

  bool sccbWrite(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(SCCB_ADDR);
    Wire.write(reg);
    Wire.write(val);
    bool ok = (Wire.endTransmission() == 0);
    delay(1);
    return ok;
  }
  bool sccbRead(uint8_t reg, uint8_t& val) {
    Wire.beginTransmission(SCCB_ADDR);
    Wire.write(reg);
    Wire.endTransmission();
    Wire.requestFrom((uint8_t)SCCB_ADDR, (size_t)1);
    if (!Wire.available()) return false;
    val = Wire.read();
    delay(1);
    return true;
  }
  void sccbWriteTable(const SensorReg* t) {
    for (; !(t->reg == 0xFF && t->val == 0xFF); t++) sccbWrite(t->reg, t->val);
  }
};
