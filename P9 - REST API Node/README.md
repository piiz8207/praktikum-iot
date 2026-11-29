# Tugas Praktek 9 - Sistem Monitoring & Kontrol IoT Berbasis REST API Node-RED

Proyek praktikum mata kuliah **Pemrograman Internet of Things (SIF1502) - Pertemuan 9** yang mengimplementasikan arsitektur **REST API, WebSocket, SQLite, dan MQTT** menggunakan **Node-RED** sebagai *middleware* antara simulator perangkat IoT Python (`simulasi_esp32.py`) dan antarmuka *web dashboard* kustom (`http://localhost:1880/dashboard`).

---

## Struktur File Proyek

```text
P9 - REST API Node/
├── simulasi_esp32.py      # Simulator perangkat IoT ESP32 berbasis Python (MQTT Publisher & Subscriber)
├── flows.json             # Konfigurasi flow Node-RED (REST API, WebSocket, SQLite, MQTT, Web Server)
├── dashboard.html         # Halaman web dashboard kustom (HTML/CSS/JS + Chart.js)
├── screenshots/           # Dokumentasi hasil pengujian sistem
│   ├── dashboard-1.png    # Tampilan kartu sensor, status WebSocket, dan grafik Chart.js
│   ├── dashboard-2.png    # Tampilan kontrol lampu, threshold suhu, dan tabel riwayat SQLite
│   └── dashboard-3.png    # Tampilan log aktivitas dan peringatan batas suhu
└── README.md              # Dokumentasi arsitektur, topik MQTT, endpoint API, dan panduan pengujian
```

---

## Arsitektur & Diagram Alur Komunikasi

Sistem memisahkan lapisan perangkat IoT, broker MQTT, *backend* Node-RED, dan antarmuka web pengguna dengan alur komunikasi dua arah (*uplink* monitoring real-time via WebSocket dan *downlink* kontrol perangkat via REST API):

```mermaid
flowchart LR
    subgraph DEV["Lapisan Perangkat IoT (simulasi_esp32.py)"]
        SENS["Sensor DHT11/DHT22<br/>Suhu & Kelembapan (3 Detik)"]
        ACT["Aktuator Lampu & Notifikasi"]
    end

    subgraph BRK["Lapisan Broker MQTT"]
        MOSQ["Eclipse Mosquitto<br/>localhost:1883"]
    end

    subgraph NR["Lapisan Backend (Node-RED)"]
        PROC["Proses Sensor & Threshold<br/>(Default Max: 30 °C)"]
        DB[("Database SQLite<br/>iot.db")]
        WS["WebSocket Server<br/>/ws/sensor"]
        API["REST API Router<br/>Auth: X-API-Key"]
        WEB["Static Web Server<br/>GET /dashboard"]
    end

    subgraph UI["Lapisan Antarmuka (dashboard.html)"]
        VIEW["Kartu Sensor, Chart.js & Tabel"]
        CTRL["Tombol Kontrol & Input Threshold"]
    end

    SENS -- "Publish: iot/sensor" --> MOSQ
    MOSQ --> PROC
    PROC -- "INSERT" --> DB
    PROC -- "Broadcast Real-Time" --> WS
    PROC -. "Alert > 30 °C: iot/notifikasi" .-> MOSQ
    MOSQ -. "Terima Peringatan" .-> ACT

    WS -- "Push Data" --> VIEW
    WEB -- "Serve HTML" --> VIEW
    CTRL -- "POST /api/kontrol & PUT /api/threshold" --> API
    DB -- "SELECT 50 Terakhir" --> API
    API -- "Publish: iot/kontrol" --> MOSQ
    MOSQ -- "Perintah Aktuator" --> ACT
```

---

## Fitur Utama & Pengembangan

Selain fungsionalitas dasar praktikum, sistem ini mengimplementasikan seluruh **5 fitur pengembangan**:

1. **Endpoint Threshold & Notifikasi Otomatis (`/api/threshold`):** Mendukung metode `GET` dan `PUT` untuk mengubah batas maksimal suhu secara dinamis serta mengirim peringatan otomatis ke topik MQTT `iot/notifikasi` apabila suhu melebihi batas.
2. **Grafik Real-time (`Chart.js`):** Visualisasi fluktuasi suhu (`°C`) dan kelembapan (`%`) secara langsung pada halaman *dashboard*.
3. **Autentikasi API Key (`X-API-Key`):** Setiap permintaan ke *endpoint* `/api/*` divalidasi menggunakan *header* `X-API-Key` untuk mencegah akses tidak sah.
4. **Komunikasi Real-time dengan WebSocket (`/ws/sensor`):** Pembaruan kartu sensor, grafik, dan tabel riwayat dilakukan secara instan melalui jalur WebSocket dengan mekanisme *fallback polling* otomatis setiap 3 detik jika koneksi terputus.
5. **Penyimpanan Riwayat ke Database (`SQLite`):** Seluruh data sensor yang masuk disimpan secara persisten ke dalam berkas basis data lokal `iot.db`.

---

## Daftar Topik MQTT & Endpoint REST API

### 1. Daftar Topik MQTT

| Topik MQTT | Arah Komunikasi | Format Payload | Deskripsi Fungsi |
| :--- | :--- | :--- | :--- |
| `iot/sensor` | **Uplink** (Device -> Node-RED) | JSON (`{"suhu": 28.5, "kelembaban": 65.0, "timestamp": "..."}`) | Mengirim data pembacaan suhu dan kelembapan setiap **3 detik**. |
| `iot/kontrol` | **Downlink** (Node-RED -> Device) | JSON (`{"device": "lamp", "action": "on"}`) | Mengirim perintah nyala/mati lampu dari tombol kontrol *dashboard*. |
| `iot/notifikasi` | **Alert** (Node-RED -> Device) | JSON (`{"pesan": "Suhu ... melewati batas 30", ...}`) | Mengirim peringatan otomatis saat suhu melebihi nilai *threshold*. |

### 2. Daftar Endpoint REST API

Seluruh *endpoint* `/api/*` wajib menyertakan *header* autentikasi `X-API-Key: iot-kampus-123`.

| Method | Endpoint | Auth (`X-API-Key`) | Deskripsi Fungsi |
| :--- | :--- | :---: | :--- |
| `GET` | `/dashboard` | Tidak | Menyajikan halaman antarmuka `dashboard.html` pada *origin* yang sama. |
| `GET` | `/api/suhu` | Ya | Mengambil data pembacaan sensor terbaru beserta nilai *threshold* aktif. |
| `GET` | `/api/history` | Ya | Mengambil 50 riwayat data sensor terakhir dari database SQLite (`iot.db`). |
| `POST` | `/api/kontrol` | Ya | Mengirim perintah kontrol perangkat (`device` dan `action`) ke topik `iot/kontrol`. |
| `GET` | `/api/threshold` | Ya | Mengambil nilai batas suhu (*threshold*) yang sedang aktif. |
| `PUT` | `/api/threshold` | Ya | Memperbarui nilai batas suhu maksimal (body JSON: `{"max": 32.5}`). |

---

## Panduan Instalasi & Pengujian 3 Lapisan

### Lapisan 1: Broker MQTT (Eclipse Mosquitto Lokal)

1. Pastikan **Eclipse Mosquitto** sudah terinstal dan berjalan pada `localhost` port `1883`.
2. Jika dijalankan secara manual melalui terminal:
   ```bash
   mosquitto -v
   ```

---

### Lapisan 2: Simulator Perangkat IoT Python (`simulasi_esp32.py`)

1. Pastikan **Python 3** sudah terinstal beserta pustaka `paho-mqtt`:
   ```bash
   pip install paho-mqtt
   ```
2. Masuk ke folder `P9 - REST API Node` dan jalankan simulator:
   ```bash
   cd "P9 - REST API Node"
   python simulasi_esp32.py
   ```
3. Pastikan terminal menampilkan proses publikasi data ke `iot/sensor` setiap 3 detik serta siap menerima pesan masuk dari `iot/kontrol` dan `iot/notifikasi`.

---

### Lapisan 3: Node-RED Backend & Web Dashboard (`http://localhost:1880/dashboard`)

1. Jalankan **Node-RED** melalui terminal:
   ```bash
   node-red
   ```
2. Buka editor Node-RED di peramban pada alamat `http://localhost:1880`.
3. **Instal Palet SQLite** (jika belum terpasang):
   - Buka menu pojok kanan atas -> **Manage palette** -> tab **Install**.
   - Cari **`node-red-node-sqlite`** lalu klik **Install**.
4. **Import & Konfigurasi Flow**:
   - Buka menu pojok kanan atas -> **Import** -> pilih file `flows.json` dari folder `P9 - REST API Node/`.
   - Klik dua kali pada node **`Baca dashboard.html`**, pastikan kolom **Filename** mengarah ke lokasi subfolder yang baru (`E:\Portfolio\praktikum_iot\P9 - REST API Node\dashboard.html`), lalu klik **Done**.
   - Klik tombol **Deploy** hingga seluruh node MQTT berstatus **`connected`**.
5. **Buka & Uji Antarmuka Web Dashboard**:
   - Buka alamat **`http://localhost:1880/dashboard`** di peramban.
   - **Uji Monitoring Real-time:** Pastikan lencana status sensor berubah menjadi **`ONLINE`**, koneksi menunjukkan **`WEBSOCKET`**, dan grafik bergerak setiap 3 detik.
   - **Uji Kontrol Perangkat:** Klik tombol **Nyalakan Lampu** dan **Matikan Lampu**, pastikan lencana **Status Lampu** berubah menjadi **`MENYALA`** / **`MATI`** serta perintah diterima di terminal Python.
   - **Uji Threshold & Riwayat:** Ubah nilai batas suhu lalu klik **Simpan Batas**, kemudian periksa tabel **10 Data Sensor Terakhir** dan kotak **Log Aktivitas**.

*(Opsional - Pengujian Cepat via CLI)*:
```bash
# Memantau seluruh topik MQTT
mosquitto_sub -h localhost -p 1883 -t "iot/#" -v

# Menguji endpoint GET /api/suhu dengan API Key
curl -H "X-API-Key: iot-kampus-123" http://localhost:1880/api/suhu
```

---

## Dokumentasi Hasil Pengujian (Screenshot)

### 1. Monitoring Real-time (WebSocket & Chart.js)
![Dashboard Sensor dan Grafik](screenshots/dashboard-1.png)
*Keterangan: Tampilan kartu pembacaan suhu dan kelembapan berstatus ONLINE dengan koneksi WEBSOCKET serta grafik fluktuasi data secara real-time.*

### 2. Kontrol Perangkat, Threshold Suhu, dan Riwayat SQLite
![Kontrol Perangkat dan Riwayat](screenshots/dashboard-2.png)
*Keterangan: Tampilan tombol kontrol aktuator beserta indikator status lampu, pengaturan batas suhu (threshold), dan tabel 10 data terakhir dari SQLite.*

### 3. Log Aktivitas dan Peringatan Batas Suhu
![Log Aktivitas Notifikasi](screenshots/dashboard-3.png)
*Keterangan: Tampilan log aktivitas sistem yang mencatat peringatan otomatis setiap kali suhu melebihi batas maksimal.*