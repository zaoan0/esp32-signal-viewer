import os
import sys
import json
import threading
from collections import deque
from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QWidget,
    QVBoxLayout, QHBoxLayout,
    QLabel, QPushButton, QComboBox, QFileDialog
)
from PyQt5.QtCore import QTimer, Qt
import pyqtgraph as pg
import serial
import websocket
import csv
import time

# ================= 自定义 ViewBox 支持 Ctrl/Alt 缩放 =================
class CustomViewBox(pg.ViewBox):
    def __init__(self, viewer):
        super().__init__()
        self.viewer = viewer

    def wheelEvent(self, ev):
        delta = ev.delta() / 120  # 每滚动一格 delta 为 120
        mods = QApplication.keyboardModifiers()
        if mods == Qt.ControlModifier:
            self.scaleBy((1.1 ** -delta, 1))  # X轴缩放
        elif mods == Qt.AltModifier:
            self.scaleBy((1, 1.1 ** -delta))  # Y轴缩放
        else:
            self.scaleBy((1.1 ** -delta, 1.1 ** -delta))  # 默认缩放
        ev.accept()

    def mouseDragEvent(self, ev, axis=None):
        if ev.button() == Qt.LeftButton:
            self.viewer.auto_follow = False  # 拖动取消自动跟随
        super().mouseDragEvent(ev, axis)

# ================= 主程序 =================
class ECGApp(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("ESP32 ECG 上位机")
        self.resize(1200, 650)

        # ===== 参数 =====
        self.view_window = 500   # 显示窗口点数
        self.refresh_ms = 25
        self.max_points = 50000  # 环形缓冲区长度
        self.sample_index = 0
        self.auto_follow = True  # 默认启动自动跟随

        # ===== 数据 =====
        self.x_data = deque(maxlen=self.max_points)
        self.y_data = deque(maxlen=self.max_points)

        self.ws = None
        self.ser = None

        self.start_time = time.time()

        self.init_ui()
        self.init_plot()
        self.init_timer()

    # ---------------- UI ----------------
    def init_ui(self):
        central = QWidget()
        self.setCentralWidget(central)
        layout = QVBoxLayout(central)

        # 控制栏
        top = QHBoxLayout()
        layout.addLayout(top)

        self.modeBox = QComboBox()
        self.modeBox.addItems(["WiFi", "Serial"])
        top.addWidget(QLabel("通信方式:"))
        top.addWidget(self.modeBox)

        self.connectBtn = QPushButton("连接")
        self.connectBtn.clicked.connect(self.connect)
        top.addWidget(self.connectBtn)

        self.followBtn = QPushButton("回到最新")
        self.followBtn.clicked.connect(self.back_to_latest)
        top.addWidget(self.followBtn)

        self.saveBtn = QPushButton("保存 CSV")
        self.saveBtn.clicked.connect(self.save_csv)
        top.addWidget(self.saveBtn)

        self.loadBtn = QPushButton("导入 CSV")
        self.loadBtn.clicked.connect(self.load_csv)
        top.addWidget(self.loadBtn)

        self.status = QLabel("⚫ 未连接")
        top.addWidget(self.status)
        top.addStretch()

        # 波形区
        self.viewbox = CustomViewBox(self)
        self.plot = pg.PlotWidget(viewBox=self.viewbox)
        self.plot.showGrid(x=True, y=True)
        self.plot.setLabel("bottom", "Sample Index")
        self.plot.setLabel("left", "ECG")
        layout.addWidget(self.plot)

    def init_plot(self):
        self.curve = self.plot.plot(pen=pg.mkPen('g', width=2))
        self.plot.setMouseEnabled(x=True, y=True)

    # ---------- 自动跟随控制 ----------
    def back_to_latest(self):
        self.auto_follow = True  # 点击按钮重新回到最新波形

    # ---------- UI 刷新 ----------
    def init_timer(self):
        self.timer = QTimer()
        self.timer.timeout.connect(self.update_plot)
        self.timer.start(self.refresh_ms)

    def update_plot(self):
        if len(self.x_data) < 2:
            return
        self.curve.setData(self.x_data, self.y_data)
        if self.auto_follow:
            x_end = self.x_data[-1]
            self.plot.setXRange(x_end - self.view_window, x_end, padding=0)

    # ---------- 连接 ----------
    def connect(self):
        if self.modeBox.currentText() == "WiFi":
            self.connect_wifi()
        else:
            self.connect_serial()

    # ---------- WiFi ----------
    def connect_wifi(self):
        self.status.setText("🟡 WiFi 连接中...")

        def ws_run():
            self.ws = websocket.WebSocketApp(
                os.environ.get("SIGNAL_WS_URL", "ws://localhost:81"),
                on_open=lambda ws: self.status.setText("🟢 WiFi 已连接"),
                on_message=self.on_data,
                on_error=lambda ws, e: self.status.setText("❌ WiFi 错误"),
                on_close=lambda ws: self.status.setText("⚫ WiFi 断开")
            )
            self.ws.run_forever()

        threading.Thread(target=ws_run, daemon=True).start()

    # ---------- 串口 ----------
    def connect_serial(self):
        try:
            self.ser = serial.Serial(os.environ.get("SIGNAL_SERIAL_PORT", "COM3"), 115200, timeout=1)
            self.status.setText("🟢 串口已连接")
            threading.Thread(target=self.serial_run, daemon=True).start()
        except:
            self.status.setText("❌ 串口失败")

    def serial_run(self):
        while True:
            try:
                line = self.ser.readline().decode().strip()
                self.on_data(None, line)
            except:
                pass

    # ---------- 数据入口 ----------
    def on_data(self, ws, message):
        try:
            if isinstance(message, bytes):
                message = message.decode()
            ecg = json.loads(message)["ecg"]
            self.x_data.append(self.sample_index)
            self.y_data.append(ecg)
            self.sample_index += 1
        except:
            pass

    # ---------- CSV ----------------
    def save_csv(self):
        path, _ = QFileDialog.getSaveFileName(self, "保存 ECG 数据", "", "CSV Files (*.csv)")
        if not path:
            return
        with open(path, "w", newline="") as f:
            writer = csv.writer(f)
            writer.writerow(["index", "ecg"])
            for x, y in zip(self.x_data, self.y_data):
                writer.writerow([x, y])

    def load_csv(self):
        path, _ = QFileDialog.getOpenFileName(self, "导入 ECG 数据", "", "CSV Files (*.csv)")
        if not path:
            return
        self.x_data.clear()
        self.y_data.clear()
        with open(path, "r") as f:
            reader = csv.DictReader(f)
            for row in reader:
                self.x_data.append(int(row["index"]))
                self.y_data.append(float(row["ecg"]))
        self.curve.setData(self.x_data, self.y_data)
        self.auto_follow = False  # 导入时默认不自动跟随

# ================= 入口 =================
if __name__ == "__main__":
    app = QApplication(sys.argv)
    win = ECGApp()
    win.show()
    sys.exit(app.exec_())
