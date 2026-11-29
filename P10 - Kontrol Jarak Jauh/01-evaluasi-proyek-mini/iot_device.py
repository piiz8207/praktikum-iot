#!/usr/bin/env python3

import random
import sys
import threading
import time
from datetime import datetime
import paho.mqtt.client as mqtt

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

BROKER_HOST = "localhost"
BROKER_PORT = 1883
KEEPALIVE_SEC = 60

NIM = "2410020118"
CLIENT_ID = "ESP32-Sim-2410020118"

TOPIC_SENSOR_SUHU = "iot/2410020118/sensor/suhu"
TOPIC_AKTUATOR_RELAY = "iot/2410020118/aktuator/relay"
TOPIC_AKTUATOR_PWM = "iot/2410020118/aktuator/pwm"
TOPIC_STATUS_RELAY = "iot/2410020118/status/relay"
TOPIC_STATUS_PWM = "iot/2410020118/status/pwm"

GPIO_DHT22 = 4
GPIO_RELAY = 26
GPIO_LED_PWM = 2

SUHU_MIN = 25.0
SUHU_MAX = 34.0
PUBLISH_INTERVAL_SEC = 3.0

state_lock = threading.Lock()
stop_event = threading.Event()

device_state = {
    "suhu": 28.50,
    "relay": "OFF",
    "pwm": 0,
}


def timestamp() -> str:
    return datetime.now().strftime("%H:%M:%S")


def buat_bar_visual(persentase: float, lebar: int = 15) -> str:
    terisi = round((persentase / 100.0) * lebar)
    return "#" * terisi + "-" * (lebar - terisi)


def on_connect(client: mqtt.Client, userdata, flags, reason_code, properties):
    if not reason_code.is_failure:
        print(f"[{timestamp()}] [MQTT] Terhubung ke broker {BROKER_HOST}:{BROKER_PORT} (Client ID: {CLIENT_ID})")

        client.subscribe(
            [
                (TOPIC_AKTUATOR_RELAY, 1),
                (TOPIC_AKTUATOR_PWM, 1),
            ]
        )
        print(f"[{timestamp()}] [SUB]  Berlangganan ke: {TOPIC_AKTUATOR_RELAY}")
        print(f"[{timestamp()}] [SUB]  Berlangganan ke: {TOPIC_AKTUATOR_PWM}")

        with state_lock:
            relay_awal = device_state["relay"]
            pwm_awal = device_state["pwm"]

        client.publish(TOPIC_STATUS_RELAY, payload=relay_awal, qos=1, retain=True)
        client.publish(TOPIC_STATUS_PWM, payload=str(pwm_awal), qos=1, retain=True)
        print(
            f"[{timestamp()}] [SYNC] Status awal dikirim -> Relay: {relay_awal}, PWM: {pwm_awal}/255"
        )
        print("-" * 78)
    else:
        print(f"[{timestamp()}] [ERROR] Gagal terhubung ke broker MQTT. Reason code: {reason_code}")


def on_disconnect(client: mqtt.Client, userdata, disconnect_flags, reason_code, properties):
    if not stop_event.is_set():
        print(
            f"[{timestamp()}] [WARN] Koneksi ke broker terputus (Reason: {reason_code}). "
            "Mencoba reconnect otomatis..."
        )


def on_message(client: mqtt.Client, userdata, msg: mqtt.MQTTMessage):
    payload_raw = msg.payload.decode("utf-8", errors="replace").strip()
    topik = msg.topic

    if topik == TOPIC_AKTUATOR_RELAY:
        perintah = payload_raw.upper()
        if perintah in ("ON", "OFF"):
            with state_lock:
                device_state["relay"] = perintah

            level_logika = "HIGH (Kontak Relay TERTUTUP / Beban MENYALA)" if perintah == "ON" else "LOW (Kontak Relay TERBUKA / Beban MATI)"
            print(
                f"[{timestamp()}] [RELAY] GPIO {GPIO_RELAY} -> {perintah} | Status Pin: {level_logika}"
            )

            client.publish(TOPIC_STATUS_RELAY, payload=perintah, qos=1, retain=True)
            print(
                f"[{timestamp()}] [FEEDBACK] {TOPIC_STATUS_RELAY} <- \"{perintah}\""
            )
        else:
            print(
                f"[{timestamp()}] [WARN] Perintah relay tidak valid di {topik}: \"{payload_raw}\""
            )

    elif topik == TOPIC_AKTUATOR_PWM:
        try:
            nilai_float = float(payload_raw)
            if not nilai_float.is_integer():
                raise ValueError("Nilai PWM harus bilangan bulat")
            nilai_pwm = int(nilai_float)
        except ValueError:
            print(
                f"[{timestamp()}] [WARN] Payload PWM tidak valid di {topik}: \"{payload_raw}\""
            )
            return

        if 0 <= nilai_pwm <= 255:
            with state_lock:
                device_state["pwm"] = nilai_pwm

            persentase = (nilai_pwm / 255.0) * 100.0
            bar = buat_bar_visual(persentase)
            print(
                f"[{timestamp()}] [PWM]   GPIO {GPIO_LED_PWM}  -> Nilai PWM: {nilai_pwm:3d}/255 "
                f"| Kecerahan LED: {persentase:5.1f}% [{bar}]"
            )

            client.publish(TOPIC_STATUS_PWM, payload=str(nilai_pwm), qos=1, retain=True)
            print(
                f"[{timestamp()}] [FEEDBACK] {TOPIC_STATUS_PWM} <- \"{nilai_pwm}\""
            )
        else:
            print(
                f"[{timestamp()}] [WARN] Nilai PWM di luar rentang (0-255): {nilai_pwm}"
            )


def sensor_publisher_worker(client: mqtt.Client):
    while not stop_event.is_set():
        with state_lock:
            perubahan = random.uniform(-0.65, 0.65)
            suhu_baru = max(SUHU_MIN, min(SUHU_MAX, device_state["suhu"] + perubahan))
            device_state["suhu"] = round(suhu_baru, 2)
            suhu_kirim = device_state["suhu"]

        if client.is_connected():
            payload_suhu = f"{suhu_kirim:.2f}"
            info = client.publish(TOPIC_SENSOR_SUHU, payload=payload_suhu, qos=0)
            if info.rc == mqtt.MQTT_ERR_SUCCESS:
                print(
                    f"[{timestamp()}] [DHT22] GPIO {GPIO_DHT22}  -> Suhu: {payload_suhu} °C "
                    f"-> Publish ke {TOPIC_SENSOR_SUHU}"
                )
        else:
            print(
                f"[{timestamp()}] [WAIT]  Menunggu koneksi ke broker MQTT..."
            )

        stop_event.wait(PUBLISH_INTERVAL_SEC)


def main():
    print("=" * 78)
    print(" SIMULATOR PERANGKAT IoT ESP32 - EVALUASI MATERI 10 (SIF1502)")
    print(f" Mahasiswa : M. Hafizh Sparta | NIM : {NIM}")
    print(f" Broker    : {BROKER_HOST}:{BROKER_PORT}")
    print("=" * 78)

    client = mqtt.Client(
        mqtt.CallbackAPIVersion.VERSION2,
        client_id=CLIENT_ID,
    )
    client.reconnect_delay_set(min_delay=1, max_delay=30)

    client.on_connect = on_connect
    client.on_disconnect = on_disconnect
    client.on_message = on_message

    try:
        client.connect(BROKER_HOST, BROKER_PORT, keepalive=KEEPALIVE_SEC)
    except (ConnectionRefusedError, OSError) as exc:
        print(
            f"[{timestamp()}] [WARN] Broker Mosquitto belum dapat dihubungi ({exc})."
        )
        print(
            f"[{timestamp()}] [INFO] Mencoba koneksi asinkron..."
        )
        client.connect_async(BROKER_HOST, BROKER_PORT, keepalive=KEEPALIVE_SEC)

    client.loop_start()

    sensor_thread = threading.Thread(
        target=sensor_publisher_worker,
        args=(client,),
        name="DHT22-Publisher-Thread",
        daemon=True,
    )
    sensor_thread.start()

    print(f"[{timestamp()}] [INFO] Simulator berjalan. Tekan Ctrl+C untuk berhenti.\n")

    try:
        while not stop_event.is_set():
            time.sleep(0.5)
    except KeyboardInterrupt:
        print(f"\n[{timestamp()}] [STOP] Menghentikan simulator...")
    finally:
        stop_event.set()
        sensor_thread.join(timeout=2.0)
        client.loop_stop()
        if client.is_connected():
            client.disconnect()
        print(f"[{timestamp()}] [DONE] Simulator berhenti.")


if __name__ == "__main__":
    main()