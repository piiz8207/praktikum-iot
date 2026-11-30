# Praktikum 10 - Sistem Kontrol Jarak Jauh dengan Node-RED, EMQX, dan Wokwi

Sistem monitoring suhu dan kontrol multi-aktuator jarak jauh berbasis **ESP32** pada simulator **Wokwi** yang terhubung secara *bi-directional* melalui broker MQTT publik **EMQX (`broker.emqx.io:1883`)** dengan antarmuka **Node-RED Dashboard**. Sistem memadukan telemetri sensor suhu **DHT22** secara *non-blocking*, deteksi peringatan dini suhu tinggi (`> 35.0 °C`), pengaturan **LED ON/OFF & PWM**, serta manajemen mode operasi **Otomatis (`AUTO`)** dan **Manual (`MANUAL`)** untuk mengendalikan **Buzzer** dan **Motor Servo** dengan konfirmasi status aktual (*closed-loop feedback*).

---

## Tautan Simulasi Wokwi

- **Proyek Wokwi**: [Buka Simulasi ESP32 Smart Control di Wokwi](https://wokwi.com/projects/482115235679908865)

---

## Struktur File Proyek

```text
02-challenge-wokwi-emqx/
├── screenshots/
│   ├── wokwi_rangkaian.png      # Tangkapan layar rangkaian & simulasi awal di Wokwi
│   └── dashboard_dan_serial.png # Tangkapan layar Dashboard Node-RED & Serial Monitor
├── diagram.json                 # Definisi skematik komponen & pengkabelan simulator Wokwi
├── flows_challenge.json         # Konfigurasi flow & UI Node-RED Dashboard siap import
├── libraries.txt                # Daftar dependensi pustaka Arduino untuk simulator Wokwi
├── sketch.ino                   # Firmware utama ESP32 (DHT22, LED PWM, Buzzer, Servo, MQTT)
└── README.md                    # Dokumentasi arsitektur, topik MQTT, panduan & hasil pengujian
```

---

## Arsitektur & Diagram Alur Komunikasi MQTT Bi-Directional

Sistem terdiri dari tiga lapisan terintegrasi: **Node Perangkat IoT (Wokwi ESP32)**, **Broker MQTT Publik EMQX (`broker.emqx.io:1883`)**, dan **Aplikasi Node-RED Dashboard (`http://localhost:1880/ui`)**. Seluruh komponen UI kontrol menerapkan konfigurasi `passthru: false` sehingga indikator status pada dashboard selalu merepresentasikan kondisi perangkat keras sesungguhnya berdasarkan pesan *feedback* dari ESP32.

```mermaid
flowchart LR
    subgraph WOKWI["Lapisan Perangkat IoT (ESP32 di Wokwi)"]
        DHT["Sensor DHT22 (GPIO 15)"]
        LED["LED Merah + PWM (GPIO 2)"]
        MODE["Manajemen Mode (AUTO / MANUAL)"]
        BUZ["Aktuator Buzzer (GPIO 4)"]
        SRV["Motor Servo (GPIO 13)"]
    end

    subgraph BROKER["Lapisan Broker MQTT Publik"]
        EMQX["EMQX Public Broker - broker.emqx.io:1883"]
    end

    subgraph NODERED["Lapisan Aplikasi (Node-RED Dashboard)"]
        subgraph G1["1. Monitoring Suhu & Alarm"]
            GAUGE["UI Gauge & UI Chart Suhu (0 - 50 C)"]
            ALARM["Function (> 35 C) -> UI Toast & UI Text Alarm"]
        end
        subgraph G2["2. Kontrol LED & PWM"]
            UI_LED["UI Switch LED & UI Slider PWM (0 - 255)"]
            ST_LED["UI Text Status Aktual LED & PWM"]
        end
        subgraph G3["3. Kontrol Mode & Multi-Aktuator"]
            UI_M["UI Switch Mode, Buzzer, & UI Slider Servo (0 - 180)"]
            ST_M["UI Text Status Mode, Buzzer, & Sudut Servo"]
        end
    end

    DHT -- "Uplink: sensor/suhu & alarm/suhu" --> EMQX
    EMQX -- "Data Suhu & Peringatan" --> GAUGE
    EMQX -- "Evaluasi Ambang > 35 C" --> ALARM

    UI_LED -- "Downlink: aktuator/led & aktuator/pwm" --> EMQX
    EMQX -- "ON/OFF & Nilai 0-255" --> LED
    LED -. "Feedback: status/led & status/pwm" .-> EMQX
    EMQX -. "Sinkronisasi Status" .-> ST_LED

    UI_M -- "Downlink: mode, aktuator/buzzer, aktuator/servo" --> EMQX
    EMQX -- "AUTO / MANUAL" --> MODE
    EMQX -- "Perintah Manual" --> BUZ
    EMQX -- "Perintah Manual" --> SRV
    BUZ -. "Feedback: status/buzzer" .-> EMQX
    SRV -. "Feedback: status/servo" .-> EMQX
    MODE -. "Feedback: status/mode" .-> EMQX
    EMQX -. "Sinkronisasi Status" .-> ST_M
```

---

## Daftar Topik MQTT & Pemetaan Pin

### 1. Pemetaan Pin Perangkat Keras (`board-esp32-devkit-c-v4`)

| Komponen Wokwi | Pin Komponen | Pin ESP32 | Fungsi Perangkat Keras |
| :--- | :--- | :---: | :--- |
| **Sensor Suhu (`wokwi-dht22`)** | `SDA`, `VCC`, `GND` | `GPIO 15`, `3V3`, `GND` | Membaca suhu udara (°C) secara berkala setiap 5 detik. |
| **LED Indikator (`wokwi-led` + Resistor 220 Ω)** | `Anoda (A)`, `Katoda (C)` | `GPIO 2`, `GND` | Indikator pencahayaan ON/OFF serta peredupan kecerahan PWM (`0`–`255`). |
| **Buzzer (`wokwi-buzzer`)** | `Pin 2 (Signal)`, `Pin 1 (GND)` | `GPIO 4`, `GND` | Peringatan suara (`1000 Hz`) otomatis saat suhu tinggi atau kendali manual. |
| **Motor Servo (`wokwi-servo`)** | `PWM`, `V+`, `GND` | `GPIO 13`, `5V`, `GND` | Penggerak mekanis bukaan ventilasi (`0°`–`180°`) otomatis maupun manual. |

### 2. Spesifikasi Namespace Topik MQTT (NIM `2410020118`)

| Topik MQTT | Arah Komunikasi | Tipe / Contoh Payload | QoS / Retain | Komponen Terkait | Deskripsi Fungsi |
| :--- | :--- | :--- | :---: | :--- | :--- |
| `iot/2410020118/sensor/suhu` | **Uplink** (ESP32 -> Dashboard) | Float string (`"28.50"`) | QoS 0 / No | DHT22 (`GPIO 15`) | Mengirim pembacaan suhu (°C) setiap **5 detik** menggunakan `millis()`. |
| `iot/2410020118/alarm/suhu` | **Uplink** (ESP32 -> Dashboard) | String (`"BAHAYA - Suhu Tinggi (36.50 C)"`) | QoS 0 / No | DHT22 (`GPIO 15`) | Mengirim pesan peringatan otomatis saat suhu melebihi **35.0 °C**. |
| `iot/2410020118/aktuator/led` | **Downlink** (Dashboard -> ESP32) | String (`"ON"` / `"OFF"`) | QoS 1 / No | LED (`GPIO 2`) | Perintah menyalakan penuh (`255`) atau mematikan (`0`) LED melalui `analogWrite()`. |
| `iot/2410020118/status/led` | **Feedback** (ESP32 -> Dashboard) | String (`"ON"` / `"OFF"`) | QoS 1 / Yes | LED (`GPIO 2`) | Konfirmasi kondisi aktual nyala/mati LED ke indikator dashboard. |
| `iot/2410020118/aktuator/pwm` | **Downlink** (Dashboard -> ESP32) | Integer (`0` – `255`) | QoS 1 / No | LED (`GPIO 2`) | Perintah mengatur intensitas kecerahan LED menggunakan sinyal PWM. |
| `iot/2410020118/status/pwm` | **Feedback** (ESP32 -> Dashboard) | Integer (`0` – `255`) | QoS 1 / Yes | LED (`GPIO 2`) | Konfirmasi nilai duty cycle PWM aktual yang diterapkan pada `GPIO 2`. |
| `iot/2410020118/mode` | **Downlink** (Dashboard -> ESP32) | String (`"AUTO"` / `"MANUAL"`) | QoS 1 / No | Logika Sistem | Mengubah mode kerja pengendalian buzzer dan servo (`AUTO` saat *boot*). |
| `iot/2410020118/status/mode` | **Feedback** (ESP32 -> Dashboard) | String (`"AUTO"` / `"MANUAL"`) | QoS 1 / Yes | Logika Sistem | Konfirmasi mode operasi aktif pada mikrokontroler ESP32. |
| `iot/2410020118/aktuator/buzzer` | **Downlink** (Dashboard -> ESP32) | String (`"ON"` / `"OFF"`) | QoS 1 / No | Buzzer (`GPIO 4`) | Kendali manual bunyi buzzer (`tone(4, 1000)` / `noTone(4)`) pada mode `MANUAL`. |
| `iot/2410020118/status/buzzer` | **Feedback** (ESP32 -> Dashboard) | String (`"ON"` / `"OFF"`) | QoS 1 / Yes | Buzzer (`GPIO 4`) | Konfirmasi status aktual buzzer baik akibat respons otomatis maupun manual. |
| `iot/2410020118/aktuator/servo` | **Downlink** (Dashboard -> ESP32) | Integer (`0` – `180`) | QoS 1 / No | Servo (`GPIO 13`) | Kendali manual sudut lengan motor servo (`0°`–`180°`) pada mode `MANUAL`. |
| `iot/2410020118/status/servo` | **Feedback** (ESP32 -> Dashboard) | Integer (`0` – `180`) | QoS 1 / Yes | Servo (`GPIO 13`) | Konfirmasi posisi sudut aktual motor servo pada `GPIO 13`. |

---

## Panduan Instalasi & Skenario Pengujian

### Tahap 1: Menyiapkan Simulasi ESP32 di Wokwi (`https://wokwi.com`)

1. Buka situs https://wokwi.com lalu buat proyek baru bertipe **ESP32**.
2. Salin seluruh isi file [`sketch.ino`](./sketch.ino) ke tab **`sketch.ino`** di editor Wokwi.
3. Buka tab **`diagram.json`** di Wokwi, hapus isinya, lalu tempel seluruh konfigurasi dari file [`diagram.json`](./diagram.json).
4. Buka tab **`Library Manager`** (atau buat tab **`libraries.txt`**), lalu pastikan keempat pustaka dari [`libraries.txt`](./libraries.txt) terdaftar:
   - `DHT sensor library`
   - `Adafruit Unified Sensor`
   - `PubSubClient`
   - `ESP32Servo`
5. Klik tombol **Start the simulation** (ikon Play hijau).
6. Pastikan pada **Serial Monitor** terlihat ESP32 terhubung ke Wi-Fi `Wokwi-GUEST`, berhasil tersambung ke `broker.emqx.io:1883` dengan Client ID `ESP32-Wokwi-2410020118`, serta mengirimkan status awal seluruh komponen (`mode = AUTO`, `led = OFF`, `pwm = 0`, `buzzer = OFF`, `servo = 0`).

---

### Tahap 2: Menyiapkan Node-RED & Dashboard (`http://localhost:1880/ui`)

1. Pastikan komputer terhubung ke internet (agar dapat menjangkau `broker.emqx.io:1883`), lalu jalankan **Node-RED** melalui terminal:
   ```bash
   node-red
   ```
2. Buka editor Node-RED pada peramban di alamat http://localhost:1880.
3. Apabila palet **`node-red-dashboard`** belum terpasang, buka menu kanan atas -> **Manage palette** -> tab **Install** -> cari `node-red-dashboard` -> klik **Install**.
4. Klik menu kanan atas -> **Import** -> **select a file to import**, pilih file [`flows_challenge.json`](./flows_challenge.json), lalu klik **Import**.
5. Klik tombol **Deploy** di pojok kanan atas dan pastikan seluruh node MQTT berstatus **`connected`**.
6. Buka antarmuka pengguna di alamat http://localhost:1880/ui dan pilih tab **`Challenge P10 - Smart Control`**.

---

### Tahap 3: Skenario Pengujian Terpadu

1. **Pengujian Monitoring Suhu & Peringatan Alarm (`1. Monitoring Suhu & Alarm`)**:
   - Amati komponen **Gauge (`Suhu DHT22`)** dan **Line Chart (`Tren Suhu Real-Time`)** yang diperbarui setiap 5 detik sesuai pembacaan sensor di Wokwi (awalnya `28.50 °C`, status alarm `NORMAL - Aman`).
   - Klik komponen sensor **DHT22** pada kanvas Wokwi lalu geser slider suhu ke atas **`35.0 °C`** (misalnya `38.0 °C`).
   - Verifikasi bahwa dalam siklus pembacaan berikutnya muncul **notifikasi pop-up merah (`ui_toast`)** di pojok kanan atas dashboard, teks **Status Alarm** berubah menjadi `BAHAYA - Suhu Tinggi`, serta Serial Monitor mencatat publikasi ke `iot/2410020118/alarm/suhu`.
2. **Pengujian Kontrol LED ON/OFF & PWM (`2. Kontrol LED & PWM`)**:
   - Aktifkan switch **`Kontrol LED (GPIO 2)`** ke posisi `ON`: pastikan LED merah di Wokwi menyala penuh dan indikator status aktual menampilkan `ON` serta `255 / 255`.
   - Geser slider **`Kecerahan LED PWM (GPIO 2)`** ke nilai menengah (misalnya `120`): amati perubahan tingkat terang LED di Wokwi dan konfirmasi nilai `120 / 255` pada `Status Aktual PWM`.
   - Geser slider ke `0` atau matikan switch LED ke `OFF`: pastikan LED padam dan status kembali ke `OFF` (`0 / 255`).
3. **Pengujian Respons Otomatis Buzzer & Servo pada Mode `AUTO` (`3. Kontrol Mode & Multi-Aktuator`)**:
   - Pastikan **`Status Aktual Mode`** menunjukkan `AUTO` (mode bawaan saat ESP32 pertama kali menyala).
   - Saat suhu DHT22 di Wokwi dinaikkan melebihi **`35.0 °C`**, verifikasi bahwa **Buzzer (`GPIO 4`)** otomatis berbunyi (`1000 Hz`), lengan **Motor Servo (`GPIO 13`)** bergerak ke sudut **`90°`**, dan dashboard menampilkan feedback `Status Aktual Buzzer: ON` serta `Status Aktual Servo: 90°`.
   - Turunkan kembali suhu DHT22 di Wokwi ke **`<= 35.0 °C`** (misalnya `27.0 °C`), lalu pastikan buzzer otomatis berhenti berbunyi (`OFF`) dan motor servo kembali ke posisi **`0°`**.
   - Coba klik switch buzzer atau geser slider servo saat masih berada di mode `AUTO`: perhatikan bahwa ESP32 menolak intervensi manual di Serial Monitor dan mengembalikan posisi kontrol UI sesuai status aktual perangkat.
4. **Pengujian Kendali Penuh pada Mode `MANUAL`**:
   - Ubah switch **`Mode Operasi`** pada Grup 3 ke posisi **`MANUAL`** dan pastikan `Status Aktual Mode` berubah menjadi `MANUAL`.
   - Nyalakan dan matikan **`Kontrol Buzzer (GPIO 4)`** dari dashboard serta pastikan suara buzzer di Wokwi dan teks `Status Aktual Buzzer` mengikuti perintah secara *real-time*.
   - Geser slider **`Sudut Servo (GPIO 13)`** ke berbagai sudut antara `0°` hingga `180°` (misalnya `45°`, `135°`, `180°`) dan pastikan putaran lengan servo di Wokwi serta indikator `Status Aktual Servo` terkonfirmasi akurat.

---

## Dokumentasi Hasil Pengujian

### 1. Rangkaian & Simulasi Awal ESP32 di Wokwi
![Rangkaian Wokwi ESP32](./screenshots/wokwi_rangkaian.png)

*Tampilan skematik simulasi ESP32 DevKit C v4 pada Wokwi yang terhubung dengan sensor suhu DHT22 (GPIO 15), LED merah melalui resistor 220 ohm (GPIO 2), buzzer (GPIO 4), dan motor servo (GPIO 13) saat kondisi suhu normal.*

### 2. Pengujian Alarm Suhu Tinggi pada Dashboard Node-RED & Serial Monitor
![Dashboard Node-RED dan Serial Monitor](./screenshots/dashboard_dan_serial.png)

*Tampilan berdampingan antara Node-RED Dashboard (kiri) dan simulasi Wokwi beserta Serial Monitor (kanan) saat suhu DHT22 dinaikkan melebihi 35.0 °C, menampilkan notifikasi peringatan merah, aktivasi otomatis buzzer (ON) dan servo (90°), serta log umpan balik MQTT.*

### 3. Video Demonstrasi


https://github.com/user-attachments/assets/6e66abe2-b0ee-47c3-95d5-c70cc25b5a2f


---

## Kendala yang Dihadapi & Solusinya

| No | Kendala Teknis | Penyebab | Solusi yang Diterapkan |
| :---: | :--- | :--- | :--- |
| 1 | **Konflik Timer PWM (LEDC) antara Motor Servo, LED PWM, dan Buzzer pada ESP32** | Pustaka `ESP32Servo`, fungsi `analogWrite()`, dan `tone()` sama-sama menggunakan periferal hardware timer LEDC di ESP32. Jika berbagi timer yang sama, perubahan frekuensi `1000 Hz` pada buzzer mengacaukan sinyal `50 Hz` milik servo. | Mengalokasikan timer khusus untuk servo melalui `ESP32PWM::allocateTimer(3)` pada `setup()` sebelum menginisialisasi `analogWrite()` di `GPIO 2` dan `tone()` di `GPIO 4` sehingga setiap aktuator berjalan pada timer yang terisolasi. |
| 2 | **Potensi *Infinite Message Loop* pada Switch dan Slider Node-RED Dashboard** | Apabila opsi *pass-through* aktif sementara input widget juga menerima topik `status/...` untuk sinkronisasi tampilan, pesan *feedback* dari ESP32 akan memicu pengiriman ulang perintah *downlink* tanpa henti. | Menonaktifkan opsi *pass-through* (`"passthru": false`) pada seluruh node `ui_switch` dan `ui_slider`, sehingga pembaruan dari topik `status/...` hanya menyinkronkan posisi visual UI tanpa memicu publikasi balik ke broker. |
| 3 | **Potensi Bentrokan Client ID & Topik di Broker Publik `broker.emqx.io`** | Karena `broker.emqx.io` digunakan bersama secara publik tanpa autentikasi, penggunaan Client ID generik menyebabkan koneksi MQTT saling memutus (*disconnect loop*). | Menggunakan Client ID unik berbasis NIM baik di sisi firmware (`ESP32-Wokwi-2410020118`) maupun Node-RED (`NodeRED-Challenge-2410020118`), serta mengisolasi seluruh topik di bawah namespace `iot/2410020118/...`. |
| 4 | **Jeda Koneksi Wi-Fi Simulator & Blokir Eksekusi Saat *Reconnect*** | Pemindaian seluruh kanal Wi-Fi secara *default* memperlambat waktu *boot* di Wokwi, dan pemakaian `delay()` pada pembacaan sensor membuat penerimaan perintah MQTT (`mqttClient.loop()`) menjadi tidak responsif. | Menentukan kanal `6` secara eksplisit pada `WiFi.begin("Wokwi-GUEST", "", 6)` serta menerapkan penjadwalan *non-blocking* berbasis `millis()` baik untuk siklus pembacaan suhu 5 detik maupun percobaan *auto-reconnect* MQTT. |
