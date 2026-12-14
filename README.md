# Sistem Presensi RFID (ESP32 + Website Lokal)

Panduan ini menjelaskan prosedur pemasangan dan pengujian sistem presensi RFID berbasis ESP32, dengan pengamanan data menggunakan ASCON-128 dan EdDSA (Ed25519).

## 1. Gambaran Sistem

Kartu RFID hanya menyimpan ID mahasiswa. ESP32 membaca ID tersebut, mengenkripsinya, lalu mengirimkannya ke server Flask di laptop melalui Wi-Fi. Server memverifikasi pesan, mencatat presensi pada SQLite, dan mengirim balasan terenkripsi yang ditandatangani.

| Tujuan keamanan | Mekanisme |
|---|---|
| Kerahasiaan | Enkripsi ASCON-128 |
| Keutuhan | Tag autentikasi ASCON-128 dan nonce sekali pakai (anti-replay) |
| Keaslian | Tanda tangan EdDSA (Ed25519) pada balasan server |

Seluruh data mahasiswa pada proyek ini bersifat fiktif.

## 2. Prasyarat

- **Perangkat keras:** ESP32, MFRC522, LCD 16x2 I2C, buzzer pasif, kabel jumper, breadboard, 5 kartu MIFARE Classic.
- **Perangkat lunak:** Python dan Arduino IDE (Windows).
- **Jaringan:** Wi-Fi 2,4 GHz yang sama untuk laptop dan ESP32. Gunakan hotspot HP jika Wi-Fi kampus memblokir komunikasi antarperangkat.

## 3. Instalasi

1. Pasang Python dengan opsi **Add python.exe to PATH**.
2. Jalankan:
   ```
   py -m pip install flask cryptography
   ```
3. Pada Arduino IDE, pasang board **esp32 by Espressif Systems** dan pustaka **MFRC522**, **LiquidCrystal I2C**, serta **Crypto** (Rhys Weatherley, bukan CryptoAES_CBC).
4. Pilih board **ESP32 Dev Module** dan port COM yang sesuai.

## 4. Pengkabelan

Lepas ESP32 dari USB saat merangkai.

| Komponen | Pin | ESP32 |
|---|---|---|
| MFRC522 | SDA / SCK / MOSI / MISO / RST | GPIO 5 / 18 / 23 / 19 / 27 |
| MFRC522 | 3.3V / GND | 3V3 (bukan 5V) / GND |
| LCD | SDA / SCL | GPIO 21 / 22 |
| LCD | VCC / GND | 5V / GND |
| Buzzer | + / lainnya | GPIO 25 / GND |

Jika LCD menyala tanpa teks, atur kontras atau ubah `0x27` menjadi `0x3F` pada `LCD_ADDR`.

## 5. Konfigurasi dan Eksekusi

1. **Inisialisasi.** Di folder `server`, jalankan `py setup_db.py`. Proses ini membuat database, kunci, dan `credentials.txt`. Lakukan sebelum mengunggah firmware presensi.
2. **Penulisan kartu.** Unggah `firmware/card_writer/card_writer.ino`, buka Serial Monitor (115200 baud, Newline), ketik `1` hingga `5`, lalu tap kartu satu per satu.
3. **Konfigurasi jaringan.** Periksa IP laptop dengan `ipconfig`. Pada `firmware/attendance_esp32/config.h`, isi `WIFI_SSID`, `WIFI_PASS`, dan `SERVER_URL`:
   ```
   #define SERVER_URL "http://192.168.43.5:5000/api/tap"
   ```
   Atur profil jaringan Windows ke **Private**. Tambahkan aturan firewall untuk port 5000 bila perlu:
   ```
   netsh advfirewall firewall add rule name="Flask 5000" dir=in action=allow protocol=TCP localport=5000
   ```
4. **Server.** Di folder `server`, jalankan `py app.py` dan biarkan jendelanya terbuka. Akses `http://localhost:5000` dengan akun `admin` (sandi pada `credentials.txt`).
5. **Firmware.** Unggah `firmware/attendance_esp32/attendance_esp32.ino`. Layar harus menampilkan "Tap your card / WiFi OK".

## 6. Prosedur Pengujian

### 6.1 Pengujian Fungsional

| Skenario | Hasil yang diharapkan |
|---|---|
| Start session lalu tap kartu terdaftar | LCD: nama, kelas, "Present"; satu bunyi pendek |
| Tap ulang pada sesi yang sama | "Already tapped"; dua bunyi pendek |
| Tap tanpa sesi aktif | "No class session is open" |
| Tap mahasiswa tidak terdaftar di kelas | "Not enrolled in (kelas)" |
| Login sebagai mahasiswa (NIM dan sandi) | Hanya data milik sendiri yang dapat diakses |

Hasil presensi dapat diverifikasi pada dashboard (Latest taps) dan halaman Tap log.

### 6.2 Pengujian Keamanan

Saat `py app.py` berjalan, buka cmd kedua di folder `server`, lalu jalankan:

```
py demo_serangan.py
```

| Percobaan | Respons | Keterangan |
|---|---|---|
| Pesan asli | 200 | Diterima |
| Pesan yang sama dikirim ulang | 409 | Nonce sudah dipakai (replay ditolak) |
| 1 bit ciphertext diubah | 403 | Tag tidak cocok (manipulasi ditolak) |

Skrip memakai ID palsu `DEMO000`, sehingga data presensi tidak berubah.

Log pada Serial Monitor (115200 baud) menunjukkan:

- `[C]` kerahasiaan: plaintext, nonce, ciphertext
- `[I]` keutuhan: tag VALID
- `[A]` keaslian: tanda tangan VALID

Log sisi server berawalan `[SERVER]` pada jendela `py app.py`.

## 7. Pemecahan Masalah

| Gejala | Tindakan |
|---|---|
| `py` tidak dikenali | Pasang ulang Python dengan opsi PATH, lalu buka cmd baru |
| "Missing FQBN" | Pilih board ESP32 Dev Module dan port |
| `Ed25519.h: No such file` | Pasang pustaka Crypto (Rhys Weatherley), lalu mulai ulang Arduino IDE |
| `secrets.h: No such file` | Jalankan `py setup_db.py` |
| `MFRC522 version: 0x00` atau `0xFF` | Periksa kabel dan pastikan catu 3.3V |
| "Server error" pada pembaca | Periksa log `POST /api/tap`; verifikasi IP di `config.h`, profil jaringan Private, firewall, dan segmen Wi-Fi yang sama |
| Respons 403 berulang | Jalankan `py setup_db.py --reset`, lalu unggah ulang firmware |

Untuk mengulang dari awal, hentikan server (Ctrl+C) lalu jalankan `py setup_db.py --reset`.

## 8. Batasan Sistem

- Kartu hanya menyimpan ID biasa sehingga dapat disalin. Deteksi bergantung pada pencocokan UID, dan kartu yang menyalin UID dapat lolos.
- Website memakai HTTP di jaringan lokal. Pesan ESP32 tetap terenkripsi dan terautentikasi, tetapi HTTPS disarankan untuk penggunaan nyata.
- EdDSA hanya melindungi arah server ke ESP32. Arah sebaliknya dijamin oleh tag ASCON.
- ASCON-128 (v1.2) diimplementasikan sendiri dan lolos known-answer test resmi. Untuk produksi, gunakan pustaka yang telah diaudit.

## 9. Catatan Keamanan

- Jangan membagikan `server/keys`, `credentials.txt`, dan `secrets.h`.
- Lakukan pengujian hanya pada jaringan dan perangkat milik sendiri.

## 10. Umpan Balik

Laporkan temuan beserta tampilan LCD, log Serial Monitor, dan baris `[SERVER]` yang relevan agar penelusuran lebih mudah.
