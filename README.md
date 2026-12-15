# ESP32 信号采集与桌面波形查看器

固件发送 t 和 ecg 字段。PyQt5 上位机支持串口与 WebSocket 接入、曲线查看和 CSV 导入导出。固件还包含 BLE 实验。

## 桌面端

安装 Python 3 和 desktop/requirements.txt 中的依赖，执行 python desktop/ecg_pc.py。串口默认 COM3、115200 波特，可通过环境变量 SIGNAL_SERIAL_PORT 调整。无线演示时把 SIGNAL_WS_URL 设为设备的 WebSocket 地址，端口 81。CSV 回放使用 index 和 ecg 两列。

## 固件

在 Arduino IDE 中安装 ESP32 支持包和提供 WebSocketsServer.h 的 WebSockets 库。打开 firmware/SignalStream/SignalStream.ino。将同目录的 wifi_config.example.h 复制为 wifi_config.h，配置仅在设备端使用的测试网络。该文件已被 Git 忽略。核对引脚和板型后编译。

建议仅在隔离的测试网络使用模拟信号。仓库不提供真实采集数据，也不用于医疗判断。
