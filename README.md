# Project PKI Kelompok 8 – Sistem Absensi RFID

Sistem absensi otomatis menggunakan RFID yang terhubung dengan ESP32 dan website. Mahasiswa cukup menempelkan kartu RFID pada alat pembaca untuk mencatat kehadiran. Data absensi akan dikirim ke laptop melalui Wi-Fi dan disimpan dalam database yang dapat diakses melalui website.

Panduan ini dibuat untuk pemula. Ikuti setiap langkah secara berurutan agar sistem dapat berjalan dengan baik.

---

# Daftar Isi

1. [Tentang Proyek](#1-tentang-proyek)
2. [Alat dan Bahan](#2-alat-dan-bahan)
3. [Struktur Folder](#3-struktur-folder)
4. [Persiapan dan Instalasi](#4-persiapan-dan-instalasi)
   - [Membuka CMD](#membuka-command-prompt-cmd)
   - [Install Python](#langkah-1-install-python)
   - [Install Library Python](#langkah-2-install-library-python)
   - [Persiapan Arduino IDE](#langkah-3-persiapan-arduino-ide)
   - [Menghubungkan Komponen](#langkah-4-menghubungkan-komponen)
   - [Membuat Database](#langkah-5-membuat-database-dan-kunci-keamanan)
   - [Menulis NIM ke Kartu RFID](#langkah-6-menulis-nim-ke-kartu-rfid)
   - [Menghubungkan ESP32 ke Laptop](#langkah-7-menghubungkan-esp32-ke-laptop)
   - [Menjalankan Website](#langkah-8-menjalankan-website)
   - [Upload Program Absensi](#langkah-9-upload-program-absensi)
   - [Melakukan Absensi](#langkah-10-melakukan-absensi)
5. [Cara Menggunakan Sistem](#5-cara-menggunakan-sistem)
6. [Panduan Penggunaan Website](#6-panduan-penggunaan-website)
7. [Arti Tampilan LCD dan Buzzer](#7-arti-tampilan-lcd-dan-buzzer)
8. [Masalah dan Solusi](#8-masalah-dan-solusi)
9. [Mengatur Ulang Sistem dan Data Mahasiswa](#9-mengatur-ulang-sistem-dan-data-mahasiswa)
10. [Menggunakan Arduino Uno (Opsional)](#10-menggunakan-arduino-uno-opsional)
11. [Keamanan Sistem](#11-keamanan-sistem)
12. [Daftar Istilah](#12-daftar-istilah)

---

# 1. Tentang Proyek

## Fungsi Sistem

Sistem ini memiliki beberapa fungsi utama:

- Setiap mahasiswa memiliki kartu RFID masing-masing.
- Mahasiswa cukup menempelkan kartu pada alat pembaca untuk melakukan absensi.
- LCD menampilkan nama mahasiswa dan kelas yang sedang diikuti.
- Buzzer berbunyi sebagai tanda kartu berhasil dibaca.
- Website menampilkan persentase kehadiran, waktu absensi, dan daftar kelas setiap mahasiswa.
- Mahasiswa dapat login ke website untuk melihat informasi pribadi dan riwayat kehadiran mereka sendiri.

## Tiga Bagian Utama Sistem

| Bagian | Komponen / Fungsi | Lokasi |
|---|---|---|
| Alat pembaca | ESP32, RFID Reader, LCD, dan Buzzer | Di meja |
| Website | Program `app.py` | Berjalan di laptop |
| Database | File `attendance.db` | Folder `server` |

## Cara Kerja Sistem

Berikut urutan proses ketika mahasiswa melakukan absensi:

1. Admin membuka website dan menekan tombol **Start session** untuk memulai sesi absensi kelas.
2. Mahasiswa menempelkan kartu RFID pada alat pembaca.
3. RFID Reader membaca NIM yang tersimpan di kartu.
4. ESP32 mengirimkan NIM ke laptop melalui Wi-Fi menggunakan enkripsi agar data tidak mudah dibaca atau diubah oleh pihak lain.
5. Laptop memeriksa beberapa hal:
   - Apakah mahasiswa terdaftar di database?
   - Apakah ada sesi kelas yang sedang berlangsung?
   - Apakah mahasiswa terdaftar pada kelas tersebut?
   - Apakah mahasiswa sudah melakukan absensi sebelumnya?
6. Jika semua pemeriksaan berhasil, data kehadiran disimpan ke database.
7. Laptop mengirimkan hasil pemeriksaan kembali ke ESP32.
8. LCD menampilkan hasil absensi mahasiswa.

## Data yang Disimpan pada Kartu

Kartu RFID hanya menyimpan NIM mahasiswa.

Contoh:

`235150300111001`

Informasi pribadi mahasiswa lainnya disimpan di database laptop, bukan di kartu RFID.

## Lima Mahasiswa untuk Simulasi

Seluruh data mahasiswa berikut merupakan data fiktif yang digunakan untuk demonstrasi sistem.

| Kartu | NIM | Nama | Mata Kuliah |
|---|---|---|---|
| 1 | 235150300111001 | Ayu Lestari Wulandari | Operating Systems, Linear Systems |
| 2 | 235150300111002 | Muhammad Rizky Pratama | Linear Systems, Digital Design |
| 3 | 235150300111003 | Siti Nurhaliza Putri | Semua mata kuliah |
| 4 | 235150300111004 | Bagus Aditya Nugroho | Operating Systems |
| 5 | 235150300111005 | Dewi Kartika Sari | Digital Design, Linear Systems |

---

# 2. Alat dan Bahan

## Hardware

Komponen yang diperlukan untuk membuat sistem ini:

- ESP32 beserta kabel USB.
- RFID Reader MFRC522.
- 5 kartu RFID MIFARE Classic.
- LCD 16x2 dengan modul I2C (4 pin: GND, VCC, SDA, SCL).
- Passive Buzzer.
- Kabel jumper.
- Breadboard.
- Laptop dengan koneksi Wi-Fi.

## Software

Semua software berikut dapat digunakan secara gratis:

- [Python](https://www.python.org/)
- [Arduino IDE](https://www.arduino.cc/)

## Koneksi Jaringan

Ada beberapa hal yang perlu diperhatikan:

- Laptop dan ESP32 harus terhubung ke jaringan Wi-Fi yang sama.
- ESP32 hanya mendukung jaringan Wi-Fi 2.4 GHz.
- Beberapa jaringan Wi-Fi kampus membatasi komunikasi antarperangkat.

Jika ESP32 tidak dapat terhubung ke laptop, gunakan hotspot HP untuk menghubungkan keduanya. Cara ini merupakan alternatif yang lebih mudah untuk pengujian.

---

# 3. Struktur Folder

Berikut susunan folder proyek yang harus dimiliki:

```text
rfid/
│
├── README.md
│
├── server/
│   ├── app.py
│   ├── setup_db.py
│   ├── schema.sql
│   ├── ascon.py
│   ├── templates/
│   ├── keys/
│   ├── attendance.db
│   └── credentials.txt
│
└── firmware/
    ├── card_writer/
    │   └── card_writer.ino
    │
    └── attendance_esp32/
        ├── attendance_esp32.ino
        ├── config.h
        ├── ascon128.h
        └── secrets.h
```

## Penjelasan File

| File / Folder | Fungsi |
|---|---|
| `README.md` | Panduan penggunaan proyek |
| `server/` | Menyimpan program website dan database |
| `app.py` | Program utama website |
| `setup_db.py` | Membuat database dan kunci keamanan |
| `schema.sql` | Mengatur struktur database |
| `ascon.py` | Program enkripsi pada sisi website |
| `templates/` | Menyimpan halaman website |
| `keys/` | Menyimpan kunci keamanan |
| `attendance.db` | Database yang menyimpan seluruh data |
| `credentials.txt` | Menyimpan informasi login |
| `firmware/` | Menyimpan program untuk ESP32 |
| `card_writer.ino` | Program untuk menulis NIM ke kartu RFID |
| `attendance_esp32.ino` | Program utama alat absensi |
| `config.h` | Pengaturan Wi-Fi dan alamat IP laptop |
| `ascon128.h` | Program enkripsi pada ESP32 |
| `secrets.h` | Kunci keamanan yang dibuat secara otomatis |

**Catatan:** File `issue_card.py` dan `write_cards.py` dari versi lama sudah tidak digunakan dan boleh dihapus.

---

# 4. Persiapan dan Instalasi

## Membuka Command Prompt (CMD)

CMD adalah jendela berwarna hitam yang digunakan untuk mengetik perintah dan menjalankan program.

Cara membukanya:

1. Buka folder `server` melalui File Explorer.
2. Klik kolom alamat folder di bagian atas.
3. Ketik `cmd`.
4. Tekan Enter.

Jendela CMD akan terbuka langsung di dalam folder tersebut.

Semua perintah yang diberikan pada panduan ini harus diketik di CMD, kemudian tekan Enter untuk menjalankannya.

**Catatan:** Contoh perintah menggunakan folder `Documents\rfid`. Jika lokasi folder proyek berbeda, gunakan lokasi folder milik sendiri.

## Langkah 1. Install Python

1. Buka [python.org](https://www.python.org/).
2. Download Python dan jalankan instalasinya.
3. Pada halaman pertama instalasi, centang pilihan **Add python.exe to PATH**.
4. Klik Install.

Untuk memastikan Python berhasil di-install, buka CMD dan ketik:

```bash
py --version
```

Jika berhasil, CMD akan menampilkan versi Python, misalnya:

```text
Python 3.12.x
```

## Langkah 2. Install Library Python

Library merupakan kumpulan kode tambahan yang dibutuhkan agar program dapat berjalan.

Buka CMD di folder `server`, lalu jalankan:

```bash
py -m pip install flask cryptography
```

Tunggu sampai proses instalasi selesai.

Jika berhasil, akan muncul tulisan `Successfully installed`.

Jika muncul tulisan `already satisfied`, berarti library tersebut sudah terpasang dan tidak perlu di-install ulang.

## Langkah 3. Persiapan Arduino IDE

1. Install [Arduino IDE](https://www.arduino.cc/).
2. Buka Arduino IDE.
3. Pilih **Tools > Board > Boards Manager**.
4. Cari `esp32`.
5. Install **esp32 by Espressif Systems**.
6. Buka Library Manager.
7. Install tiga library berikut:

   - **MFRC522**
   - **LiquidCrystal I2C**
   - **Crypto by Rhys Weatherley**

**Penting:** Pastikan library Crypto yang dipilih merupakan buatan Rhys Weatherley. Jangan menggunakan library `CryptoAES_CBC` karena merupakan library yang berbeda.

8. Hubungkan ESP32 ke laptop menggunakan kabel USB.
9. Pilih board **ESP32 Dev Module**.
10. Pilih COM Port yang sesuai dengan ESP32.

Jika board belum dipilih, proses upload dapat gagal dengan pesan:

`Missing FQBN`

## Langkah 4. Menghubungkan Komponen

Matikan atau cabut ESP32 dari sumber daya sebelum mulai memasang kabel.

### Wiring RFID Reader MFRC522

| Pin RFID Reader | Pin ESP32 |
|---|---|
| SDA (SS) | GPIO 5 |
| SCK | GPIO 18 |
| MOSI | GPIO 23 |
| MISO | GPIO 19 |
| RST | GPIO 27 |
| 3.3V | 3V3 |
| GND | GND |

### Wiring LCD 16x2 I2C

| Pin LCD | Pin ESP32 |
|---|---|
| SDA | GPIO 21 |
| SCL | GPIO 22 |
| VCC | 5V |
| GND | GND |

### Wiring Buzzer

| Pin Buzzer | Pin ESP32 |
|---|---|
| Positif (+) | GPIO 25 |
| Kaki lainnya | GND |

**PENTING:** RFID Reader MFRC522 harus menggunakan tegangan 3.3V. Jangan menghubungkannya ke 5V karena dapat merusak modul RFID.

### Jika LCD Tidak Menampilkan Tulisan

Jika LCD menyala tetapi tidak menampilkan tulisan:

1. Putar sekrup kecil di bagian belakang modul LCD untuk mengatur kontras.
2. Jika masih belum muncul, buka file `.ino`.
3. Cari bagian `#define LCD_ADDR`.
4. Ubah alamat `0x27` menjadi `0x3F`.

## Langkah 5. Membuat Database dan Kunci Keamanan

Buka CMD di dalam folder `server`, kemudian jalankan:

```bash
py setup_db.py
```

Jika muncul pesan:

`attendance.db already exists`

Artinya database sudah pernah dibuat sebelumnya.

Jika ingin membuat ulang database dari awal, gunakan:

```bash
py setup_db.py --reset
```

Jika berhasil, akan muncul tulisan:

`database created`

Setelah proses selesai, folder `server` akan memiliki:

- `attendance.db`
- Folder `keys/`
- `credentials.txt`

Buka file `credentials.txt` untuk melihat informasi login:

- Baris pertama berisi password admin.
- Baris lainnya berisi NIM mahasiswa beserta password masing-masing.

**Penting:** Proses ini juga akan membuat file `secrets.h` di folder `firmware/attendance_esp32/`.

Pastikan langkah ini selesai sebelum meng-upload program absensi ke ESP32 karena program tersebut membutuhkan file `secrets.h`.

## Langkah 6. Menulis NIM ke Kartu RFID

1. Buka file `firmware/card_writer/card_writer.ino` menggunakan Arduino IDE.
2. Klik **Upload**.
3. Buka Serial Monitor melalui ikon kaca pembesar di kanan atas.
4. Atur baud rate menjadi **115200**.
5. Atur line ending menjadi **Newline**.
6. Ketik angka `1`, lalu tekan Enter.
7. LCD akan menampilkan `Write to card:` beserta NIM yang akan ditulis.
8. Tempelkan kartu RFID nomor 1 ke reader.

Jika berhasil:

- Buzzer berbunyi.
- LCD menampilkan `Card written`.
- Serial Monitor menampilkan `DONE`.

Ulangi langkah yang sama dengan mengetik angka `2`, `3`, `4`, dan `5` untuk kartu lainnya.

Beri label pada setiap kartu agar tidak tertukar.

### Mengecek NIM yang Tersimpan

Jika ingin memeriksa NIM yang tersimpan di kartu:

1. Upload kembali program `card_writer.ino`.
2. Jangan mengetik apa pun di Serial Monitor.
3. Tempelkan kartu RFID pada reader.
4. LCD akan menampilkan NIM yang tersimpan di kartu tersebut.

## Langkah 7. Menghubungkan ESP32 ke Laptop

1. Hubungkan laptop ke jaringan Wi-Fi yang sama dengan ESP32.
2. Buka CMD.
3. Ketik perintah:

```bash
ipconfig
```

4. Cari bagian Wi-Fi dan temukan tulisan **IPv4 Address**.

Contoh:

```text
192.168.43.5
```

Catat alamat tersebut karena akan digunakan untuk menghubungkan ESP32 dengan laptop.

5. Buka file `firmware/attendance_esp32/config.h` menggunakan Arduino IDE atau Notepad.

6. Cari dan ubah empat baris berikut:

```cpp
#define WIFI_SSID   "nama Wi-Fi"
#define WIFI_PASS   "password Wi-Fi"
#define SERVER_URL  "http://192.168.43.5:5000/api/tap"
#define DEVICE_ID   "ESP32-01"
```

Ganti informasi tersebut sesuai jaringan yang digunakan:

- `WIFI_SSID`: Nama jaringan Wi-Fi.
- `WIFI_PASS`: Password Wi-Fi.
- `SERVER_URL`: Alamat IP laptop.
- `DEVICE_ID`: Identitas ESP32.

Ganti `192.168.43.5` dengan IPv4 Address laptop milik sendiri.

Jangan menghapus bagian `:5000/api/tap` dan jangan menghapus tanda kutip.

7. Ubah pengaturan jaringan Wi-Fi Windows menjadi **Private**.

Caranya:

Settings > Network & Internet > Wi-Fi > Pilih jaringan yang digunakan > Network profile type > Private.

Pengaturan ini diperlukan karena Windows dapat membatasi koneksi dari perangkat lain jika jaringan diatur sebagai Public.

8. Jika ESP32 masih tidak dapat terhubung, buka CMD sebagai Administrator dan jalankan:

```bash
netsh advfirewall firewall add rule name="Flask 5000" dir=in action=allow protocol=TCP localport=5000
```

Perintah tersebut digunakan untuk mengizinkan koneksi masuk melalui port 5000 pada firewall Windows.

**Catatan:** Alamat IP laptop dapat berubah ketika berpindah jaringan Wi-Fi. Jika alamatnya berubah, ulangi pengaturan IP pada `config.h` dan upload kembali program absensi ke ESP32.

## Langkah 8. Menjalankan Website

Buka CMD di folder `server`, lalu jalankan:

```bash
py app.py
```

Jika berhasil, akan muncul alamat seperti:

```text
Running on http://127.0.0.1:5000
```

**Jangan tutup jendela CMD tersebut!**

Website akan berhenti berjalan jika jendela CMD ditutup.

Selanjutnya:

1. Buka browser.
2. Masukkan alamat:

   `http://localhost:5000`

3. Login menggunakan:
   - Username: `admin`
   - Password: Password admin dari file `credentials.txt`.

## Langkah 9. Upload Program Absensi

1. Buka file `firmware/attendance_esp32/attendance_esp32.ino` di Arduino IDE.
2. Klik Upload.
3. Buka Serial Monitor.
4. Atur baud rate menjadi **115200**.

Jika berhasil, Serial Monitor akan menampilkan:

```text
WiFi OK, ESP32 IP: ...
```

LCD akan menampilkan:

```text
Tap your card
WiFi OK
```

Buzzer akan berbunyi satu kali.

**Perlu diingat:** ESP32 hanya dapat menjalankan satu program dalam satu waktu.

Jika ingin menulis kartu lagi, upload `card_writer.ino`. Setelah selesai, upload kembali `attendance_esp32.ino` agar ESP32 dapat digunakan untuk absensi.

## Langkah 10. Melakukan Absensi

1. Buka dashboard website.
2. Pilih kelas yang ingin dimulai.
3. Tekan tombol **Start session**.
4. Tempelkan kartu RFID mahasiswa pada reader.
5. LCD akan menampilkan nama mahasiswa dan kelasnya.
6. Jika berhasil, LCD menampilkan `Present` beserta waktu absensi.
7. Periksa dashboard website. Data absensi akan muncul di bagian **Latest taps**.

Sistem absensi sudah siap digunakan!

---

# 5. Cara Menggunakan Sistem

Setelah seluruh instalasi dan pengaturan selesai, kamu tidak perlu mengulangi semua langkah dari awal setiap kali ingin menggunakan sistem.

Cukup lakukan langkah berikut:

1. Hubungkan ESP32 ke sumber daya. ESP32 akan otomatis mencoba terhubung ke Wi-Fi.
2. Pastikan laptop terhubung ke Wi-Fi yang sama.
3. Buka CMD di folder `server`.
4. Jalankan website:

```bash
py app.py
```

5. Buka browser dan kunjungi:

   `http://localhost:5000`

6. Login sebagai admin.
7. Pilih kelas dan tekan **Start session**.
8. Mahasiswa mulai menempelkan kartu RFID.
9. Setelah kelas selesai, tekan **End session**.

Jika jaringan Wi-Fi berubah, periksa kembali alamat IP laptop pada file `config.h`.

---

# 6. Panduan Penggunaan Website

## Admin

Admin menggunakan username `admin`.

Berikut fungsi halaman yang tersedia:

| Halaman | Fungsi |
|---|---|
| Dashboard | Memulai atau mengakhiri sesi kelas, melihat rata-rata kehadiran, dan melihat absensi terbaru |
| Students | Melihat daftar mahasiswa, kelas yang diikuti, dan persentase kehadiran |
| Halaman Mahasiswa | Melihat informasi pribadi, riwayat absensi, dan mengatur kelas mahasiswa |
| Tap Log | Melihat seluruh riwayat tap kartu beserta waktu, mahasiswa, kelas, dan hasilnya |

### Pengaturan Sesi Kelas

Hanya satu sesi kelas yang dapat berlangsung dalam satu waktu.

Jika admin memulai sesi kelas baru, sesi sebelumnya akan otomatis ditutup.

Absensi hanya akan dihitung jika:

- Ada sesi kelas yang sedang berlangsung.
- Mahasiswa terdaftar pada kelas yang sedang dibuka.

### Perhitungan Persentase Kehadiran

Persentase kehadiran dihitung menggunakan rumus:

**Persentase Kehadiran = (Jumlah Sesi yang Dihadiri / Jumlah Seluruh Sesi yang Diselenggarakan) × 100%**

## Mahasiswa

Mahasiswa dapat login menggunakan:

- Username: NIM mahasiswa.
- Password: Password yang terdapat di `credentials.txt`.

Mahasiswa hanya dapat melihat halaman dan informasi miliknya sendiri. Mereka tidak dapat membuka halaman mahasiswa lain.

## Tombol Forget Card

Tombol **Forget Card** tersedia di halaman mahasiswa dan hanya dapat digunakan oleh admin.

Fungsinya untuk mengganti kartu RFID mahasiswa.

Jika mahasiswa mendapatkan kartu baru:

1. Admin membuka halaman mahasiswa tersebut.
2. Tekan tombol **Forget Card**.
3. Tempelkan kartu baru pada reader.
4. Kartu pertama yang ditempelkan setelah proses tersebut akan didaftarkan sebagai kartu baru mahasiswa.

---

# 7. Arti Tampilan LCD dan Buzzer

## Tampilan LCD

| Tampilan LCD | Arti |
|---|---|
| Tap your card / WiFi OK | Alat siap digunakan |
| Tap your card / WiFi lost! | ESP32 kehilangan koneksi Wi-Fi dan akan mencoba terhubung kembali |
| Nama / Kelas, lalu Present / Waktu | Absensi berhasil disimpan |
| Already tapped | Mahasiswa sudah melakukan absensi pada sesi tersebut |
| No class session is open | Belum ada sesi kelas yang dibuka oleh admin |
| Not enrolled in (class) | Mahasiswa tidak terdaftar pada kelas yang sedang berlangsung |
| Unknown student ID | NIM pada kartu tidak ditemukan di database |
| Card not valid for this ID | NIM tersebut sudah terhubung dengan kartu lain |
| Card has no ID or read error | Kartu kosong atau gagal dibaca |
| Unsupported card | Jenis kartu tidak didukung |
| Server error / Try again | Reader gagal menghubungi laptop |

## Bunyi Buzzer

| Bunyi | Arti |
|---|---|
| Satu bunyi pendek dan tinggi | Absensi berhasil |
| Dua bunyi pendek | Mahasiswa sudah melakukan absensi |
| Satu bunyi panjang dan rendah | Terjadi kesalahan, periksa tampilan LCD |

---

# 8. Masalah dan Solusi

Berikut beberapa masalah yang mungkin muncul selama proses instalasi dan penggunaan sistem.

| Masalah | Solusi |
|---|---|
| `py is not recognized` | Python belum terpasang atau belum ditambahkan ke PATH. Install ulang Python dan centang Add to PATH. Setelah itu, buka CMD baru. |
| `No module named flask` | Jalankan `py -m pip install flask cryptography`. |
| `Missing FQBN` | Pilih board ESP32 Dev Module dan COM Port yang sesuai. |
| `Ed25519.h: No such file` | Install library Crypto by Rhys Weatherley. Hapus CryptoAES_CBC jika terpasang, lalu restart Arduino IDE. |
| `secrets.h: No such file` | Jalankan `py setup_db.py` terlebih dahulu (Langkah 5). |
| COM Port tidak muncul | Coba kabel USB lain karena beberapa kabel hanya bisa digunakan untuk mengisi daya. Install driver CP210x atau CH340 jika diperlukan. |
| Serial Monitor menampilkan karakter aneh | Atur baud rate menjadi 115200. |
| LCD kosong | Atur se
