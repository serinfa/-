#!/usr/bin/env python3
"""
캔위성 시뮬레이터 — 하드웨어 없이 지상국/웹 대시보드를 시험할 때 사용합니다.

  python mock_cansat.py            → http://127.0.0.1:8080
  python cansat_ground_station.py  → 주소 칸에 127.0.0.1:8080 입력 후 [연결]

실제 보드와 같은 경로(/, /data, /capture, /zero, /res)를 제공하며,
상승 → 낙하 → 착륙하는 가상 비행 데이터를 만듭니다.
"""
import http.server
import io
import json
import math
import os
import random
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
FW = os.path.join(HERE, "..", "firmware", "CanSat_R4")
T0 = time.time()
state = {"pkt": 0, "photos": 0, "ground": 1008.5, "res": 1, "outage": False}
LOG = []          # 1초마다 쌓는 기록 (보드의 /log 흉내)
LOG_SIZE = 600


def page_html(header_file):
    src = open(os.path.join(FW, header_file), encoding="utf-8").read()
    m = re.search(r'R"rawliteral\((.*)\)rawliteral"', src, re.S)
    return m.group(1).encode("utf-8")


def flight_profile(t):
    """0~20s 대기, 20~35s 상승(150m), 이후 낙하산 하강 6m/s, 착륙."""
    if t < 20:
        return 0.0, "STANDBY"
    if t < 35:
        return 150 * ((t - 20) / 15) ** 0.7, "ASCENT"
    alt = 150 - 6 * (t - 35)
    if alt > 0:
        return alt, "DESCENT"
    return 0.0, "LANDED"


def telemetry(count=True):
    t = time.time() - T0
    alt, st = flight_profile(t)
    alt += random.gauss(0, 0.15)
    press = state["ground"] * (1 - alt / 44330) ** (1 / 0.1903)
    if count:
        state["pkt"] += 1
    spin = t * 40 if st == "DESCENT" else 0
    fix = t > 8
    return {
        "pkt": state["pkt"], "ms": int(t * 1000), "state": st, "name": "CANSAT-A1B2", "id": "A1B2",
        "temp": 21.5 - alt * 0.0065 + random.gauss(0, 0.05), "hum": 45 + random.gauss(0, 0.3),
        "btemp": 22.1 - alt * 0.0065, "press": press, "alt": alt,
        "alt_abs": alt + 38, "vs": -6.0 if st == "DESCENT" else (8.0 if st == "ASCENT" else 0.0),
        "max_alt": min(150.0, max(alt, 0)), "ground_hpa": state["ground"],
        "ax": 0.05 * math.sin(t), "ay": 0.04 * math.cos(t), "az": 1.0 + random.gauss(0, 0.02),
        "gx": random.gauss(0, 1), "gy": random.gauss(0, 1), "gz": 40.0 if st == "DESCENT" else 0.0,
        "roll": 12 * math.sin(t / 2 + spin / 100), "pitch": 8 * math.cos(t / 3), "acc": 1.0 + random.gauss(0, 0.02),
        "fix": fix, "lat": 37.5665 + t * 2e-6 if fix else None, "lon": 126.9780 + t * 3e-6 if fix else None,
        "galt": alt + 40 if fix else None, "gspd": 3.2 if fix else None, "course": 45.0 if fix else None,
        "sats": 9 if fix else 2, "hdop": 1.1 if fix else None, "utc": time.strftime("%H:%M:%S", time.gmtime()),
        "gps_chars": int(t * 400),
        "aht_ok": True, "bmp_ok": True, "mpu_ok": True, "cam_ok": True,
        "cam_res": ["160x120", "320x240", "640x480", "800x600"][state["res"]],
        "photos": state["photos"], "photo_bytes": 9800, "rssi": 0,
        "log_seq": len(LOG), "log_size": LOG_SIZE,
    }


def logger():
    """보드처럼 1초마다 기록을 쌓음 (통신이 끊겨도 계속)."""
    while True:
        d = telemetry(count=False)
        LOG.append((len(LOG), int(time.time() - T0), d["alt"], d["temp"], d["hum"], d["roll"], d["pitch"],
                    d["acc"], d["fix"], d["sats"], d["lat"], d["lon"]))
        time.sleep(1)


def log_csv(frm):
    end = len(LOG)
    oldest = max(0, end - LOG_SIZE)
    if frm < oldest or frm > end:
        frm = oldest
    to = min(end, frm + 120)
    out = [f"# next={to} end={end} oldest={oldest}", "seq,t,alt,temp,hum,roll,pitch,acc,fix,sats,lat,lon"]
    for r in LOG[frm:to]:
        seq, t, alt, temp, hum, roll, pitch, acc, fix, sats, lat, lon = r
        out.append(f"{seq},{t},{alt:.1f},{temp:.1f},{hum:.0f},{roll:.0f},{pitch:.0f},{acc:.2f},{int(fix)},{sats},"
                   + (f"{lat:.6f},{lon:.6f}" if fix else ","))
    return ("\n".join(out) + "\n").encode()


def fake_jpeg():
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        return None  # pillow 가 없으면 사진 기능은 503
    w, h = [(160, 120), (320, 240), (640, 480), (800, 600)][state["res"]]
    img = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(img)
    for y in range(h):
        d.line([(0, y), (w, y)], fill=(40, 90 + y * 120 // h, 200 - y * 120 // h))
    d.text((10, 10), f"MOCK CANSAT #{state['photos']}  {time.strftime('%H:%M:%S')}", fill=(255, 255, 255))
    buf = io.BytesIO()
    img.save(buf, "JPEG", quality=80)
    return buf.getvalue()


class Handler(http.server.BaseHTTPRequestHandler):
    def _send(self, code, ctype, body):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        p = self.path
        if p.startswith("/mock/outage"):           # 시험용: 통신 끊김 흉내 (/mock/outage?on=1)
            state["outage"] = "on=1" in p
            self._send(200, "text/plain", b"ok")
            return
        if state["outage"] and not p.startswith("/m") and p not in ("/", "/pc"):
            time.sleep(2)                            # 응답 없음 = 신호 끊김
            self.close_connection = True
            return
        mobile = "Mobile" in self.headers.get("User-Agent", "")
        if p in ("/m", "/m/") or (p == "/" and mobile):
            self._send(200, "text/html; charset=utf-8", page_html("mobile_dashboard.h"))
        elif p == "/pc" or p == "/" or p.startswith("/index"):
            self._send(200, "text/html; charset=utf-8", page_html("dashboard.h"))
        elif p.startswith("/log"):
            m = re.search(r"from=(\d+)", p)
            self._send(200, "text/csv", log_csv(int(m.group(1)) if m else 0))
        elif p.startswith("/data"):
            self._send(200, "application/json", json.dumps(telemetry()).encode())
        elif p.startswith("/capture"):
            time.sleep(0.8)  # 실제 촬영/전송 지연 흉내
            jpg = fake_jpeg()
            if jpg is None:
                self._send(503, "text/plain", b"pip install pillow")
                return
            state["photos"] += 1
            self._send(200, "image/jpeg", jpg)
        elif p.startswith("/zero"):
            state["ground"] = telemetry()["press"]
            self._send(200, "application/json", b'{"ok":true}')
        elif p.startswith("/res"):
            m = re.search(r"r=(\d)", p)
            state["res"] = min(3, int(m.group(1))) if m else 1
            self._send(200, "application/json", b'{"ok":true}')
        else:
            self._send(404, "text/plain", b"not found")

    def log_message(self, *a):
        pass


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
    import threading
    threading.Thread(target=logger, daemon=True).start()
    print(f"모의 캔위성 실행 중: http://127.0.0.1:{port}  (Ctrl+C 종료)")
    http.server.ThreadingHTTPServer(("0.0.0.0", port), Handler).serve_forever()
