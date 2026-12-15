#include <WiFi.h>
#include <WebServer.h>      // HTTP 服务器
#include <WebSocketsServer.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

/*********** 通信方式开关 ***********/
#define USE_SERIAL  1
#define USE_BLE     1
#define USE_WIFI    1
/**********************************/

/*********** WiFi ***********/
#include "wifi_config.h"
const char* ssid = WIFI_SSID;
const char* password = WIFI_PASSWORD;

WebServer server(80);           // HTTP 服务器 (端口 80)
WebSocketsServer webSocket(81); // WebSocket 服务器 (端口 81)
/**********************************/

/*********** ADC ***********/
const int ADC_PIN = 34;
const int SAMPLE_INTERVAL_MS = 10;
unsigned long lastSampleTime = 0;
/**********************************/

/*********** BLE ***********/
#if USE_BLE
BLECharacteristic* pCharacteristic = nullptr;
bool deviceConnected = false;

#define SERVICE_UUID        "12345678-1234-1234-1234-1234567890ab"
#define CHARACTERISTIC_UUID "abcdefab-1234-5678-1234-abcdefabcdef"

class MyServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) { 
    deviceConnected = true;
#if USE_SERIAL
    Serial.println("BLE客户端已连接");
#endif
  }
  
  void onDisconnect(BLEServer* pServer) { 
    deviceConnected = false;
#if USE_SERIAL
    Serial.println("BLE客户端已断开");
#endif
    BLEDevice::getAdvertising()->start();
  }
};

MyServerCallbacks serverCallbacks;
#endif
/**********************************/

/*********** HTML 网页 ***********/
const char HTML_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>ESP32 ECG 实时监测</title>
  <style>
    * { margin: 0; padding: 0; box-sizing: border-box; }
    body {
      font-family: 'Segoe UI', Arial, sans-serif;
      background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
      min-height: 100vh;
      padding: 20px;
    }
    .container {
      max-width: 1200px;
      margin: 0 auto;
      background: white;
      border-radius: 20px;
      padding: 30px;
      box-shadow: 0 20px 60px rgba(0,0,0,0.3);
    }
    h1 {
      color: #333;
      text-align: center;
      margin-bottom: 30px;
      font-size: 2em;
    }
    .status {
      padding: 15px;
      border-radius: 10px;
      text-align: center;
      font-weight: 600;
      margin-bottom: 20px;
      font-size: 1.1em;
    }
    .status.connected {
      background: #4caf50;
      color: white;
    }
    .status.disconnected {
      background: #f44336;
      color: white;
    }
    .stats {
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
      gap: 20px;
      margin-bottom: 30px;
    }
    .stat-card {
      background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
      color: white;
      padding: 25px;
      border-radius: 15px;
      text-align: center;
    }
    .stat-value {
      font-size: 2.5em;
      font-weight: bold;
      margin: 10px 0;
    }
    .stat-label {
      font-size: 0.9em;
      opacity: 0.9;
    }
    #chart {
      width: 100%;
      height: 400px;
      background: #f5f5f5;
      border-radius: 10px;
      position: relative;
      overflow: hidden;
    }
    canvas {
      display: block;
      width: 100%;
      height: 100%;
    }
  </style>
</head>
<body>
  <div class="container">
    <h1>📊 ESP32 ECG 实时监测系统</h1>
    
    <div id="status" class="status disconnected">⚫ 正在连接...</div>
    
    <div class="stats">
      <div class="stat-card">
        <div class="stat-label">当前 ECG 值</div>
        <div class="stat-value" id="ecgValue">--</div>
      </div>
      <div class="stat-card">
        <div class="stat-label">数据包计数</div>
        <div class="stat-value" id="msgCount">0</div>
      </div>
      <div class="stat-card">
        <div class="stat-label">运行时间</div>
        <div class="stat-value" id="uptime">0s</div>
      </div>
    </div>
    
    <div id="chart">
      <canvas id="ecgCanvas"></canvas>
    </div>
  </div>

  <script>
    // WebSocket 连接
    const ws = new WebSocket('ws://' + location.hostname + ':81');
    const statusDiv = document.getElementById('status');
    let msgCount = 0;
    let startTime = null;
    
    // 图表配置
    const canvas = document.getElementById('ecgCanvas');
    const ctx = canvas.getContext('2d');
    const dataPoints = [];
    const maxPoints = 500;
    
    function resizeCanvas() {
      canvas.width = canvas.offsetWidth;
      canvas.height = canvas.offsetHeight;
    }
    resizeCanvas();
    window.addEventListener('resize', resizeCanvas);
    
    // WebSocket 事件
    ws.onopen = function() {
      statusDiv.textContent = '🟢 已连接';
      statusDiv.className = 'status connected';
      startTime = Date.now();
      
      setInterval(() => {
        if (startTime) {
          const seconds = Math.floor((Date.now() - startTime) / 1000);
          document.getElementById('uptime').textContent = seconds + 's';
        }
      }, 1000);
    };
    
    ws.onmessage = function(event) {
      try {
        const data = JSON.parse(event.data);
        if (data.ecg !== undefined) {
          msgCount++;
          document.getElementById('msgCount').textContent = msgCount;
          document.getElementById('ecgValue').textContent = data.ecg;
          
          // 添加到图表
          dataPoints.push(data.ecg);
          if (dataPoints.length > maxPoints) {
            dataPoints.shift();
          }
          drawChart();
        }
      } catch(e) {
        console.error('解析数据失败:', e);
      }
    };
    
    ws.onerror = function() {
      statusDiv.textContent = '🔴 连接错误';
      statusDiv.className = 'status disconnected';
    };
    
    ws.onclose = function() {
      statusDiv.textContent = '⚫ 连接断开';
      statusDiv.className = 'status disconnected';
    };
    
    // 绘制实时图表
    function drawChart() {
      ctx.clearRect(0, 0, canvas.width, canvas.height);
      
      if (dataPoints.length < 2) return;
      
      const width = canvas.width;
      const height = canvas.height;
      const stepX = width / maxPoints;
      
      // 找到最大最小值用于缩放
      const max = Math.max(...dataPoints);
      const min = Math.min(...dataPoints);
      const range = max - min || 1;
      
      // 绘制网格
      ctx.strokeStyle = '#ddd';
      ctx.lineWidth = 1;
      for (let i = 0; i < 5; i++) {
        const y = (height / 4) * i;
        ctx.beginPath();
        ctx.moveTo(0, y);
        ctx.lineTo(width, y);
        ctx.stroke();
      }
      
      // 绘制波形
      ctx.strokeStyle = '#667eea';
      ctx.lineWidth = 2;
      ctx.beginPath();
      
      dataPoints.forEach((value, index) => {
        const x = index * stepX;
        const y = height - ((value - min) / range) * height * 0.9 - height * 0.05;
        
        if (index === 0) {
          ctx.moveTo(x, y);
        } else {
          ctx.lineTo(x, y);
        }
      });
      
      ctx.stroke();
    }
  </script>
</body>
</html>
)rawliteral";

/*********** 数据封装 ***********/
void makePacket(char* buffer, size_t bufSize, int ecg) {
  snprintf(buffer, bufSize, "{\"t\":%lu,\"ecg\":%d}", millis(), ecg);
}

/*********** 统一发送 ***********/
void sendData(const char* data) {
#if USE_SERIAL
  // 降低串口输出频率,避免断开
  static unsigned long lastPrint = 0;
  if (millis() - lastPrint > 1000) {
    lastPrint = millis();
    Serial.println(data);
  }
#endif

#if USE_BLE
  if (deviceConnected && pCharacteristic) {
    pCharacteristic->setValue((uint8_t*)data, strlen(data));
    pCharacteristic->notify();
  }
#endif

#if USE_WIFI
  webSocket.broadcastTXT(data);
#endif
}

/*********** HTTP 请求处理 ***********/
void handleRoot() {
  server.send_P(200, "text/html", HTML_PAGE);
}

void handleNotFound() {
  server.send(404, "text/plain", "404: Not Found");
}

/*********** WiFi 初始化 ***********/
void initWiFi() {
#if USE_WIFI
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    attempts++;
#if USE_SERIAL
    Serial.print(".");
#endif
  }

  if (WiFi.status() == WL_CONNECTED) {
#if USE_SERIAL
    Serial.print("\n✓ WiFi已连接, IP: ");
    Serial.println(WiFi.localIP());
    Serial.print("✓ 网页访问: http://");
    Serial.println(WiFi.localIP());
#endif
    
    // 启动 HTTP 服务器
    server.on("/", handleRoot);
    server.onNotFound(handleNotFound);
    server.begin();
    
    // 启动 WebSocket 服务器
    webSocket.begin();
    
  } else {
#if USE_SERIAL
    Serial.println("\n✗ WiFi连接失败");
#endif
  }
#endif
}

/*********** BLE 初始化 ***********/
void initBLE() {
#if USE_BLE
  BLEDevice::init("ESP32-Signal");
  BLEServer* pServer = BLEDevice::createServer();
  pServer->setCallbacks(&serverCallbacks);

  BLEService* pService = pServer->createService(SERVICE_UUID);
  pCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID,
    BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY
  );
  
  pCharacteristic->addDescriptor(new BLE2902());
  pService->start();

  BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06);
  pAdvertising->start();

#if USE_SERIAL
  Serial.println("✓ BLE已启动");
#endif
#endif
}

void setup() {
#if USE_SERIAL
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== ESP32 ECG 系统启动 ===");
#endif

  analogReadResolution(12);
  analogSetPinAttenuation(ADC_PIN, ADC_11db);

  initWiFi();
  initBLE();

#if USE_SERIAL
  Serial.println("=== 系统就绪 ===\n");
#endif
}

void loop() {
#if USE_WIFI
  server.handleClient();  // 处理 HTTP 请求
  webSocket.loop();       // 处理 WebSocket
#endif

  unsigned long currentTime = millis();
  if (currentTime - lastSampleTime >= SAMPLE_INTERVAL_MS) {
    lastSampleTime = currentTime;
    
    char packet[64];
    int ecg = analogRead(ADC_PIN);
    makePacket(packet, sizeof(packet), ecg);
    sendData(packet);
  }
  
  delay(1);
}