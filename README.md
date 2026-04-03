# OneNET IoT Balancer

基于 ESP32-S3 + STM32 的平衡小车云端控制系统，通过 OneNET 平台实现 Web 端远程遥控、实时数据监控与 PID 参数在线调节。



## 概述

本项目为平衡小车（STM32 主控）加 ESP32-S3 作为通信网关，通过 OneNET 云平台连接 Web 端控制面板。用户无需安装 App，打开浏览器即可：

- 使用虚拟摇杆控制小车移动（前进/后退/左转/右转/停止）
- 实时查看车身角度、轮速、电压等数据及历史曲线
- 动态调整平衡、速度、转向等 PID 参数
- 支持高低速模式切换

## 系统架构

```
┌─────────┐      ┌──────────┐      ┌─────────┐      ┌────────┐
│  Web    │ HTTP │ OneNET   │ MQTT │ ESP32   │ UART │ STM32  │
│  (HTML/ │<---->│  云平台   │<---->│  -S3    │<---->│ 平衡车  │
│   JS)   │      │          │      │ (网关)  │      │ (主控) │
└─────────┘      └──────────┘      └─────────┘      └────────┘
     ↑                  ↑                ↑
     │                  │                └─ WiFi/4G
     └─ 任意浏览器       └─ 设备影子/服务调用
```

- **STM32**：运行原始平衡车控制程序（PID、姿态解算、电机驱动），通过串口 3 接收遥控指令。
- **ESP32-S3**：连接 WiFi 和 OneNET MQTT 服务器，解析云端下发的服务调用（Move、SetPID），转换为 STM32 能识别的指令；同时接收 STM32 定期上报的数据（角度、速度、电压），转发至云端属性上报。
- **OneNET**：设备接入、属性存储、服务调用转发、HTTP API。
- **Web 端**：基于 Chart.js + Lucide 图标 + 虚拟摇杆，调用 OneNET HTTP API 发送控制指令和获取最新数据。

## 功能特性

### 控制面板
- 虚拟摇杆（拖拽控制方向，松手自动停止）
- 双速模式切换（ECO 低速 / SPORT 高速）
- 实时角度预览迷你曲线

### 数据监控
- 三个独立图表：角度、轮速、电池电压
- 数据自动刷新（2 秒间隔），保留最近 30 个点
- 顶部卡片显示最新数值

### PID 调参
- 支持在线修改平衡环 Kp/Kd、速度环 Kp/Ki、转向环 Kp/Kd
- 参数通过服务调用下发至 ESP32，再转发给 STM32

### 安全特性
- 异常倾角 / 低电压自动关闭电机
- 小车被拿起时电机停止，放下后自动恢复

## 硬件清单

| 组件 | 型号/规格 | 数量 | 备注 |
|------|-----------|------|------|
| 平衡小车 | WHEELTEC MiniBalance (STM32F103) | 1 | 原厂程序 |
| 物联网网关 | ESP32-S3 (DevKitC-1) | 1 | 也可用 ESP32-WROOM |
| 电池 | 2S~3S 锂电池 | 1 | 给 STM32 和 ESP32 供电 |
| 杜邦线 | 若干 | - | 连接串口 |

## 硬件接线

### ESP32-S3 ↔ STM32 (USART3)

| ESP32-S3 引脚 | STM32 引脚 | 功能 |
|---------------|------------|------|
| GPIO17 (TX)   | PB10 (USART3_RX) | ESP32 发送指令到 STM32 |
| GPIO18 (RX)   | PB11 (USART3_TX) | ESP32 接收 STM32 数据 |
| GND           | GND               | 共地 |



### 供电
- ESP32-S3 可通过 USB-C 或 5V 输入供电，若使用电池需用降压模块（建议与 STM32 共用电池并通过稳压输出 5V 给 ESP32）。

## 软件配置

### 1. OneNET 平台准备

1. 注册/登录 [OneNET 物联网开放平台](https://open.iot.10086.cn/)。
2. 创建产品（协议选择 **MQTT**，数据格式 **JSON**）。
3. 在产品下添加设备：
   - 设备名称：`car_001`
4. 生成设备 Token（**安全方式**）：
   - 使用 OneNET 官方 token 生成工具，填入 `product_id`、`device_name`、过期时间等。
   - 将生成的 token 字符串复制备用。
5. 记录以下信息：
   - `PRODUCT_ID`（例如 `46o83jEyp2`）
   - `DEVICE_NAME`（`car_001`）
   - `ACCESS_KEY`（主账号或子账号的 AccessKey，用于 HTTP API 鉴权）
   - `USER_ID`（用户 ID，可在账号信息查看）

### 2. 修改 ESP32 代码 (`main.cpp`)

打开 `main.cpp`，修改以下宏定义：

```cpp
// OneNET 产品信息
#define ONENET_PRODUCT_ID       "你的产品ID"
#define ONENET_DEVICE_NAME      "car_001"
#define ONENET_TOKEN            "你生成的token字符串"

// Wi-Fi 信息
#define WIFI_SSID               "你的WiFi名称"
#define WIFI_PASSWORD           "你的WiFi密码"
```

**token 生成示例**（使用 Python 或 OneNET 工具）：

```python
# 参考文档：https://open.iot.10086.cn/doc/mqtt/book/device-auth/token.html
```

> 注意：代码中的 token 是示例，请务必替换为自己的。

### 3. 修改 Web 端 (`car.html`)

在 `car.html` 的 JavaScript 区域，修改以下常量：

```javascript
const ACCESS_KEY = "你的AccessKey";   // 账号的AccessKey
const USER_ID    = "你的UserID";      // 用户ID
const PRODUCT_ID = "你的产品ID";
const DEVICE_NAME = "car_001";
```

### 4. STM32 程序说明

STM32 端包含以下通信协议：

- 接收指令：单字节指令（如 `0x41` 前进，`0x45` 后退，`0x5A` 停止，`0x58`/`0x59` 高低速）。
- PID 参数设置：特殊帧格式 `{ID 0x30~0x35 + "00" + 数值 + }`，例如设置 Balance_Kp=150 发送 `{0x30 00 150}`。
- 数据上报：每 5ms 控制周期内，通过 `printf("{A%d:%d:%d:%d}$", ...)` 格式发送角度、速度、电压等信息（在 `APP_Show` 函数中）。**注意**：原程序通过 USART3 发送，ESP32 需解析该格式。

如果 STM32 代码未包含上述上报逻辑，请确保 `APP_Show()` 函数在 `Flag_Show==0` 时被调用（默认就是）。

## 编译与烧录

### ESP32-S3 (Arduino IDE)

1. 安装 [ESP32 开发板支持包](https://github.com/espressif/arduino-esp32)（版本 ≥2.0）。
2. 安装所需库：
   - PubSubClient (by Nick O'Leary)
   - ArduinoJson (≥6.x)
3. 选择开发板：`ESP32S3 Dev Module`。
4. 编译并上传 `main.cpp`。

### STM32 (Keil MDK)


1. 确保 `usart3.c` 中包含数据上报逻辑（`APP_Show` 通过 `printf` 发送 `{A...}$`）。
2. 编译并下载到 STM32。

## 使用指南

### 启动流程

1. 给 STM32 和 ESP32 上电。
2. ESP32 串口打印连接 WiFi 和 OneNET MQTT 成功信息。
3. 打开浏览器访问 `car.html` 文件（可直接本地打开，也可放在 Web 服务器上）。
4. 等待几秒后，顶部卡片应显示实时数据。

### 控制小车

- **摇杆**：鼠标/手指在圆盘内拖拽，松开即停。
- **模式**：点击 ECO / SPORT 切换最高速度。
- **停止**：摇杆回到中心或直接点击其他区域。

### 查看数据

- 切换到 **数据** 标签页，观察角度、速度、电压波形。
- 波形保留最近 30 个点，自动滚动。

### 调节 PID 参数

- 切换到 **调参** 标签页，修改任意参数后点击 **同步参数至 STM32**。
- 系统会调用 `SetPID` 服务，ESP32 将参数通过串口发送给 STM32（需要 STM32 支持参数接收，原程序已支持）。

### 注意事项

- 小车首次上电需要保持直立平衡，否则会因倾角过大而电机锁定。
- 如果 Web 端无法获取数据，请检查：
  - OneNET 产品/设备 ID 是否正确
  - AccessKey 和 UserID 是否有效
  - ESP32 是否成功上报属性（查看串口日志）
- 控制延迟通常在 200ms 以内，取决于网络状况。

## 文件说明

| 文件 | 描述 |
|------|------|
| `main.cpp` | ESP32 网关程序（WiFi、MQTT、串口解析、指令转发） |
| `car.html` | 单文件 Web 控制面板（HTML/CSS/JS + Chart.js + 摇杆） |
| `main.c` | STM32 主程序入口（部分配置） |
| `control.c` | 平衡控制核心算法（PID、姿态、电机控制） |
| `usart.c` | STM32 串口初始化及 printf 重定向 |
| `usart3.c` | STM32 串口 3 接收回调（解析蓝牙/ESP32 指令） |
| `show.c` | OLED 显示和 APP 数据上报格式（`{A...}$`） |
| `tim.c` | 定时器配置（PWM 输出、编码器接口） |
| 其他头文件 | 定义宏、外部变量、函数声明 |

## 常见问题

### 1. ESP32 无法连接 OneNET MQTT

- 检查 token 是否过期（et 时间戳）。
- 确认产品 ID 和设备名称正确。
- 查看串口输出的 `client.state()` 错误码（参考 PubSubClient 文档）。

### 2. 小车没有反应

- 检查 ESP32 与 STM32 的串口接线（RX-TX 交叉，共地）。
- 确认 STM32 的 USART3 波特率为 9600。
- 用逻辑分析仪或串口助手监听 STM32 的 TX 引脚，看是否有 `{A...}$` 数据输出。

### 3. Web 端数据显示 “–”

- 打开浏览器开发者工具（F12）查看网络请求是否成功（跨域问题？OneNET HTTP API 支持跨域）。
- 确认 ACCESS_KEY 和 USER_ID 正确。
- 检查 ESP32 是否成功上报属性（MQTT 日志中应看到 `[云端上报] {...}`）。

### 4. 摇杆控制失效

- 检查 Web 控制台是否有错误，确认 `sendMove` 函数中的 fetch 请求返回 200。
- 确认 ESP32 订阅了服务调用主题（`$sys/.../thing/service/+/invoke`）。
- 查看 ESP32 串口是否收到 JSON 服务调用并打印指令。

## 未来改进

- 增加远程固件 OTA 升级
- 支持多设备同时控制（车队）
- 加入摄像头图像回传（通过 OneNET 视频能力）
- 数据持久化到 InfluxDB 并展示历史趋势
