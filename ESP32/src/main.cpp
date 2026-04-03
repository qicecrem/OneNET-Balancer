#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// ==================== OneNET 凭据 ====================
#define ONENET_PRODUCT_ID       "46o83jEyp2"
#define ONENET_DEVICE_NAME      "car_001"
#define ONENET_TOKEN            "version=2018-10-31&res=products%2F46o83jEyp2%2Fdevices%2Fcar_001&et=1782090809&method=md5&sign=mR%2BTHRDyYNkQRCHq8I45dw%3D%3D"

// ==================== Wi-Fi 配置 ====================
#define WIFI_SSID               "One"
#define WIFI_PASSWORD           "12345678"

// ==================== MQTT 服务器 ====================
#define MQTT_SERVER             "mqtts.heclouds.com"
#define MQTT_PORT               1883

// ==================== 主题定义 ====================
#define TOPIC_PROP_POST         "$sys/" ONENET_PRODUCT_ID "/" ONENET_DEVICE_NAME "/thing/property/post"
#define TOPIC_PROP_SET          "$sys/" ONENET_PRODUCT_ID "/" ONENET_DEVICE_NAME "/thing/property/set"
#define TOPIC_SERVICE_INVOKE    "$sys/" ONENET_PRODUCT_ID "/" ONENET_DEVICE_NAME "/thing/service/+/invoke"

// ==================== UART 配置 ====================
#define STM32_BAUD              9600       
#define RX_PIN                  18
#define TX_PIN                  17

// ==================== 全局变量 ====================
WiFiClient espClient;
PubSubClient client(espClient);

unsigned long lastUpload = 0;
int msgId = 0;

// 数据存储
float angle_balance = 0.0; 
int   avg_speed = 0;       
int   voltage_raw = 0;     
String uartBuffer = "";

// ==================== 发送指令到 STM32 ====================

void sendBluetoothCmd(uint8_t cmd) {
    Serial1.write(cmd);
    Serial.printf("[发送到STM32] 指令: 0x%02X\n", cmd);
}

void sendPidCmd(uint8_t paramId, float value) {
    Serial1.write(0x7B);          // '{'
    Serial1.write(paramId);       // ID (0x30 - 0x35)
    Serial1.write(0x30);          // Padding
    Serial1.write(0x30);          // Padding
    String valStr = String((int)value); 
    Serial1.print(valStr);
    Serial1.write(0x7D);          // '}'
    Serial.printf("[发送到STM32] PID设置 ID:0x%02X 数值:%s\n", paramId, valStr.c_str());
}

// ==================== 解析 STM32 回传数据 ====================
void parseSTM32Data(String line) {
    int start = line.indexOf('{');
    if (start == -1) return;
    
    String content = line.substring(start + 1);
    char type = content[0];
    String data = content.substring(1);

    if (type == 'A') { 
        int vL, vR, vV, vA;
        if (sscanf(data.c_str(), "%d:%d:%d:%d", &vL, &vR, &vV, &vA) == 4) {
            avg_speed = (vL + vR) / 2;
            voltage_raw = vV;         
            angle_balance = (float)vA;
        }
    }
}

// ==================== MQTT 回调 ====================
void callback(char* topic, byte* payload, unsigned int length) {
    StaticJsonDocument<1024> doc;
    deserializeJson(doc, payload, length);
    String msg_id = doc["id"] | "0";

    if (strstr(topic, "/thing/service/")) {
        String t = String(topic);
        String serviceId = t.substring(t.indexOf("/service/") + 9, t.indexOf("/invoke"));
        
        if (serviceId == "Move") {
            String dir = doc["params"]["direction"] | "stop";
            String speedMode = doc["params"]["speed_mode"] | "low";
            uint8_t dirCmd = 0x5A;
            if (dir == "forward")    dirCmd = 0x41;
            else if (dir == "backward") dirCmd = 0x45;
            else if (dir == "left")     dirCmd = 0x46;
            else if (dir == "right")    dirCmd = 0x42;
            else                        dirCmd = 0x5A;
            
            if (speedMode == "high") sendBluetoothCmd(0x59);
            else                     sendBluetoothCmd(0x58);

            sendBluetoothCmd(dirCmd);
        } 
        else if (serviceId == "SetPID") {
            String param = doc["params"]["param"] | "";
            float value = doc["params"]["value"] | 0.0;
            uint8_t pidId = 0;
            if (param == "Balance_Kp")      pidId = 0x30;
            else if (param == "Balance_Kd") pidId = 0x31;
            else if (param == "Velocity_Kp") pidId = 0x32;
            else if (param == "Velocity_Ki") pidId = 0x33;
            else if (param == "Turn_Kp")     pidId = 0x34;
            else if (param == "Turn_Kd")     pidId = 0x35;
            if (pidId != 0) sendPidCmd(pidId, value);
        }

        String replyTopic = "$sys/" ONENET_PRODUCT_ID "/" ONENET_DEVICE_NAME "/thing/service/" + serviceId + "/reply";
        String replyJson = "{\"id\":\"" + msg_id + "\",\"code\":200,\"data\":{}}";
        client.publish(replyTopic.c_str(), replyJson.c_str());
    }
}

// ==================== 数据上报 ====================
void uploadData() {
    if (!client.connected()) return;
    StaticJsonDocument<512> doc;
    doc["id"] = String(msgId++);
    doc["version"] = "1.0";
    JsonObject params = doc.createNestedObject("params");
    params["Angle_Balance"]["value"] = angle_balance;
    params["Speed"]["value"] = avg_speed;             
    params["Voltage"]["value"] = voltage_raw;         
    char buf[512];
    serializeJson(doc, buf);
    client.publish(TOPIC_PROP_POST, buf);
    Serial.printf("[云端上报] %s\n", buf);
}

// ==================== 主逻辑 ====================

void reconnectMQTT() {
    while (!client.connected()) {
        Serial.print("正在连接 OneNET MQTT...");
        if (client.connect(ONENET_DEVICE_NAME, ONENET_PRODUCT_ID, ONENET_TOKEN)) {
            Serial.println("成功");
            client.subscribe(TOPIC_PROP_SET);
            client.subscribe(TOPIC_SERVICE_INVOKE);
        } else {
            Serial.print("失败, rc="); Serial.println(client.state());
            delay(5000);
        }
    }
}

void setup() {
    Serial.begin(115200);
    // 初始化串口1：连接STM32
    Serial1.begin(STM32_BAUD, SERIAL_8N1, RX_PIN, TX_PIN);

    Serial.println("ESP32-S3 启动...");
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
    Serial.println("\nWiFi已连接");
    
    client.setServer(MQTT_SERVER, MQTT_PORT);
    client.setCallback(callback);
    client.setBufferSize(1024);
}

void loop() {
    if (!client.connected()) reconnectMQTT();
    client.loop();

    // --- 串口接收逻辑：从 Serial1 (STM32) 读取并打印到 Serial (USB) ---
    while (Serial1.available()) {
        char c = Serial1.read();
        
        if (c == '{') {
            uartBuffer = "{"; // 发现帧头，开始记录
        } 
        else if (c == '$') { 
            // 发现帧尾，打印完整数据包到 Serial
            Serial.print("[从STM32接收]: ");
            Serial.println(uartBuffer + "$"); 
            
            // 解析数据
            parseSTM32Data(uartBuffer);
            uartBuffer = ""; // 清空缓冲区
        } 
        else if (c != '\r' && c != '\n') {
            uartBuffer += c; // 累加有效字符
        }
    }

    // 5秒上报一次云端
    if (millis() - lastUpload > 5000) {
        lastUpload = millis();
        uploadData();
    }
}