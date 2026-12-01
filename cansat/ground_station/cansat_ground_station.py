#!/usr/bin/env python3
"""
CanSat 지상국 (PC용 수신 프로그램)

캔위성(Arduino UNO R4 WiFi)과 Wi-Fi로 연결해서
  - 텔레메트리(기압/온도/습도/고도/자세/GPS)를 실시간 표시하고 그래프로 그립니다.
  - 카메라 사진을 촬영/수신하고 자동으로 저장합니다.
  - 모든 데이터를 CSV 파일로 기록합니다.

사용법
  1) PC를 캔위성 Wi-Fi(기본: CANSAT-R4 / cansat1234)에 연결
  2) pip install -r requirements.txt
  3) python cansat_ground_station.py   (주소 기본값 192.168.4.1)

외부 패키지: matplotlib(그래프), pillow(사진 표시). 없으면 해당 기능만 꺼집니다.
"""
import csv
import io
import json
import math
import os
import queue
import sys
import threading
import time
import tkinter as tk
import urllib.error
import urllib.request
from collections import deque
from datetime import datetime
from tkinter import messagebox, ttk

try:
    from PIL import Image, ImageTk
except ImportError:
    Image = None

try:
    import matplotlib

    matplotlib.use("TkAgg")
    from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg
    from matplotlib.figure import Figure
except ImportError:
    Figure = None

DEFAULT_HOST = "192.168.4.1"
HISTORY = 3600  # 그래프에 보관할 기록 수 (캔위성 기록은 1초에 1개 → 1시간)
RES_NAMES = ["160x120", "320x240", "640x480", "800x600"]
# 해상도별로 선택할 수 있는 자동촬영 간격 (전송 시간보다 짧은 간격은 제외)
AUTO_ALL = ["끔", "연속", "1초", "2초", "3초", "5초", "10초", "30초", "60초"]
AUTO_ALLOWED = {
    "160x120": AUTO_ALL,
    "320x240": ["끔", "연속", "2초", "3초", "5초", "10초", "30초", "60초"],
    "640x480": ["끔", "5초", "10초", "30초", "60초"],
    "800x600": ["끔", "10초", "30초", "60초"],
}  # 그래프에 보관할 점 개수
if getattr(sys, "frozen", False):
    # exe 로 실행할 때: 문서 폴더에 저장 (exe 내부 임시 폴더는 종료 시 지워짐)
    LOG_DIR = os.path.join(os.path.expanduser("~"), "Documents", "CanSat_logs")
else:
    LOG_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "logs")

LOG_FIELDS = ["seq", "t", "alt", "temp", "hum", "roll", "pitch", "acc", "fix", "sats", "lat", "lon", "late"]

CSV_FIELDS = [
    "pc_time", "pkt", "ms", "state",
    "alt", "alt_abs", "vs", "max_alt", "press", "temp", "hum", "btemp",
    "ax", "ay", "az", "gx", "gy", "gz", "roll", "pitch", "acc",
    "fix", "lat", "lon", "galt", "gspd", "course", "sats", "hdop", "utc",
    "photos", "rssi",
]


def fmt(v, digits=1, unit=""):
    if v is None:
        return "--"
    if isinstance(v, (int, float)):
        return f"{v:.{digits}f}{unit}"
    return str(v)


class CanSatLink:
    """HTTP로 캔위성과 통신하는 백그라운드 스레드."""

    def __init__(self, out_queue):
        self.q = out_queue
        self.host = DEFAULT_HOST
        self.interval = 0.5
        self.running = False
        self.lock = threading.Lock()  # 보드의 웹서버는 한 번에 한 요청만 처리
        self.thread = None
        self.log_next = 0             # 다음에 받을 캔위성 기록 번호 (저장 후 전송)
        self.last_log_pull = 0.0

    def url(self, path):
        return f"http://{self.host}{path}"

    def get(self, path, timeout=3.0):
        with self.lock:
            with urllib.request.urlopen(self.url(path), timeout=timeout) as r:
                return r.status, r.read()

    def start(self, host, interval):
        self.host = host
        self.interval = interval
        if self.running:
            return
        self.running = True
        self.thread = threading.Thread(target=self._loop, daemon=True)
        self.thread.start()

    def stop(self):
        self.running = False

    def _loop(self):
        while self.running:
            t0 = time.time()
            try:
                _, body = self.get("/data")
                d = json.loads(body.decode("utf-8"))
                if d.get("log_seq") is not None and d["log_seq"] < self.log_next:
                    self.log_next = 0                     # 캔위성이 다시 켜짐 → 기록을 처음부터
                    self.q.put(("log_reset", None))
                self.q.put(("data", d))
                if time.time() - self.last_log_pull > 2:
                    self.last_log_pull = time.time()
                    self._pull_log()
            except (urllib.error.URLError, OSError, ValueError) as e:
                self.q.put(("error", str(e)))
            time.sleep(max(0.05, self.interval - (time.time() - t0)))

    def _pull_log(self):
        """캔위성이 1초마다 저장한 기록을 받아 옴. 신호가 끊긴 동안의 기록도 여기서 채워짐."""
        for _ in range(15):
            _, body = self.get(f"/log?from={self.log_next}", timeout=6)
            lines = body.decode("utf-8").strip().split("\n")
            head = dict(kv.split("=") for kv in lines[0].lstrip("# ").split())
            nxt, end = int(head["next"]), int(head["end"])
            recs = []
            for ln in lines[2:]:
                c = ln.split(",")
                if len(c) < 12 or int(c[0]) < self.log_next:
                    continue
                num = lambda i: float(c[i]) if c[i] != "" else None
                recs.append({"seq": int(c[0]), "t": int(c[1]), "alt": num(2), "temp": num(3), "hum": num(4),
                             "roll": num(5), "pitch": num(6), "acc": num(7), "fix": c[8] == "1",
                             "sats": int(c[9]), "lat": num(10), "lon": num(11),
                             "late": end - int(c[0]) > 5})   # 5초보다 늦게 받은 기록 = 끊긴 동안 저장된 것
            if recs:
                self.q.put(("log", recs))
            self.log_next = nxt
            if nxt >= end:
                break

    def capture_async(self):
        def work():
            try:
                t0 = time.time()
                status, body = self.get("/capture", timeout=25)
                if status == 200 and body[:2] == b"\xff\xd8":
                    self.q.put(("image", (body, time.time() - t0)))
                else:
                    self.q.put(("cam_error", body[:60].decode("latin-1", "replace")))
            except (urllib.error.URLError, OSError) as e:
                self.q.put(("cam_error", str(e)))

        threading.Thread(target=work, daemon=True).start()

    def command_async(self, path):
        def work():
            try:
                self.get(path)
                self.q.put(("info", f"명령 완료: {path}"))
            except (urllib.error.URLError, OSError) as e:
                self.q.put(("error", str(e)))

        threading.Thread(target=work, daemon=True).start()


class GroundStation(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("CanSat 지상국 — UNO R4 WiFi")
        try:  # 창 아이콘 (exe 안에 포함된 경우 _MEIPASS 에서 찾음)
            base = getattr(sys, "_MEIPASS", os.path.dirname(os.path.abspath(__file__)))
            self.iconbitmap(os.path.join(base, "icon.ico"))
        except Exception:
            pass
        self.geometry("1440x860")
        self.minsize(1000, 680)

        self.q = queue.Queue()
        self.link = CanSatLink(self.q)
        self.last_rx = 0.0
        self.csv_file = None
        self.csv_writer = None
        self.session_dir = None
        self.capturing = False
        self.last_auto_capture = 0.0
        self.photo_ref = None
        self.last_img = None       # 원본 크기 사진 (PIL)
        self.viewer = None         # 크게 보기 창
        self._fit_job = None
        self.hist = {k: deque(maxlen=HISTORY) for k in ("t", "alt", "temp", "hum", "acc", "roll", "pitch", "late")}
        self.track = deque(maxlen=HISTORY)   # (경도, 위도, 늦게 받음?)
        self.filled = 0
        self.log_csv = None
        self.t_start = None

        self._build_ui()
        self.after(100, self._process_queue)
        self.after(500, self._tick)
        self.protocol("WM_DELETE_WINDOW", self._on_close)

    # ------------------------------------------------------------------ UI
    def _build_ui(self):
        style = ttk.Style(self)
        try:
            style.theme_use("clam")
        except tk.TclError:
            pass
        style.configure("Big.TLabel", font=("Segoe UI", 22, "bold"))
        style.configure("Val.TLabel", font=("Consolas", 12))
        style.configure("Key.TLabel", foreground="#666")

        # 상단 연결 바
        top = ttk.Frame(self, padding=8)
        top.pack(fill="x")
        ttk.Label(top, text="캔위성 주소").pack(side="left")
        self.host_var = tk.StringVar(value=DEFAULT_HOST)
        ttk.Entry(top, textvariable=self.host_var, width=16).pack(side="left", padx=4)
        ttk.Label(top, text="수신 주기(s)").pack(side="left", padx=(10, 0))
        self.interval_var = tk.StringVar(value="0.5")
        ttk.Combobox(top, textvariable=self.interval_var, values=["0.2", "0.5", "1", "2"], width=5,
                     state="readonly").pack(side="left", padx=4)
        self.conn_btn = ttk.Button(top, text="연결", command=self._toggle_connect)
        self.conn_btn.pack(side="left", padx=8)
        ttk.Button(top, text="고도 0m 설정", command=self._zero).pack(side="left", padx=4)
        ttk.Button(top, text="로그 폴더 열기", command=self._open_logs).pack(side="left", padx=4)
        self.status_var = tk.StringVar(value="연결 안 됨")
        self.status_lbl = tk.Label(top, textvariable=self.status_var, fg="#c00", font=("Segoe UI", 11, "bold"))
        self.status_lbl.pack(side="right")

        body = ttk.Frame(self, padding=(8, 0, 8, 8))
        body.pack(fill="both", expand=True)
        body.columnconfigure(1, weight=3)   # 그래프
        body.columnconfigure(2, weight=2)   # 카메라 (창을 키우면 사진도 커짐)
        body.rowconfigure(0, weight=1)

        # 왼쪽: 수치 패널
        left = ttk.Frame(body)
        left.grid(row=0, column=0, sticky="ns", padx=(0, 8))
        self.vals = {}

        def group(title, items):
            lf = ttk.LabelFrame(left, text=title, padding=6)
            lf.pack(fill="x", pady=4)
            for i, (key, label) in enumerate(items):
                ttk.Label(lf, text=label, style="Key.TLabel").grid(row=i, column=0, sticky="w")
                var = tk.StringVar(value="--")
                ttk.Label(lf, textvariable=var, style="Val.TLabel", width=20).grid(row=i, column=1, sticky="w")
                self.vals[key] = var

        bigf = ttk.LabelFrame(left, text="고도 (지상 기준)", padding=6)
        bigf.pack(fill="x", pady=4)
        self.alt_big = tk.StringVar(value="-- m")
        ttk.Label(bigf, textvariable=self.alt_big, style="Big.TLabel").pack(anchor="w")

        group("비행", [("state", "비행 상태"), ("pkt", "패킷 번호"), ("vs", "수직 속도"),
                      ("max_alt", "최고 고도"), ("alt_abs", "해면 기준 고도")])
        group("환경 (AHT20 + BMP280)", [("temp", "온도"), ("hum", "습도"), ("press", "기압"), ("btemp", "BMP 온도")])
        group("자세 (MPU6050)", [("rp", "Roll / Pitch"), ("acc", "가속도 크기"),
                               ("axyz", "가속도 XYZ (g)"), ("gxyz", "자이로 XYZ (°/s)")])
        group("GPS (NEO-7M)", [("fix", "상태"), ("lat", "위도"), ("lon", "경도"), ("galt", "GPS 고도"),
                              ("gspd", "속도"), ("sats", "위성 / HDOP"), ("utc", "UTC 시각")])
        group("시스템", [("sensors", "센서"), ("rssi", "Wi-Fi 신호"), ("log", "기록 파일"),
                       ("filled", "캔위성 기록")])

        # 가운데: 그래프
        mid = ttk.Frame(body)
        mid.grid(row=0, column=1, sticky="nsew")
        if Figure is not None:
            self.fig = Figure(figsize=(7, 6), dpi=90)
            self.ax_alt = self.fig.add_subplot(2, 2, 1)
            self.ax_env = self.fig.add_subplot(2, 2, 2)
            self.ax_imu = self.fig.add_subplot(2, 2, 3)
            self.ax_map = self.fig.add_subplot(2, 2, 4)
            self.fig.tight_layout(pad=2.0)
            self.canvas = FigureCanvasTkAgg(self.fig, master=mid)
            self.canvas.get_tk_widget().pack(fill="both", expand=True)
        else:
            ttk.Label(mid, text="matplotlib 이 없어 그래프를 표시하지 않습니다.\n"
                                "pip install matplotlib").pack(expand=True)

        # 오른쪽: 카메라
        right = ttk.LabelFrame(body, text="카메라 (ArduCAM Mini 2MP)", padding=6)
        right.grid(row=0, column=2, sticky="nsew", padx=(8, 0))
        # 조작 버튼은 아래쪽에 고정하고, 남는 공간을 모두 사진이 차지합니다.
        self.cam_var = tk.StringVar(value="")
        ttk.Label(right, textvariable=self.cam_var, wraplength=460).pack(side="bottom", anchor="w", pady=6)
        row2 = ttk.Frame(right)
        row2.pack(side="bottom", fill="x")
        row = ttk.Frame(right)
        row.pack(side="bottom", fill="x", pady=6)
        self.img_frame = tk.Frame(right, bg="black", width=480, height=360)
        self.img_frame.pack(side="top", fill="both", expand=True)
        self.img_frame.pack_propagate(False)
        self.img_label = tk.Label(self.img_frame, text="사진 없음\n(더블클릭: 크게 보기)", bg="black", fg="white")
        self.img_label.pack(fill="both", expand=True)
        self.img_frame.bind("<Configure>", lambda e: self._schedule_fit())
        self.img_label.bind("<Double-Button-1>", lambda e: self._open_viewer())
        ttk.Button(row, text="📷 촬영", command=self._capture).pack(side="left")
        self.res_var = tk.StringVar(value="320x240")
        res_box = ttk.Combobox(row, textvariable=self.res_var, width=9, state="readonly",
                               values=RES_NAMES)
        res_box.pack(side="left", padx=4)
        res_box.bind("<<ComboboxSelected>>", self._set_res)
        ttk.Button(row, text="⛶ 크게 보기", command=self._open_viewer).pack(side="left")
        ttk.Label(row2, text="자동 촬영").pack(side="left")
        self.auto_var = tk.StringVar(value="끔")
        self.auto_box = ttk.Combobox(row2, textvariable=self.auto_var, width=8, state="readonly",
                                     values=AUTO_ALLOWED["320x240"])
        self.auto_box.pack(side="left", padx=4)
        self.limit_var = tk.StringVar(value="")
        ttk.Label(row2, textvariable=self.limit_var, foreground="#b36b00").pack(side="left", padx=4)
        self.res_synced = False
        self._apply_limits()

        # 하단 메시지
        self.msg_var = tk.StringVar(value="PC를 캔위성 Wi-Fi(CANSAT-R4)에 연결한 뒤 [연결]을 누르세요.")
        ttk.Label(self, textvariable=self.msg_var, padding=(8, 2)).pack(fill="x", side="bottom")

    # ------------------------------------------------------------- 동작
    def _toggle_connect(self):
        if self.link.running:
            self.link.stop()
            self.conn_btn.config(text="연결")
            self._close_log()
            self.msg_var.set("연결 해제")
            return
        try:
            interval = float(self.interval_var.get())
        except ValueError:
            interval = 0.5
        self._open_log()
        self.link.start(self.host_var.get().strip(), interval)
        self.conn_btn.config(text="연결 해제")
        self.msg_var.set(f"{self.host_var.get()} 에서 데이터 수신 중...")

    def _open_log(self):
        stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        self.session_dir = os.path.join(LOG_DIR, stamp)
        os.makedirs(os.path.join(self.session_dir, "images"), exist_ok=True)
        path = os.path.join(self.session_dir, "telemetry.csv")
        self.csv_file = open(path, "w", newline="", encoding="utf-8-sig")  # 엑셀 한글 호환
        self.csv_writer = csv.DictWriter(self.csv_file, fieldnames=CSV_FIELDS, extrasaction="ignore")
        self.csv_writer.writeheader()
        self.vals["log"].set(os.path.relpath(path, LOG_DIR))
        self.log_csv = open(os.path.join(self.session_dir, "cansat_log.csv"), "w", newline="", encoding="utf-8-sig")
        self.log_writer = csv.DictWriter(self.log_csv, fieldnames=LOG_FIELDS, extrasaction="ignore")
        self.log_writer.writeheader()

    def _close_log(self):
        if self.csv_file:
            self.csv_file.close()
        if self.log_csv:
            self.log_csv.close()
            self.log_csv = None
        self.csv_file = None
        self.csv_writer = None

    def _open_logs(self):
        os.makedirs(LOG_DIR, exist_ok=True)
        target = self.session_dir or LOG_DIR
        try:
            if os.name == "nt":
                os.startfile(target)  # type: ignore[attr-defined]
            elif os.uname().sysname == "Darwin":
                os.system(f'open "{target}"')
            else:
                os.system(f'xdg-open "{target}"')
        except Exception:
            messagebox.showinfo("로그 폴더", target)

    def _zero(self):
        if messagebox.askyesno("고도 기준", "현재 기압을 고도 0m 기준으로 설정할까요?"):
            self.link.host = self.host_var.get().strip()
            self.link.command_async("/zero")

    def _apply_limits(self):
        """선택한 해상도에서 불가능한 자동촬영 간격을 목록에서 빼고, 필요하면 바꿈."""
        allowed = AUTO_ALLOWED[self.res_var.get()]
        self.auto_box.config(values=allowed)
        shortest = next(x for x in allowed if x.endswith("초"))   # 가장 짧은 초 단위 간격
        msg = ("연속 또는 " if "연속" in allowed else "") + f"{shortest} 이상"
        if self.auto_var.get() not in allowed:
            self.auto_var.set(shortest)
            msg += f" → {shortest}(으)로 변경"
        self.limit_var.set(msg)

    def _set_res(self, _evt=None):
        self._apply_limits()
        idx = RES_NAMES.index(self.res_var.get())
        self.link.host = self.host_var.get().strip()
        self.link.command_async(f"/res?r={idx}")

    def _capture(self):
        if self.capturing:
            return
        self.capturing = True
        self.cam_var.set("촬영 중...")
        self.link.host = self.host_var.get().strip()
        self.link.capture_async()

    # ------------------------------------------------------------ 수신 처리
    def _process_queue(self):
        try:
            while True:
                kind, payload = self.q.get_nowait()
                if kind == "data":
                    self._on_data(payload)
                elif kind == "image":
                    self._on_image(*payload)
                elif kind == "cam_error":
                    self.capturing = False
                    self.last_auto_capture = time.time()
                    self.cam_var.set(f"촬영 실패: {payload}")
                elif kind == "error":
                    self.msg_var.set(f"통신 오류: {payload}")
                elif kind == "log":
                    self._on_log(payload)
                elif kind == "log_reset":
                    for dq in self.hist.values():
                        dq.clear()
                    self.track.clear()
                elif kind == "info":
                    self.msg_var.set(payload)
        except queue.Empty:
            pass
        self.after(50, self._process_queue)

    def _on_data(self, d):
        self.last_rx = time.time()
        v = self.vals
        if d.get("name") and getattr(self, "_shown_name", None) != d["name"]:
            self._shown_name = d["name"]   # 여러 대 중 어느 캔위성인지 창 제목에 표시
            self.title(f"CanSat 지상국 — {d['name']}")
        self.alt_big.set(f"{fmt(d.get('alt'), 1)} m")
        v["state"].set(d.get("state", "--"))
        v["pkt"].set(str(d.get("pkt")))
        v["vs"].set(fmt(d.get("vs"), 2, " m/s"))
        v["max_alt"].set(fmt(d.get("max_alt"), 1, " m"))
        v["alt_abs"].set(fmt(d.get("alt_abs"), 1, " m"))
        v["temp"].set(fmt(d.get("temp"), 1, " °C"))
        v["hum"].set(fmt(d.get("hum"), 0, " %"))
        v["press"].set(fmt(d.get("press"), 2, " hPa"))
        v["btemp"].set(fmt(d.get("btemp"), 1, " °C"))
        v["rp"].set(f"{fmt(d.get('roll'), 0)}° / {fmt(d.get('pitch'), 0)}°")
        v["acc"].set(fmt(d.get("acc"), 2, " g"))
        v["axyz"].set(" ".join(fmt(d.get(k), 2) for k in ("ax", "ay", "az")))
        v["gxyz"].set(" ".join(fmt(d.get(k), 0) for k in ("gx", "gy", "gz")))
        if d.get("fix"):
            v["fix"].set("FIX (수신 중)")
        elif d.get("gps_chars", 0) > 0:
            v["fix"].set("위성 찾는 중")
        else:
            v["fix"].set("GPS 데이터 없음")
        v["lat"].set(fmt(d.get("lat"), 6))
        v["lon"].set(fmt(d.get("lon"), 6))
        v["galt"].set(fmt(d.get("galt"), 1, " m"))
        v["gspd"].set(fmt(d.get("gspd"), 1, " km/h"))
        v["sats"].set(f"{d.get('sats', 0)} / {fmt(d.get('hdop'), 1)}")
        v["utc"].set(d.get("utc", "--"))
        bad = [n for n, k in (("AHT", "aht_ok"), ("BMP", "bmp_ok"), ("MPU", "mpu_ok"), ("CAM", "cam_ok"))
               if not d.get(k)]
        v["sensors"].set("모두 정상" if not bad else "이상: " + ",".join(bad))
        v["rssi"].set("AP 모드" if not d.get("rssi") else f"{d['rssi']} dBm")
        if not self.res_synced and d.get("cam_res") in RES_NAMES:
            self.res_synced = True          # 보드의 실제 해상도로 맞춤
            self.res_var.set(d["cam_res"])
            self._apply_limits()

        if self.csv_writer:
            row = dict(d)
            row["pc_time"] = datetime.now().isoformat(timespec="milliseconds")
            self.csv_writer.writerow(row)
            self.csv_file.flush()


    def _on_log(self, recs):
        """캔위성 기록(1초 간격)으로 그래프·GPS 궤적·cansat_log.csv 를 만듦."""
        h = self.hist
        for r in recs:
            for k in ("t", "alt", "temp", "hum", "acc", "roll", "pitch", "late"):
                h[k].append(r[k])
            if r["fix"] and r["lat"] is not None:
                self.track.append((r["lon"], r["lat"], r["late"]))
            if r["late"]:
                self.filled += 1
            if self.log_csv:
                self.log_writer.writerow(r)
        if self.log_csv:
            self.log_csv.flush()
        self.vals["filled"].set(f"{len(h['t'])}개 / 채운 기록 {self.filled}개")

    def _on_image(self, data, seconds):
        self.capturing = False
        self.last_auto_capture = time.time()
        if self.auto_var.get() == "연속":
            self.after(150, self._capture)   # 받자마자 다음 촬영 (사이에 텔레메트리 수신)
        name = datetime.now().strftime("img_%H%M%S_%f")[:-3] + ".jpg"
        if self.session_dir:
            path = os.path.join(self.session_dir, "images", name)
            with open(path, "wb") as f:
                f.write(data)
        self.cam_var.set(f"{len(data) / 1024:.1f} KB · {seconds:.1f}초 · 저장: {name}")
        if Image is None:
            self.img_label.config(text="pillow 미설치 — 사진은 파일로 저장됨")
            return
        try:
            img = Image.open(io.BytesIO(data))
            img.load()
            self.last_img = img
            self._fit_image()
            self._update_viewer()
        except Exception as e:  # 손상된 JPEG
            self.cam_var.set(f"사진 디코딩 실패: {e}")

    # ------------------------------------------------------------ 사진 표시
    @staticmethod
    def _scaled(img, box_w, box_h):
        """비율을 유지하면서 box 안에 꽉 차게 확대/축소."""
        box_w, box_h = box_w - 4, box_h - 4   # 테두리 여유 (창이 계속 커지는 것 방지)
        if box_w < 20 or box_h < 20:
            return None
        scale = min(box_w / img.width, box_h / img.height)
        size = (max(1, int(img.width * scale)), max(1, int(img.height * scale)))
        return ImageTk.PhotoImage(img.resize(size, Image.LANCZOS))

    def _schedule_fit(self):
        # 창 크기를 바꾸는 동안 매번 다시 그리지 않도록 잠깐 모아서 처리
        if self._fit_job:
            self.after_cancel(self._fit_job)
        self._fit_job = self.after(80, self._fit_image)

    def _fit_image(self):
        self._fit_job = None
        if self.last_img is None:
            return
        photo = self._scaled(self.last_img, self.img_frame.winfo_width(), self.img_frame.winfo_height())
        if photo:
            self.photo_ref = photo
            self.img_label.config(image=photo, text="")

    def _open_viewer(self):
        """사진을 별도 창으로 크게 보기 (창 크기에 맞춰 확대, 새 사진이 오면 자동 갱신)."""
        if self.viewer is not None and self.viewer.winfo_exists():
            self.viewer.lift()
            return
        v = tk.Toplevel(self)
        v.title("CanSat 카메라")
        v.configure(bg="black")
        v.geometry("960x720")
        lbl = tk.Label(v, bg="black", fg="white", text="사진 없음")
        lbl.pack(fill="both", expand=True)
        v.bind("<Configure>", lambda e: self._update_viewer())
        v.bind("<Escape>", lambda e: v.destroy())
        v.bind("<F11>", lambda e: v.attributes("-fullscreen", not v.attributes("-fullscreen")))
        self.viewer, self.viewer_label = v, lbl
        self.after(100, self._update_viewer)

    def _update_viewer(self):
        if self.viewer is None or not self.viewer.winfo_exists() or self.last_img is None:
            return
        photo = self._scaled(self.last_img, self.viewer.winfo_width(), self.viewer.winfo_height())
        if photo:
            self.viewer_photo = photo
            self.viewer_label.config(image=photo, text="")

    # --------------------------------------------------------- 주기 작업
    def _tick(self):
        alive = self.link.running and time.time() - self.last_rx < 3
        if not self.link.running:
            self.status_var.set("연결 안 됨")
            self.status_lbl.config(fg="#c00")
        elif alive:
            self.status_var.set("● 수신 중")
            self.status_lbl.config(fg="#080")
        else:
            self.status_var.set("● 신호 없음")
            self.status_lbl.config(fg="#c60")

        auto = self.auto_var.get()
        if alive and auto != "끔" and not self.capturing:
            sec = 0 if auto == "연속" else int(auto.rstrip("초"))
            if time.time() - self.last_auto_capture >= sec:
                self._capture()

        if Figure is not None and self.hist["t"]:
            self._redraw()
        self.after(1000, self._tick)

    def _redraw(self):
        t = list(self.hist["t"])
        late = list(self.hist["late"])

        def series(k):
            return [float("nan") if x is None else x for x in self.hist[k]]

        def late_dots(ax, ys):
            """신호가 끊긴 동안 저장됐다가 나중에 받은 기록 = 보라색 점"""
            pts = [(x, y) for x, y, lt in zip(t, ys, late) if lt and y == y]
            if pts:
                ax.plot(*zip(*pts), ".", color="tab:purple", markersize=3, label="stored & forwarded")

        a = self.ax_alt
        a.clear()
        a.plot(t, series("alt"), color="tab:blue")
        late_dots(a, series("alt"))
        a.set_title("Altitude (m)")
        a.set_xlabel("CanSat time (s)  ·  purple = stored while out of range")
        a.grid(alpha=0.3)

        a = self.ax_env
        a.clear()
        a.plot(t, series("temp"), color="tab:orange", label="Temp °C")
        late_dots(a, series("temp"))
        a.set_title("Temperature °C (orange) / Humidity % (green)")
        a.grid(alpha=0.3)
        a2 = a.twinx() if not hasattr(self, "_ax_env2") else self._ax_env2
        a2.clear()
        a2.plot(t, series("hum"), color="tab:green", label="Humidity %")
        self._ax_env2 = a2

        a = self.ax_imu
        a.clear()
        a.plot(t, series("roll"), label="roll")
        a.plot(t, series("pitch"), label="pitch")
        a.plot(t, [x * 10 if x == x else x for x in series("acc")], label="|a|×10 g", alpha=0.7)
        a.set_title("Attitude (deg) / Accel")
        a.legend(loc="upper left", fontsize=7)
        a.grid(alpha=0.3)

        a = self.ax_map
        a.clear()
        a.set_title("GPS track from base (blue square)")
        if self.track:
            lon, lat, lt = zip(*self.track)
            # 위도·경도 → 출발점(기지)에서 동쪽/북쪽으로 몇 m 인지
            k = math.cos(math.radians(lat[0]))
            xs = [(x - lon[0]) * 111320 * k for x in lon]
            ys = [(y - lat[0]) * 110540 for y in lat]
            a.plot(xs, ys, "-", color="tab:green", alpha=0.6)
            lx = [x for x, l in zip(xs, lt) if l]
            ly = [y for y, l in zip(ys, lt) if l]
            if lx:
                a.plot(lx, ly, ".", color="tab:purple", markersize=4)
            a.plot(xs[0], ys[0], "s", color="tab:blue")       # 출발 (기지)
            a.plot(xs[-1], ys[-1], "o", color="tab:red")      # 지금
            a.set_xlabel("east (m)")
            a.set_ylabel("north (m)")
            a.set_aspect("equal", adjustable="datalim")
        else:
            a.text(0.5, 0.5, "waiting for GPS fix", ha="center", va="center", transform=a.transAxes)
        a.grid(alpha=0.3)
        self.canvas.draw_idle()

    def _on_close(self):
        self.link.stop()
        self._close_log()
        self.destroy()


def setup_korean_font():
    if Figure is None:
        return
    from matplotlib import font_manager, rcParams

    for name in ("Malgun Gothic", "AppleGothic", "NanumGothic", "Noto Sans CJK KR", "Noto Sans KR"):
        if any(f.name == name for f in font_manager.fontManager.ttflist):
            rcParams["font.family"] = name
            break
    rcParams["axes.unicode_minus"] = False


if __name__ == "__main__":
    setup_korean_font()
    GroundStation().mainloop()
