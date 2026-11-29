#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>

const char* WIFI_SSID      = "NAMA_WIFI_ANDA";
const char* WIFI_PASSWORD  = "PASSWORD_WIFI_ANDA";

// isi dengan alamat IPv4 komputer yang menjalankan mosquitto di jaringan wifi yang sama
const char* MQTT_BROKER    = "192.168.1.100";
const int   MQTT_PORT      = 1883;
const char* MQTT_CLIENT_ID = "ESP32-HW-2410020118";

const char* TOPIC_SENSOR_SUHU    = "iot/2410020118/sensor/suhu";
const char* TOPIC_AKTUATOR_RELAY = "iot/2410020118/aktuator/relay";
const char* TOPIC_AKTUATOR_PWM   = "iot/2410020118/aktuator/pwm";
const char* TOPIC_STATUS_RELAY   = "iot/2410020118/status/relay";
const char* TOPIC_STATUS_PWM     = "iot/2410020118/status/pwm";

#define DHT_PIN      4
#define DHT_TYPE     DHT22
#define RELAY_PIN    26
#define LED_PWM_PIN  2

// sesuaikan dengan tipe modul relay (Active-HIGH atau Active-LOW)
#define RELAY_ON_LEVEL   HIGH
#define RELAY_OFF_LEVEL  LOW

WiFiClient espClient;
PubSubClient mqttClient(espClient);
DHT dht(DHT_PIN, DHT_TYPE);

const unsigned long PUBLISH_INTERVAL_MS   = 3000;
const unsigned long RECONNECT_INTERVAL_MS = 5000;

unsigned long lastPublishMillis   = 0;
unsigned long lastReconnectMillis = 0;

bool relayState = false;
int  pwmValue   = 0;

bool isValidInteger(const String& str) {
  if (str.length() == 0) return false;
  unsigned int startIdx = 0;
  if (str.charAt(0) == '-' || str.charAt(0) == '+') {
    if (str.length() == 1) return false;
    startIdx = 1;
  }
  for (unsigned int i = startIdx; i < str.length(); i++) {
    if (!isDigit(str.charAt(i))) {
      return false;
    }
  }
  return true;
}

void publishRelayStatus() {
  const char* statusStr = relayState ? "ON" : "OFF";
  mqttClient.publish(TOPIC_STATUS_RELAY, statusStr, true);
  Serial.printf("[FEEDBACK] %s <- \"%s\"\n", TOPIC_STATUS_RELAY, statusStr);
}

void publishPwmStatus() {
  char pwmBuf[8];
  snprintf(pwmBuf, sizeof(pwmBuf), "%d", pwmValue);
  mqttClient.publish(TOPIC_STATUS_PWM, pwmBuf, true);
  Serial.printf("[FEEDBACK] %s <- \"%s\"\n", TOPIC_STATUS_PWM, pwmBuf);
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String message = "";
  message.reserve(length);
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  message.trim();

  String topicStr = String(topic);

  if (topicStr == TOPIC_AKTUATOR_RELAY) {
    String cmd = message;
    cmd.toUpperCase();

    if (cmd == "ON") {
      relayState = true;
      digitalWrite(RELAY_PIN, RELAY_ON_LEVEL);
      Serial.println("[RELAY] GPIO 26 -> ON (Relay Aktif)");
      publishRelayStatus();
    } else if (cmd == "OFF") {
      relayState = false;
      digitalWrite(RELAY_PIN, RELAY_OFF_LEVEL);
      Serial.println("[RELAY] GPIO 26 -> OFF (Relay Nonaktif)");
      publishRelayStatus();
    } else {
      Serial.printf("[WARN] Perintah relay tidak dikenali: \"%s\"\n", message.c_str());
    }
  }
  else if (topicStr == TOPIC_AKTUATOR_PWM) {
    if (!isValidInteger(message)) {
      Serial.printf("[WARN] Payload PWM tidak valid: \"%s\"\n", message.c_str());
      return;
    }

    int nilai = message.toInt();
    if (nilai >= 0 && nilai <= 255) {
      pwmValue = nilai;
      analogWrite(LED_PWM_PIN, pwmValue);

      float persentase = (pwmValue / 255.0f) * 100.0f;
      Serial.printf("[PWM]   GPIO 2  -> Nilai PWM: %d/255 (Kecerahan: %.1f%%)\n", pwmValue, persentase);
      publishPwmStatus();
    } else {
      Serial.printf("[WARN] Nilai PWM di luar batas (0-255): %d\n", nilai);
    }
  }
}

void connectWiFi() {
  Serial.printf("\n[WIFI] Menghubungkan ke SSID: %s", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\n[WIFI] Terhubung!");
  Serial.print("[WIFI] Alamat IP ESP32: ");
  Serial.println(WiFi.localIP());
}

bool reconnectMQTT() {
  Serial.printf("[MQTT] Menghubungkan ke broker %s:%d (%s)... ", MQTT_BROKER, MQTT_PORT, MQTT_CLIENT_ID);

  if (mqttClient.connect(MQTT_CLIENT_ID)) {
    Serial.println("BERHASIL!");

    mqttClient.subscribe(TOPIC_AKTUATOR_RELAY, 1);
    mqttClient.subscribe(TOPIC_AKTUATOR_PWM, 1);
    Serial.printf("[SUB]  Subscribed: %s\n", TOPIC_AKTUATOR_RELAY);
    Serial.printf("[SUB]  Subscribed: %s\n", TOPIC_AKTUATOR_PWM);

    publishRelayStatus();
    publishPwmStatus();
    return true;
  } else {
    Serial.printf("GAGAL (rc=%d). Coba lagi dalam 5 detik.\n", mqttClient.state());
    return false;
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);

  Serial.println("==================================================================");
  Serial.println(" FIRMWARE ESP32 - EVALUASI MATERI 10 (SIF1502)");
  Serial.println(" Mahasiswa : M. Hafizh Sparta | NIM : 2410020118");
  Serial.println("==================================================================");

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, RELAY_OFF_LEVEL);

  pinMode(LED_PWM_PIN, OUTPUT);
  analogWrite(LED_PWM_PIN, 0);

  dht.begin();

  connectWiFi();
  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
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

    if (currentMillis - lastPublishMillis >= PUBLISH_INTERVAL_MS) {
      lastPublishMillis = currentMillis;

      float suhu = dht.readTemperature();
      if (isnan(suhu)) {
        Serial.println("[ERROR] Gagal membaca data dari sensor DHT22!");
      } else {
        char payloadSuhu[12];
        snprintf(payloadSuhu, sizeof(payloadSuhu), "%.2f", suhu);

        if (mqttClient.publish(TOPIC_SENSOR_SUHU, payloadSuhu)) {
          Serial.printf("[DHT22] GPIO 4  -> Suhu: %s °C -> Publish ke %s\n", payloadSuhu, TOPIC_SENSOR_SUHU);
        }
      }
    }
  }
}