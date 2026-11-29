# Tugas Praktek 10 - Dashboard Node-RED untuk Kontrol Relay dan Monitoring Suhu

Proyek mini mata kuliah **Pemrograman Internet of Things (SIF1502) — Pertemuan 10** yang mengimplementasikan komunikasi **MQTT Bi-Directional** (Uplink Telemetry, Downlink Command, dan Closed-Loop Status Feedback) antara perangkat IoT berbasis ESP32 (disimulasikan dengan Python `paho-mqtt` v2.x serta referensi firmware C++ Arduino) dan antarmuka **Node-RED Dashboard**.

---

## Struktur File Proyek

```text
01-evaluasi-proyek-mini/
├── screenshots/
│   └── dashboard_ui.png    # Dokumentasi tampilan Node-RED Dashboard dan log terminal
├── demo_evaluasi10.mp4     # Video demonstrasi sistem kontrol jarak jauh (39 detik)
├── esp32_evaluasi10.ino    # Referensi firmware C++ Arduino IDE untuk perangkat keras ESP32 asli
├── flows_evaluasi10.json   # Konfigurasi flow & UI Node-RED Dashboard siap import
├── iot_device.py           # Simulator perangkat IoT ESP32 berbasis Python (Paho-MQTT v2.x, Multi-threading)
└── README.md               # Dokumentasi arsitektur, topik MQTT, panduan instalasi & pengujian
```

---

## Arsitektur & Diagram Alur Komunikasi MQTT Bi-Directional

Sistem terdiri dari **3 lapisan utama**: Perangkat IoT (Sensor & Aktuator), Broker MQTT Mosquitto (`localhost:1883`), dan Dashboard Node-RED (`http://localhost:1880/ui`). Setiap perintah kontrol dari dashboard tidak langsung diasumsikan berhasil di sisi UI, melainkan diverifikasi melalui **feedback loop** dari perangkat setelah status pin diperbarui.

```mermaid
flowchart LR
    subgraph DEV["Lapisan Perangkat IoT (iot_device.py / ESP32)"]
        DHT["Sensor DHT22 (GPIO 4)<br/>Interval: 3 Detik"]
        REL["Aktuator Relay (GPIO 26)<br/>ON / OFF"]
        PWM["Aktuator LED PWM (GPIO 2)<br/>Nilai: 0 - 255"]
    end

    subgraph BRK["Lapisan Broker MQTT"]
        MOSQ["Eclipse Mosquitto<br/>localhost:1883<br/>(Tanpa Autentikasi)"]
    end

    subgraph APP["Lapisan Aplikasi (Node-RED Dashboard)"]
        subgraph GRP1["Grup: Monitoring Sensor"]
            GAUGE["UI Gauge: Suhu DHT22 (0-50 °C)"]
            CHART["UI Chart: Grafik Tren Suhu"]
        end
        subgraph GRP2["Grup: Kontrol Aktuator"]
            SW["UI Switch: Kontrol Relay<br/>(passthru: false)"]
            TXT_R["UI Text: Status Aktual Relay"]
            SL["UI Slider: Kecerahan LED PWM<br/>(0-255, passthru: false)"]
            TXT_P["UI Text: Status Aktual PWM"]
        end
    end

    DHT -- "Uplink: iot/2410020118/sensor/suhu" --> MOSQ
    MOSQ -- "parseFloat()" --> GAUGE
    MOSQ -- "parseFloat()" --> CHART

    SW -- "Downlink: iot/2410020118/aktuator/relay" --> MOSQ
    MOSQ -- "ON / OFF" --> REL
    REL -. "Feedback: iot/2410020118/status/relay" .-> MOSQ
    MOSQ -. "Status Real-Time" .-> TXT_R

    SL -- "Downlink: iot/2410020118/aktuator/pwm" --> MOSQ
    MOSQ -- "0 - 255" --> PWM
    PWM -. "Feedback: iot/2410020118/status/pwm" .-> MOSQ
    MOSQ -. "Status Real-Time" .-> TXT_P
```

---

## Daftar Topik MQTT & Pemetaan Pin

Seluruh topik menggunakan namespace unik berbasis NIM **`2410020118`**:

| Topik MQTT | Arah Komunikasi | Tipe / Contoh Payload | QoS / Retain | Komponen & Pin GPIO | Deskripsi Fungsi |
| :--- | :--- | :--- | :---: | :--- | :--- |
| `iot/2410020118/sensor/suhu` | **Uplink** (Device -> Dashboard) | Float string (`"28.45"`) | QoS 0 / No | DHT22 (`GPIO 4`) | Mengirim data suhu (°C) setiap **3 detik** (rentang simulasi `25.0`–`34.0` °C). |
| `iot/2410020118/aktuator/relay` | **Downlink** (Dashboard -> Device) | String (`"ON"` / `"OFF"`) | QoS 1 / No | Modul Relay (`GPIO 26`) | Perintah menyalakan (`"ON"`) atau mematikan (`"OFF"`) relay dari `ui_switch`. |
| `iot/2410020118/aktuator/pwm` | **Downlink** (Dashboard -> Device) | Integer (`0` – `255`) | QoS 1 / No | LED Indikator (`GPIO 2`) | Perintah mengatur tingkat kecerahan LED via sinyal PWM dari `ui_slider`. |
| `iot/2410020118/status/relay` | **Feedback** (Device -> Dashboard) | String (`"ON"` / `"OFF"`) | QoS 1 / Yes | Modul Relay (`GPIO 26`) | Konfirmasi status aktual relay dari perangkat ke komponen `ui_text`. |
| `iot/2410020118/status/pwm` | **Feedback** (Device -> Dashboard) | Integer (`0` – `255`) | QoS 1 / Yes | LED Indikator (`GPIO 2`) | Konfirmasi nilai aktual PWM dari perangkat ke komponen `ui_text`. |

---

## Panduan Instalasi & Pengujian 3 Lapisan

### Lapisan 1: Broker MQTT (Eclipse Mosquitto Lokal)

1. Pastikan **Eclipse Mosquitto** sudah terinstal di komputer Anda.
2. Pastikan konfigurasi `mosquitto.conf` mengizinkan koneksi lokal pada port `1883` tanpa autentikasi:
   ```conf
   listener 1883
   allow_anonymous true
   ```
3. Jalankan broker Mosquitto melalui terminal (PowerShell / CMD / Linux Terminal):
   ```bash
   mosquitto -v
   ```
   *(Jika layanan Mosquitto sudah berjalan otomatis sebagai Windows Service di background pada port `1883`, langkah ini dapat dilewati).*

---

### Lapisan 2: Simulator Perangkat IoT Python (`iot_device.py`)

1. Pastikan menggunakan **Python 3.8+** dan instal library `paho-mqtt` versi **2.x**:
   ```bash
   pip install "paho-mqtt>=2.0.0"
   ```
2. Masuk ke direktori proyek dan jalankan simulator perangkat:
   ```bash
   cd "01-evaluasi-proyek-mini"
   python iot_device.py
   ```
3. Verifikasi pada terminal bahwa:
   - Klien berhasil terhubung dengan Client ID `ESP32-Sim-2410020118`.
   - Berlangganan ke topik `iot/2410020118/aktuator/relay` dan `iot/2410020118/aktuator/pwm`.
   - Data suhu DHT22 dipublikasikan secara non-blocking setiap **3 detik** ke `iot/2410020118/sensor/suhu`.
   - Untuk menghentikan program secara aman kapan saja, tekan `Ctrl+C`.

---

### Lapisan 3: Node-RED & Node-RED Dashboard (`http://localhost:1880/ui`)

1. Jalankan **Node-RED** melalui terminal baru:
   ```bash
   node-red
   ```
2. Buka editor Node-RED di browser pada alamat: http://localhost:1880
3. **Instal Palet Dashboard** (jika belum terpasang):
   - Klik menu tiga garis (kanan atas) -> **Manage palette** -> tab **Install**.
   - Cari **`node-red-dashboard`** lalu klik **Install**.
4. **Import File Flow Proyek**:
   - Klik menu tiga garis (kanan atas) -> **Import** -> **select a file to import**.
   - Pilih file `flows_evaluasi10.json` dari folder `01-evaluasi-proyek-mini/`, lalu klik **Import**.
   - Klik tombol **Deploy** (merah di kanan atas) hingga indikator di bawah node MQTT bertuliskan **`connected`**.
5. **Buka & Uji Antarmuka Dashboard**:
   - Buka tab browser baru ke alamat: **http://localhost:1880/ui**
   - Pilih tab **`Evaluasi 10 - Kontrol Relay & PWM`**.
   - **Uji Monitoring Suhu (Uplink)**: Amati jarum **Gauge (`Suhu DHT22`)** dan garis **Line Chart (`Grafik Tren Suhu`)** pada grup *Monitoring Sensor* yang bergerak otomatis setiap 3 detik mengikuti kiriman `iot_device.py`.
   - **Uji Kontrol Relay & Feedback**: Klik switch **`Kontrol Relay (GPIO 26)`** ke posisi ON/OFF. Amati log eksekusi `GPIO 26` di terminal Python serta perubahan teks **`Status Aktual Relay (GPIO 26)`** secara real-time.
   - **Uji Kontrol LED PWM & Feedback**: Geser slider **`Kecerahan LED PWM (GPIO 2)`** antara `0` hingga `255`. Amati persentase kecerahan LED `GPIO 2` di terminal Python dan pembaruan nilai pada **`Status Aktual PWM (GPIO 2)`** di dashboard.

*(Opsional — Pengujian CLI Manual dengan Mosquitto Client)*:
```bash
# Memantau seluruh lalu lintas topik mahasiswa
mosquitto_sub -h localhost -p 1883 -t "iot/2410020118/#" -v

# Menguji perintah relay & PWM langsung via CLI
mosquitto_pub -h localhost -p 1883 -t "iot/2410020118/aktuator/relay" -m "ON"
mosquitto_pub -h localhost -p 1883 -t "iot/2410020118/aktuator/pwm" -m "192"
```

---

## Dokumentasi Hasil Pengujian

### Screenshot
![Screenshot Dashboard Node-RED](./screenshots/dashboard_ui.png)

*Tampilan grup Monitoring Sensor (Gauge & Grafik Tren Suhu) dan grup Kontrol Aktuator (Switch Relay, Slider PWM, beserta indikator Status Aktual).*

### Video Demonstrasi

https://github.com/piiz8207/praktikum-iot/raw/main/P10%20-%20Kontrol%20Jarak%20Jauh/01-evaluasi-proyek-mini/demo_evaluasi10.mp4