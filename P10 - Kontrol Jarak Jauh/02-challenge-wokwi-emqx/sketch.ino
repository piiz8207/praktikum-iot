#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <ESP32Servo.h>

const char* WIFI_SSID      = "Wokwi-GUEST";
const char* WIFI_PASSWORD  = "";
const int   WIFI_CHANNEL   = 6;

const char* MQTT_BROKER    = "broker.emqx.io";
const int   MQTT_PORT      = 1883;
const char* MQTT_CLIENT_ID = "ESP32-Wokwi-2410020118";

const char* TOPIC_SENSOR_SUHU     = "iot/2410020118/sensor/suhu";
const char* TOPIC_ALARM_SUHU      = "iot/2410020118/alarm/suhu";
const char* TOPIC_AKTUATOR_LED    = "iot/2410020118/aktuator/led";
const char* TOPIC_STATUS_LED      = "iot/2410020118/status/led";
const char* TOPIC_AKTUATOR_PWM    = "iot/2410020118/aktuator/pwm";
const char* TOPIC_STATUS_PWM      = "iot/2410020118/status/pwm";
const char* TOPIC_MODE            = "iot/2410020118/mode";
const char* TOPIC_STATUS_MODE     = "iot/2410020118/status/mode";
const char* TOPIC_AKTUATOR_BUZZER = "iot/2410020118/aktuator/buzzer";
const char* TOPIC_STATUS_BUZZER   = "iot/2410020118/status/buzzer";
const char* TOPIC_AKTUATOR_SERVO  = "iot/2410020118/aktuator/servo";
const char* TOPIC_STATUS_SERVO    = "iot/2410020118/status/servo";

const int   DHT_PIN          = 15;
const int   DHT_TYPE         = DHT22;
const int   LED_PIN          = 2;
const int   BUZZER_PIN       = 4;
const int   SERVO_PIN        = 13;
const int   BUZZER_FREQ_HZ   = 1000;
const float SUHU_THRESHOLD_C = 35.0f;

const unsigned long PUBLISH_INTERVAL_MS   = 5000;
const unsigned long RECONNECT_INTERVAL_MS = 5000;

WiFiClient espClient;
PubSubClient mqttClient(espClient);
DHT dht(DHT_PIN, DHT_TYPE);
Servo servoMotor;

unsigned long lastPublishMillis   = 0;
unsigned long lastReconnectMillis = 0;
bool firstSampleImmediate         = true;

bool  autoMode      = true;
bool  ledState      = false;
int   pwmValue      = 0;
bool  buzzerState   = false;
int   servoAngle    = 0;
float lastKnownSuhu = NAN;

bool isValidInteger(const String& str) {
  if (str.length() == 0) return false;
  unsigned int startIdx = 0;
  if (str.charAt(0) == '-' || str.charAt(0) == '+') {
    if (str.length() == 1) return false;
    startIdx = 1;
  }
  for (unsigned int i = startIdx; i < str.length(); i++) {
    if (!isDigit(str.charAt(i))) return false;
  }
  return true;
}

void publishModeStatus() {
  const char* modeStr = autoMode ? "AUTO" : "MANUAL";
  mqttClient.publish(TOPIC_STATUS_MODE, modeStr, true);
  Serial.printf("[FEEDBACK] %s -> %s\n", TOPIC_STATUS_MODE, modeStr);
}

void publishLedStatus() {
  const char* ledStr = ledState ? "ON" : "OFF";
  mqttClient.publish(TOPIC_STATUS_LED, ledStr, true);
  Serial.printf("[FEEDBACK] %s -> %s\n", TOPIC_STATUS_LED, ledStr);
}

void publishPwmStatus() {
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", pwmValue);
  mqttClient.publish(TOPIC_STATUS_PWM, buf, true);
  Serial.printf("[FEEDBACK] %s -> %s\n", TOPIC_STATUS_PWM, buf);
}

void publishBuzzerStatus() {
  const char* buzStr = buzzerState ? "ON" : "OFF";
  mqttClient.publish(TOPIC_STATUS_BUZZER, buzStr, true);
  Serial.printf("[FEEDBACK] %s -> %s\n", TOPIC_STATUS_BUZZER, buzStr);
}

void publishServoStatus() {
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", servoAngle);
  mqttClient.publish(TOPIC_STATUS_SERVO, buf, true);
  Serial.printf("[FEEDBACK] %s -> %s\n", TOPIC_STATUS_SERVO, buf);
}

void publishAllInitialStatus() {
  publishModeStatus();
  publishLedStatus();
  publishPwmStatus();
  publishBuzzerStatus();
  publishServoStatus();
}

void setBuzzerOutput(bool active) {
  if (active) {
    buzzerState = true;
    tone(BUZZER_PIN, BUZZER_FREQ_HZ);
  } else {
    if (buzzerState) {
      noTone(BUZZER_PIN);
    }
    buzzerState = false;
    digitalWrite(BUZZER_PIN, LOW);
  }
}

void evaluateAutoControl(float suhu) {
  if (!autoMode) return;

  if (suhu > SUHU_THRESHOLD_C) {
    if (!buzzerState) {
      setBuzzerOutput(true);
      Serial.println("[AUTO] Suhu > 35.0 C -> Buzzer GPIO 4: ON (1000 Hz)");
      publishBuzzerStatus();
    }
    if (servoAngle != 90) {
      servoAngle = 90;
      servoMotor.write(servoAngle);
      Serial.println("[AUTO] Suhu > 35.0 C -> Servo GPIO 13: 90 derajat");
      publishServoStatus();
    }
  } else {
    if (buzzerState) {
      setBuzzerOutput(false);
      Serial.println("[AUTO] Suhu <= 35.0 C -> Buzzer GPIO 4: OFF");
      publishBuzzerStatus();
    }
    if (servoAngle != 0) {
      servoAngle = 0;
      servoMotor.write(servoAngle);
      Serial.println("[AUTO] Suhu <= 35.0 C -> Servo GPIO 13: 0 derajat");
      publishServoStatus();
    }
  }
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String message = "";
  message.reserve(length);
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  message.trim();

  String topicStr = String(topic);
  String upperCmd = message;
  upperCmd.toUpperCase();

  if (topicStr == TOPIC_AKTUATOR_LED) {
    if (upperCmd == "ON") {
      ledState = true;
      pwmValue = 255;
      analogWrite(LED_PIN, pwmValue);
      Serial.println("[LED] GPIO 2 -> ON (PWM: 255)");
      publishLedStatus();
      publishPwmStatus();
    } else if (upperCmd == "OFF") {
      ledState = false;
      pwmValue = 0;
      analogWrite(LED_PIN, pwmValue);
      Serial.println("[LED] GPIO 2 -> OFF (PWM: 0)");
      publishLedStatus();
      publishPwmStatus();
    } else {
      Serial.printf("[WARN] Perintah LED tidak valid: %s\n", message.c_str());
    }
  } else if (topicStr == TOPIC_AKTUATOR_PWM) {
    if (!isValidInteger(message)) {
      Serial.printf("[WARN] Payload PWM tidak valid: %s\n", message.c_str());
      return;
    }
    int nilai = message.toInt();
    if (nilai >= 0 && nilai <= 255) {
      pwmValue = nilai;
      ledState = (pwmValue > 0);
      analogWrite(LED_PIN, pwmValue);
      Serial.printf("[PWM] GPIO 2 -> Nilai PWM: %d/255\n", pwmValue);
      publishPwmStatus();
      publishLedStatus();
    } else {
      Serial.printf("[WARN] Nilai PWM di luar rentang 0-255: %d\n", nilai);
    }
  } else if (topicStr == TOPIC_MODE) {
    if (upperCmd == "AUTO") {
      autoMode = true;
      Serial.println("[MODE] Sistem beralih ke mode AUTO");
      publishModeStatus();
      if (!isnan(lastKnownSuhu)) {
        evaluateAutoControl(lastKnownSuhu);
      }
    } else if (upperCmd == "MANUAL") {
      autoMode = false;
      Serial.println("[MODE] Sistem beralih ke mode MANUAL");
      publishModeStatus();
    } else {
      Serial.printf("[WARN] Perintah mode tidak valid: %s\n", message.c_str());
    }
  } else if (topicStr == TOPIC_AKTUATOR_BUZZER) {
    if (autoMode) {
      Serial.println("[INFO] Kontrol buzzer manual diabaikan karena mode AUTO aktif");
      publishBuzzerStatus();
      return;
    }
    if (upperCmd == "ON") {
      setBuzzerOutput(true);
      Serial.println("[BUZZER] GPIO 4 -> ON (1000 Hz)");
      publishBuzzerStatus();
    } else if (upperCmd == "OFF") {
      setBuzzerOutput(false);
      Serial.println("[BUZZER] GPIO 4 -> OFF");
      publishBuzzerStatus();
    } else {
      Serial.printf("[WARN] Perintah buzzer tidak valid: %s\n", message.c_str());
    }
  } else if (topicStr == TOPIC_AKTUATOR_SERVO) {
    if (autoMode) {
      Serial.println("[INFO] Kontrol servo manual diabaikan karena mode AUTO aktif");
      publishServoStatus();
      return;
    }
    if (!isValidInteger(message)) {
      Serial.printf("[WARN] Payload sudut servo tidak valid: %s\n", message.c_str());
      return;
    }
    int sudut = message.toInt();
    if (sudut >= 0 && sudut <= 180) {
      servoAngle = sudut;
      servoMotor.write(servoAngle);
      Serial.printf("[SERVO] GPIO 13 -> Sudut: %d derajat\n", servoAngle);
      publishServoStatus();
    } else {
      Serial.printf("[WARN] Sudut servo di luar rentang 0-180: %d\n", sudut);
    }
  }
}

void connectWiFi() {
  Serial.printf("[WIFI] Menghubungkan ke SSID %s", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD, WIFI_CHANNEL);

  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print(".");
  }

  Serial.println();
  Serial.print("[WIFI] Terhubung! IP ESP32: ");
  Serial.println(WiFi.localIP());
}

bool reconnectMQTT() {
  Serial.printf("[MQTT] Menghubungkan ke %s:%d (%s)... ", MQTT_BROKER, MQTT_PORT, MQTT_CLIENT_ID);

  if (mqttClient.connect(MQTT_CLIENT_ID)) {
    Serial.println("TERHUBUNG");

    mqttClient.subscribe(TOPIC_AKTUATOR_LED, 1);
    mqttClient.subscribe(TOPIC_AKTUATOR_PWM, 1);
    mqttClient.subscribe(TOPIC_MODE, 1);
    mqttClient.subscribe(TOPIC_AKTUATOR_BUZZER, 1);
    mqttClient.subscribe(TOPIC_AKTUATOR_SERVO, 1);

    Serial.println("[MQTT] Subscribed ke seluruh topik kontrol aktuator dan mode");
    publishAllInitialStatus();
    return true;
  } else {
    Serial.printf("GAGAL (rc=%d), mencoba ulang dalam 5 detik\n", mqttClient.state());
    return false;
  }
}

void publishTemperatureAndAlarm() {
  float suhu = dht.readTemperature();
  if (isnan(suhu)) {
    Serial.println("[ERROR] Pembacaan sensor DHT22 pada GPIO 15 gagal");
    return;
  }

  lastKnownSuhu = suhu;

  char payloadSuhu[12];
  snprintf(payloadSuhu, sizeof(payloadSuhu), "%.2f", suhu);

  if (mqttClient.publish(TOPIC_SENSOR_SUHU, payloadSuhu)) {
    Serial.printf("[SENSOR] Suhu DHT22: %s C -> %s\n", payloadSuhu, TOPIC_SENSOR_SUHU);
  }

  if (suhu > SUHU_THRESHOLD_C) {
    char payloadAlarm[64];
    snprintf(payloadAlarm, sizeof(payloadAlarm), "BAHAYA - Suhu Tinggi (%.2f C)", suhu);
    mqttClient.publish(TOPIC_ALARM_SUHU, payloadAlarm);
    Serial.printf("[ALARM] %s -> %s\n", payloadAlarm, TOPIC_ALARM_SUHU);
  }

  evaluateAutoControl(suhu);
}

void setup() {
  Serial.begin(115200);
  delay(200);

  Serial.println("[SYSTEM] Inisialisasi Smart Control Node ESP32 (NIM 2410020118)");

  ESP32PWM::allocateTimer(3);
  servoMotor.setPeriodHertz(50);
  servoMotor.attach(SERVO_PIN, 500, 2400);
  servoMotor.write(0);

  pinMode(LED_PIN, OUTPUT);
  analogWrite(LED_PIN, 0);

  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  dht.begin();

  connectWiFi();

  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
  mqttClient.setBufferSize(512);
  mqttClient.setKeepAlive(60);
  mqttClient.setCallback(mqttCallback);

  reconnectMQTT();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  unsigned long currentMillis = millis();

  if (!mqttClient.connected()) {
    if (currentMillis - lastReconnectMillis >= RECONNECT_INTERVAL_MS) {
      lastReconnectMillis = currentMillis;
      reconnectMQTT();
    }
  } else {
    mqttClient.loop();

    if (firstSampleImmediate || (currentMillis - lastPublishMillis >= PUBLISH_INTERVAL_MS)) {
      firstSampleImmediate = false;
      lastPublishMillis = currentMillis;
      publishTemperatureAndAlarm();
    }
  }
}
