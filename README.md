# Sistem Presensi RFID (ESP32 + Website Lokal)

Tap kartu, langsung tercatat hadir. Alat pembaca kecil (ESP32) membaca kartu, sebuah website di laptop menyimpan datanya, dan dosen atau mahasiswa bisa melihat hasilnya di browser. Data yang dikirim lewat Wi-Fi diamankan dengan algoritma **ASCON-128** dan **EdDSA (Ed25519)**.

**Ringkasan 30 detik:** kartu hanya menyimpan nomor ID mahasiswa. Saat kartu di-tap, ESP32 membaca ID itu, mengacaknya (enkripsi) lalu mengirimnya lewat Wi-Fi ke laptop. Laptop memeriksa keaslian pesan, mencatat kehadiran di database, lalu membalas dengan jawaban yang diacak dan ditandatangani. ESP32 memeriksa tanda tangan itu sebelum menampilkan nama di layar.

---

## 0. README ini untuk siapa?

| Kamu ingin... | Baca bagian |
|---|---|
| Menjalankan sistemnya dari nol | 4, 5, 6, 7, 8, 10 |
| Memahami cara kerjanya (misalnya untuk menulis laporan) | 1, 2, 3, 12, 14, 17 |
| Mengisi dan melengkapi laporan | 13 (peta ke template laporan) |
| Mencoba tanpa alat (simulasi) | 15 |

**Untuk teman yang belum paham sama sekali:** baca bagian 1, lalu 2, lalu 12, lalu 14. Setelah itu bagian 13 akan jauh lebih mudah.

---

## 1. Sistem ini apa?

**Fungsinya**

- Setiap mahasiswa punya kartu. Kartu di-tap ke alat pembaca, dan mahasiswa tercatat **hadir** di kelas yang sedang dibuka.
- Layar kecil di alat menampilkan nama dan kelas, dan buzzer berbunyi.
- Website menampilkan persentase kehadiran, jam setiap tap, dan kelas tiap mahasiswa.
- Mahasiswa bisa login dan hanya melihat datanya sendiri (nama, tanggal lahir, NIM, alamat, kelas, biodata).

**Tiga bagian utama**

| Bagian | Isinya | Ada di mana |
|---|---|---|
| Alat pembaca | ESP32 + pembaca kartu MFRC522 + layar LCD + buzzer | Di meja |
| Website | Program Python bernama `app.py` (memakai Flask) | Berjalan di laptop |
| Database | Satu file bernama `attendance.db` (memakai SQLite) | Di folder `server` |

**Apa isi kartunya?** Hanya nomor ID mahasiswa, misalnya `235150300111001`. Data pribadi (alamat, tanggal lahir, dan lain-lain) disimpan di database di laptop, **bukan** di kartu. Ini lebih aman dan lebih mudah diubah.

**Kelima mahasiswa demo** (semuanya fiktif)

| Kartu | NIM | Nama | Kelas |
|---|---|---|---|
| 1 | 235150300111001 | Ayu Lestari Wulandari | Operating Systems, Linear Systems |
| 2 | 235150300111002 | Muhammad Rizky Pratama | Linear Systems, Digital Design |
| 3 | 235150300111003 | Siti Nurhaliza Putri | ketiganya |
| 4 | 235150300111004 | Bagus Aditya Nugroho | Operating Systems |
| 5 | 235150300111005 | Dewi Kartika Sari | Digital Design, Linear Systems |

Ada 3 kelas (Operating Systems, Linear Systems, Digital Design). Admin bisa mengatur kelas mana saja yang diambil tiap mahasiswa.

---

## 2. Cara kerja: apa yang terjadi saat kartu di-tap

```
 KARTU RFID        ALAT PEMBACA (ESP32)                      LAPTOP (website + database)

 [ ID mhs ] --tap--> 1. baca ID dari kartu
                     2. acak pesan (ASCON)  ----- Wi-Fi ----> 3. cek tag + nonce
                                                              4. cek data di SQLite
                     6. cek tag + tanda tangan <---- Wi-Fi --- 5. balas (diacak + ditandatangani)
                     7. tampil di LCD + buzzer
```

**Langkah demi langkah**

1. Admin membuka website dan menekan **Start session** untuk satu kelas.
2. Mahasiswa men-tap kartu.
3. ESP32 membaca **UID** kartu (nomor pabrik kartu) dan **ID mahasiswa** yang tertulis di blok 4 kartu.
4. ESP32 menyusun pesan: `T|ID mahasiswa|UID|penanda waktu`.
5. ESP32 mengacak pesan itu dengan **ASCON-128** memakai kunci rahasia dan angka acak sekali pakai (**nonce**). Hasilnya: **ciphertext** (teks acak) ditambah **tag** (segel keutuhan).
6. Paket dikirim ke laptop lewat Wi-Fi (HTTP POST ke alamat `/api/tap`).
7. Laptop memeriksa tag. Jika pesan diubah sedikit saja, laptop menolaknya. Laptop juga memeriksa nonce: jika pernah dipakai, pesan ditolak (anti pesan rekaman).
8. Laptop memeriksa data: apakah mahasiswa ada, kartunya cocok, ada sesi yang terbuka, mahasiswa terdaftar di kelas itu, dan apakah sudah tap sebelumnya. Hasilnya dicatat di database.
9. Laptop membalas dengan hasilnya. Balasan **diacak (ASCON)** dan **ditandatangani (EdDSA)** dengan kunci privat yang hanya ada di laptop.
10. ESP32 memeriksa tag dan tanda tangan balasan. Jika keduanya valid, hasilnya ditampilkan di LCD dan buzzer berbunyi.

**Hasil yang mungkin dari laptop**

| Kode | Arti | Tampil di LCD |
|---|---|---|
| OK | Presensi tercatat | Nama + kelas, lalu "Present" + jam |
| DUP | Sudah tap di sesi ini | Already tapped |
| NOSESS | Belum ada sesi yang dibuka | No class session is open |
| NOENR | Mahasiswa tidak terdaftar di kelas itu | Not enrolled in (kelas) |
| UNK | ID tidak ada di database | Unknown student ID |
| UID | ID sama tetapi kartunya berbeda (kartu salinan) | Card not valid for this ID |

**Contoh isi paket (nilai asli akan berbeda di setiap tap):**

- Pesan sebelum diacak: `T|235150300111001|A1B2C3D4|4699`
- Permintaan yang dikirim: `ESP32-01.` + nonce (32 karakter heksadesimal) + `.` + ciphertext dan tag (heksadesimal)
- Balasan sebelum diacak: `OK|Ayu Lestari Wulandar|Operating System|10:08:38`
- Balasan yang dikirim: nonce balasan + `.` + ciphertext dan tag + `.` + tanda tangan (128 karakter heksadesimal)

ESP32 tidak punya jam, jadi **laptop yang mencatat waktu** tap. Angka terakhir pada pesan hanyalah penghitung waktu nyala ESP32 agar tiap pesan unik.

---

## 3. Isi sistem: file, folder, dan database

**Struktur folder**

```
rfid/
  README.md                  <- panduan ini
  server/                    <- website dan database (berjalan di laptop)
    app.py                      program website + penerima data dari ESP32
    setup_db.py                 membuat kunci, database, dan data demo (dijalankan sekali)
    schema.sql                  bentuk tabel database
    ascon.py                    ASCON-128 versi Python (dipakai server)
    demo_serangan.py            demo untuk membuktikan Integrity dan anti-replay (bagian 9)
    templates/                  halaman-halaman website (HTML)
    keys/                       dibuat oleh setup_db.py (RAHASIA)
    attendance.db               dibuat oleh setup_db.py (semua data)
    credentials.txt             dibuat oleh setup_db.py (login)
  firmware/                  <- program untuk ESP32
    card_writer/
      card_writer.ino           menulis ID mahasiswa ke kartu
    attendance_esp32/
      attendance_esp32.ino      program pembaca presensi
      config.h                  KAMU ISI: nama Wi-Fi, sandi Wi-Fi, IP laptop
      ascon128.h                ASCON-128 versi C++ (dipakai ESP32)
      secrets.h                 dibuat oleh setup_db.py (RAHASIA)
  wokwi/  (opsional)         <- simulasi tanpa alat (bagian 15)
    sketch.ino, diagram.json, libraries.txt
```

`issue_card.py` dan `write_cards.py` dari versi lama tidak dipakai lagi, boleh dihapus.

**Isi folder `keys/`** (dibuat oleh `setup_db.py`)

| Berkas | Isi | Siapa yang memegang |
|---|---|---|
| `ascon.key` | Kunci rahasia 128-bit untuk ASCON | Laptop dan ESP32 (sama, ada di `secrets.h`) |
| `ed25519.priv` | Kunci **privat** untuk tanda tangan | **Hanya laptop** |
| `ed25519.pub` | Kunci **publik** pasangannya | ESP32 (ada di `secrets.h`) |
| `flask.secret` | Rahasia untuk cookie login website | Laptop |

**Database (`attendance.db`)**

| Tabel | Isinya |
|---|---|
| `students` | Data mahasiswa: NIM, nama, tempat dan tanggal lahir, alamat, email, telepon, biodata, UID kartu |
| `classes` | 3 kelas: nama, dosen, jadwal |
| `enrollments` | Mahasiswa mana mengambil kelas mana |
| `sessions` | Setiap pertemuan kelas (mulai dan selesai), dibuka admin |
| `attendance` | Satu baris per mahasiswa per sesi (tap valid pertama) |
| `tap_log` | Semua tap yang lolos pemeriksaan keamanan, termasuk yang ditolak (dengan hasilnya) |
| `seen_nonces` | Nonce yang pernah dipakai (untuk menolak pesan rekaman) |
| `users` | Akun login (admin dan mahasiswa) dengan sandi yang sudah di-hash |

**Rumus persentase kehadiran** = jumlah sesi yang dihadiri dibagi jumlah sesi yang sudah diadakan untuk kelas mahasiswa tersebut.

**Fungsi kunci di kode** (berguna untuk menjelaskan ke dosen)

| Tugas | ESP32 | Laptop (server) |
|---|---|---|
| Enkripsi dan tag ASCON | `ascon128::encrypt()` di `ascon128.h` | `ascon.encrypt()` di `ascon.py` |
| Dekripsi dan cek tag ASCON | `ascon128::decrypt()` | `ascon.decrypt()` |
| Tanda tangan EdDSA | (tidak menandatangani) | `SIGNER.sign()` di `app.py` |
| Cek tanda tangan EdDSA | `Ed25519::verify()` (pustaka Crypto) | (tidak perlu) |
| Baca kartu | `readStudentId()` | - |
| Kirim dan terima | `sendTap()` | `api_tap()` dan `reply()` di `app.py` |
| Aturan presensi | - | `api_tap()` di `app.py` |

---

## 4. Yang dibutuhkan

**Perangkat keras**

- ESP32 (dengan kabel USB)
- Modul pembaca RFID MFRC522
- 5 kartu RFID jenis MIFARE Classic (yang umum, putih atau biru)
- Layar LCD 16x2 dengan modul I2C (4 pin: GND, VCC, SDA, SCL)
- Buzzer pasif
- Kabel jumper dan breadboard
- Laptop dengan Wi-Fi

**Perangkat lunak (gratis)**

- Python (python.org)
- Arduino IDE (arduino.cc)

**Jaringan**

- Laptop dan ESP32 harus berada di **Wi-Fi yang sama**.
- ESP32 hanya bisa memakai Wi-Fi **2,4 GHz**.
- Wi-Fi kampus sering memblokir perangkat saling berkomunikasi. Jika tidak bisa terhubung, pakai **hotspot HP** untuk laptop dan ESP32. Ini cara paling aman.

---

## 5. Pemasangan pertama kali

### Cara membuka "cmd" (jendela teks hitam)

1. Buka folder `server` di File Explorer.
2. Klik kolom alamat di bagian atas, ketik `cmd`, lalu tekan Enter.

Jendela hitam akan terbuka langsung di folder itu. Semua perintah di bawah diketik di jendela ini lalu tekan Enter. Contoh memakai `Documents\rfid`; jika foldermu di tempat lain, pakai alamatmu sendiri.

### Langkah 1. Pasang Python

1. Unduh Python dari python.org, lalu jalankan installernya.
2. Di **layar pertama**, centang **"Add python.exe to PATH"**, baru klik Install.

Yang harus terlihat: perintah `py --version` di cmd menampilkan nomor versi, misalnya `Python 3.12.x`.

### Langkah 2. Pasang tambahan Python

Di cmd, ketik:

```
py -m pip install flask cryptography
```

Yang harus terlihat: banyak teks yang berakhir "Successfully installed ...". Jika tertulis "already satisfied", itu juga tidak masalah.

### Langkah 3. Siapkan Arduino IDE

1. Pasang Arduino IDE.
2. Buka **Tools > Board > Boards Manager**, cari `esp32`, lalu pasang **esp32 by Espressif Systems**.
3. Buka **Library Manager** (ikon buku di kiri), lalu pasang tiga pustaka ini:
   - **MFRC522**
   - **LiquidCrystal I2C**
   - **Crypto** karya **Rhys Weatherley**. Periksa nama penulisnya. Pustaka lain bernama *CryptoAES_CBC* mirip tetapi **salah**; hapus jika terlanjur terpasang.
4. Colokkan ESP32. Pilih board **ESP32 Dev Module** dan **port COM**-nya di menu pilihan di bagian atas Arduino IDE.

Jika board tidak dipilih, proses upload gagal dengan pesan "Missing FQBN".

### Langkah 4. Rangkai semua komponen

Cabut ESP32 dari USB saat merangkai.

| Komponen | Pin komponen | Pin ESP32 |
|---|---|---|
| Pembaca kartu | SDA (SS) | GPIO 5 |
| Pembaca kartu | SCK | GPIO 18 |
| Pembaca kartu | MOSI | GPIO 23 |
| Pembaca kartu | MISO | GPIO 19 |
| Pembaca kartu | RST | GPIO 27 |
| Pembaca kartu | 3.3V | 3V3 (**jangan 5V**, bisa merusak modul) |
| Pembaca kartu | GND | GND |
| LCD | SDA | GPIO 21 |
| LCD | SCL | GPIO 22 |
| LCD | VCC | 5V |
| LCD | GND | GND |
| Buzzer | + (kaki panjang atau bertanda) | GPIO 25 |
| Buzzer | kaki lainnya | GND |

Jika LCD menyala tetapi tidak ada tulisan, putar sekrup kecil (kontras) di belakang LCD. Jika masih kosong, buka berkas `.ino` dan ganti `0x27` menjadi `0x3F` pada baris `#define LCD_ADDR`.

### Langkah 5. Buat database dan kunci

Di cmd, di dalam folder `server`:

```
py setup_db.py
```

Jika muncul `attendance.db already exists`, jalankan ini (mulai dari awal):

```
py setup_db.py --reset
```

Yang harus terlihat: tulisan "database created". Folder `server` kini berisi `attendance.db`, `keys/`, dan `credentials.txt`. Buka `credentials.txt` dan catat sandinya: baris pertama adalah sandi **admin**, baris lainnya adalah NIM dan sandi tiap mahasiswa.

Langkah ini juga membuat `secrets.h` di `firmware\attendance_esp32\`. Lakukan langkah ini **sebelum** meng-upload program presensi, karena program itu membutuhkan berkas tersebut.

### Langkah 6. Tulis ID mahasiswa ke kartu

1. Buka `firmware\card_writer\card_writer.ino` di Arduino IDE, lalu klik **Upload**.
2. Buka **Serial Monitor** (ikon kaca pembesar di kanan atas). Atur kecepatan **115200 baud** dan akhiran baris **Newline** di bagian bawahnya.
3. Ketik `1`, tekan Enter. Layar menampilkan "Write to card:" dan ID-nya.
4. Tap kartu nomor 1 ke pembaca.

Yang harus terlihat: buzzer berbunyi, layar menampilkan "Card written", dan Serial Monitor menampilkan `DONE`.

5. Ulangi dengan `2`, `3`, `4`, `5` memakai kartu lainnya. Beri label tiap kartu supaya tahu milik siapa.

Untuk memeriksa isi kartu nanti: upload program penulis lagi, lalu tap kartu **tanpa** mengetik apa pun. Layar menampilkan ID yang ada di kartu.

### Langkah 7. Hubungkan ESP32 dengan laptop

1. Sambungkan laptop ke Wi-Fi yang akan dipakai ESP32 juga.
2. Di cmd, ketik `ipconfig`. Cari baris **IPv4 Address** di bagian Wi-Fi, misalnya `192.168.43.5`. Catat. Ini alamat laptopmu.
3. Buka `firmware\attendance_esp32\config.h` (di Arduino IDE atau Notepad), lalu ubah empat baris ini:

```
#define WIFI_SSID   "nama Wi-Fi kamu"
#define WIFI_PASS   "sandi Wi-Fi kamu"
#define SERVER_URL  "http://192.168.43.5:5000/api/tap"
#define DEVICE_ID   "ESP32-01"
```

Ganti `192.168.43.5` dengan alamat **milikmu**, dan pertahankan akhiran `:5000/api/tap`. Tanda kutip jangan dihapus. `DEVICE_ID` boleh dibiarkan.

4. Ubah jaringan Wi-Fi laptop menjadi **Private**: Settings > Network & Internet > Wi-Fi > pilih jaringanmu > Network profile type > **Private**. Windows memblokir perangkat lain pada jaringan "Public".
5. Jika nanti masih gagal terhubung, buka firewall untuk website. Klik kanan **Command Prompt**, pilih **Run as administrator**, lalu jalankan:

```
netsh advfirewall firewall add rule name="Flask 5000" dir=in action=allow protocol=TCP localport=5000
```

Alamat laptop berubah saat kamu berpindah Wi-Fi. Setiap alamatnya berubah, ulangi langkah 2 dan 3, lalu upload program presensi lagi.

### Langkah 8. Jalankan website

Di cmd, di dalam folder `server`:

```
py app.py
```

Yang harus terlihat: baris seperti `Running on http://127.0.0.1:5000`. **Biarkan jendela ini terbuka**, karena menutupnya menghentikan website. Jika Windows menanyakan firewall, izinkan untuk **Private networks**.

Buka browser, ketik alamat `http://localhost:5000`, lalu login dengan username `admin` dan sandi admin dari `credentials.txt`.

### Langkah 9. Upload program presensi

1. Buka `firmware\attendance_esp32\attendance_esp32.ino` di Arduino IDE, lalu klik **Upload**.
2. Buka Serial Monitor dengan kecepatan **115200** baud.

Yang harus terlihat: `WiFi OK, ESP32 IP: ...`. Layar menampilkan "Tap your card" dan "WiFi OK", dan buzzer berbunyi sekali.

ESP32 hanya menjalankan satu program pada satu waktu. Untuk menulis kartu lagi, upload `card_writer.ino`, lalu upload program presensi lagi setelahnya.

### Langkah 10. Coba presensi

1. Di dashboard website, pilih sebuah kelas, lalu tekan **Start session**.
2. Tap sebuah kartu ke pembaca. Layar menampilkan nama dan kelas, lalu "Present" dan jamnya.
3. Lihat dashboard. Tap tadi muncul di "Latest taps".

Sistem sudah berjalan.

---

## 6. Pemakaian sehari-hari

Setelah semuanya terpasang, cukup begini:

1. Colokkan ESP32 (ia akan tersambung ke Wi-Fi sendiri). Pakai Wi-Fi yang sama dengan sebelumnya.
2. Di laptop, buka cmd di folder `server`, lalu jalankan `py app.py`.
3. Buka `http://localhost:5000`, login sebagai admin, dan tekan **Start session** untuk kelasnya.
4. Tap kartu-kartu. Tekan **End session** setelah kelas selesai.

Jika berpindah Wi-Fi, periksa lagi bahwa alamat laptop di `config.h` masih benar (Langkah 7).

---

## 7. Memakai website

**Admin** (username `admin`)

| Halaman | Fungsinya |
|---|---|
| Dashboard | Memulai atau mengakhiri sesi kelas, melihat rata-rata kehadiran per kelas, dan tap terbaru |
| Students | Daftar semua mahasiswa dengan kelas dan persentase kehadiran keseluruhan |
| Halaman mahasiswa (klik NIM) | Data pribadi, kehadiran per kelas, riwayat tap, dan **Assign classes** (centang kelas yang diambil, lalu Save) |
| Tap log | Semua tap, lengkap dengan jam, mahasiswa, kelas, dan hasilnya |

Hanya **satu sesi** yang bisa terbuka dalam satu waktu. Memulai sesi baru menutup sesi lama. Tap hanya dihitung jika ada sesi terbuka dan mahasiswa terdaftar di kelas itu.

**Mahasiswa** login dengan **NIM sebagai username** dan sandi dari `credentials.txt`. Mereka hanya melihat halaman miliknya dan tidak bisa membuka halaman mahasiswa lain.

**Tombol "Forget card"** (di halaman mahasiswa, hanya admin): pakai jika mahasiswa mendapat kartu baru. Kartu pertama yang di-tap setelahnya untuk NIM itu menjadi kartunya.

---

## 8. Arti layar dan bunyi buzzer

**Layar pembaca**

| Layar menampilkan | Artinya |
|---|---|
| Tap your card / WiFi OK | Siap dipakai |
| Tap your card / WiFi lost! | ESP32 kehilangan Wi-Fi, ia akan mencoba terus |
| (Nama) / (Kelas), lalu Present / (jam) | Presensi tercatat |
| Already tapped | Mahasiswa ini sudah tap di sesi ini |
| No class session is open | Tekan **Start session** di website |
| Not enrolled in (kelas) | Mahasiswa tidak terdaftar di kelas yang dibuka |
| Unknown student ID | ID di kartu tidak ada di database |
| Card not valid for this ID | NIM ini sudah dipakai di kartu lain. Pakai **Forget card**. |
| Card has no ID or read error | Kartu kosong atau tidak terbaca dengan baik. Tulis ulang. |
| Unsupported card | Jenis kartu bukan MIFARE Classic |
| Server error / Try again | Pembaca tidak bisa menghubungi laptop. Lihat bagian 10. |

**Buzzer**

| Bunyi | Artinya |
|---|---|
| Satu bunyi pendek nada tinggi | Berhasil |
| Dua bunyi pendek | Sudah tap sebelumnya |
| Satu bunyi panjang nada rendah | Ada masalah (baca layar) |

---

## 9. Melihat enkripsi bekerja (log dan demo serangan)

Program ESP32 dan website mencetak apa yang dikerjakan algoritma, jadi kamu bisa melihat dan memotretnya sebagai bukti untuk laporan.

**Serial Monitor Arduino (115200 baud) setelah satu tap**

```
Card UID: A1B2C3D4
Student ID on card: 235150300111001
[C] Plaintext   : T|235150300111001|A1B2C3D4|4699
[C] Nonce       : 66320DB73158A35A255D051758E95EDA
[C] Ciphertext  : C61026024C040032...
[I] Tag ASCON   : 576CD312BB88B1D3B637F553A987A184
[I] Tag balasan : VALID
[C] Balasan terdekripsi: OK|Ayu Lestari Wulandar|Operating System|10:08:38
[A] Signature Ed25519  : 9CEE5F1B12F170AF...
[A] Verifikasi tanda tangan: VALID
```

Nilainya hanya contoh; milikmu akan berbeda, dan nonce selalu berganti. "Balasan" artinya jawaban dari server. Huruf di depan menunjukkan tujuan keamanan yang dibuktikan baris itu:

- **[C] Confidentiality:** pesan yang terbaca dan versi acaknya.
- **[I] Integrity:** tag yang membuktikan pesan tidak diubah.
- **[A] Authentication:** tanda tangan yang membuktikan balasan benar-benar dari laptopmu.

**Jendela `py app.py`** mencetak baris yang sesuai untuk setiap tap:

```
[SERVER] ASCON tag VALID | nonce 66320DB7... | plaintext: T|235150300111001|A1B2C3D4|4699
[SERVER] reply: OK|Ayu Lestari Wulandar|Operating System|10:08:38 | Ed25519 signature: 9CEE5F1B...
```

**Mematikan log:** di `attendance_esp32.ino` ubah `#define LOG_CRYPTO 1` menjadi `0`, lalu upload lagi. Di `app.py` ubah `VERBOSE = True` menjadi `False`, lalu jalankan ulang website.

**Demo serangan (membuktikan Integrity dan anti-replay)**

Dengan `py app.py` berjalan di satu jendela cmd, buka jendela cmd **kedua** di folder `server`, lalu jalankan:

```
py demo_serangan.py
```

Skrip ini berperan sebagai penyerang dan menunjukkan tiga hal:

| Percobaan | Hasil dari server | Artinya |
|---|---|---|
| Pesan asli dikirim | 200 | Diterima, tag valid |
| Pesan yang **sama** dikirim ulang | 409 | Ditolak: nonce sudah pernah dipakai (serangan replay gagal) |
| 1 bit ciphertext diubah | 403 | Ditolak: tag tidak cocok (serangan integritas gagal) |

Lihat juga jendela `py app.py`: tiap penolakan dijelaskan di baris `[SERVER]`. Skrip ini memakai ID palsu `DEMO000`, jadi data presensi tidak berubah.

---

## 10. Masalah dan solusinya

| Masalah | Coba ini |
|---|---|
| `py` tidak dikenali | Python belum terpasang, atau "Add to PATH" tidak dicentang. Pasang ulang dan centang. Buka cmd **baru** setelahnya. |
| `No module named flask` | Jalankan `py -m pip install flask cryptography` |
| Arduino: "Missing FQBN" | Board belum dipilih. Pilih **ESP32 Dev Module** dan sebuah port. |
| `Ed25519.h: No such file` | Pasang pustaka **Crypto** karya Rhys Weatherley. Hapus *CryptoAES_CBC* jika ada. Restart Arduino IDE. |
| `secrets.h: No such file` | Kamu belum menjalankan `py setup_db.py` (Langkah 5). |
| Port COM tidak muncul | Ganti kabel USB (sebagian hanya untuk mengisi daya). Pasang driver CP210x atau CH340 untuk boardmu. |
| Serial Monitor penuh simbol aneh | Atur kecepatan ke **115200** baud. |
| LCD kosong | Putar sekrup kontras. Coba `0x3F` sebagai ganti `0x27` (Langkah 4). |
| `MFRC522 version: 0x00` atau `0xFF` | Pembaca kartu tidak terangkai dengan benar. Periksa ketujuh kabel dan pakai **3.3V**. |
| "Cannot open card" | Kartu tidak memakai kunci bawaan pabrik, atau bukan MIFARE Classic. Pakai kartu lain. |
| `attendance.db already exists` | Jalankan `py setup_db.py --reset` |
| Website tidak terbuka | Apakah jendela `py app.py` masih terbuka? Pakai `http://localhost:5000`. |
| **Server error** di pembaca | Lihat daftar di bawah |

**Daftar periksa "Server error"**

1. Tap kartu dan lihat jendela cmd tempat `py app.py` berjalan.
2. Saat tap sampai ke laptop, muncul baris `POST /api/tap` dan baris `[SERVER]` (kecuali log dimatikan). Jika **tidak ada baris baru**, pembaca tidak bisa menjangkau laptop:
   - Pastikan alamat di `config.h` adalah alamat laptop yang sekarang (`ipconfig`), lalu upload lagi.
   - Pastikan Wi-Fi laptop bertipe **Private**, dan tambahkan aturan firewall dari Langkah 7.
   - Uji dari HP di Wi-Fi yang sama: buka `http://<alamat laptop>:5000`. Jika tidak terbuka, penyebabnya jaringan atau firewall, bukan kode.
   - Pastikan Serial Monitor menampilkan IP ESP32 yang tiga angka pertamanya sama dengan laptop (misalnya keduanya `192.168.43.x`). Jika berbeda, keduanya ada di jaringan berbeda.
3. Jika baris `POST /api/tap` muncul dengan **200** tetapi pembaca tetap menampilkan error, kemungkinan `app.py`-mu versi lama. Ganti dengan versi terbaru lalu jalankan ulang.
4. Jika muncul dengan **403**, kuncinya tidak cocok. Jalankan `py setup_db.py --reset` lalu upload program presensi lagi.

---

## 11. Mulai dari awal atau ganti data mahasiswa

Hentikan website dulu dengan **Ctrl+C** di jendela cmd-nya.

**Hapus catatan presensi saja** (mahasiswa, kelas, dan sandi tetap):

```
py -c "import sqlite3; d=sqlite3.connect('attendance.db'); [d.execute('DELETE FROM '+t) for t in ('attendance','tap_log','sessions','seen_nonces')]; d.commit()"
```

**Atur ulang semuanya** (membuat ulang 5 mahasiswa demo, menghapus semua presensi, membuat sandi baru, dan menghapus pasangan kartu-mahasiswa):

```
py setup_db.py --reset
```

Kunci tetap disimpan, jadi kamu tidak perlu meng-upload ulang ke ESP32, dan kartu yang sudah ditulis tetap berlaku.

**Memakai mahasiswa sungguhan**

1. Buka `server\setup_db.py` dengan Notepad, cari daftar yang diawali `students = [`.
2. Ubah `sid` (NIM; huruf atau angka, maksimal 16 karakter), `name`, dan data lainnya.
3. Jalankan `py setup_db.py --reset`.
4. Buka `firmware\card_writer\card_writer.ino`, lalu ubah daftar ID di bagian atas agar sama.
5. Tulis ulang kartunya (Langkah 6).

---

## 12. Keamanan (CIA): penjelasan untuk laporan

### 12.1 Tiga tujuan keamanan (CIA)

| Tujuan | Artinya | Analogi |
|---|---|---|
| **Confidentiality** (kerahasiaan) | Isi pesan tidak bisa dibaca orang yang tidak berhak | Surat dimasukkan ke amplop bergembok |
| **Integrity** (keutuhan) | Jika pesan diubah sedikit saja, ketahuan | Segel di tutup botol: rusak jika dibuka |
| **Authentication** (keaslian) | Pengirim terbukti asli dan tidak bisa dipalsukan | Tanda tangan basah pada surat |

### 12.2 Siapa yang mengerjakan apa di sistem ini

Paket algoritma: **ASCON-AEAD (ASCON-128)** dan **EdDSA (Ed25519)**.

| Pilar | Algoritma | Cara kerja singkat | Keluarannya | Lokasi kode |
|---|---|---|---|---|
| **C** | ASCON-128 (bagian enkripsi) | Mengacak pesan dengan kunci rahasia 128-bit dan nonce 128-bit. Tanpa kunci, hasilnya tampak acak. | Ciphertext + nonce | `ascon128.h`, `ascon.py` |
| **I** | Tag autentikasi ASCON-128 | Ikut dihitung saat enkripsi: kode 128-bit dari ciphertext dan data pendamping. Berubah 1 bit saja, tag tidak cocok. | Tag 16 byte (menempel di akhir ciphertext) | `ascon128.h`, `ascon.py` |
| **A** | EdDSA (Ed25519) | Server menandatangani balasan dengan kunci privat. ESP32 memeriksanya dengan kunci publik. | Tanda tangan 64 byte | `app.py` (tanda tangan), pustaka Crypto di ESP32 (pemeriksaan) |
| **C+I+A** | ASCON lalu EdDSA, ditambah nonce sekali pakai | Satu operasi ASCON memberi C dan I sekaligus, EdDSA menambah A. Semua diperiksa **sebelum** data dipakai. | Permintaan: `ID.nonce.ciphertext+tag`. Balasan: `nonce.ciphertext+tag.tandatangan` | `sendTap()` dan `api_tap()` |

Ini inti yang harus dipahami: **ASCON-AEAD mengerjakan C dan I sekaligus** (itulah arti "AEAD": enkripsi dengan autentikasi), sedangkan **EdDSA mengerjakan A**.

### 12.3 ASCON-128

- Algoritma enkripsi **ringan**, cocok untuk perangkat kecil seperti ESP32. ASCON menang kompetisi CAESAR untuk kategori ringan dan dipilih NIST (2023) sebagai dasar standar kriptografi ringan.
- **Masukan:** kunci 128-bit, nonce 128-bit, pesan (plaintext), dan *associated data* (data pendamping yang tidak diacak tetapi ikut dilindungi).
- **Keluaran:** ciphertext (sepanjang pesan) ditambah tag 128-bit.
- **Di sistem ini:**
  - Permintaan ESP32: pendampingnya adalah `DEVICE_ID`. Jika ID perangkat diubah penyerang, tag tidak cocok.
  - Balasan server: pendampingnya adalah **nonce permintaan**. Balasan hanya sah untuk permintaan yang dijawabnya.
- **Implementasi:** ASCON-128 ditulis sendiri (`ascon128.h` untuk C++ dan `ascon.py` untuk Python), memakai ASCON-128 versi asli (v1.2). Kedua versi dicocokkan satu sama lain dan dengan *known-answer test* resmi: kunci dan nonce `00..0F` dengan pesan kosong harus menghasilkan tag `E355159F292911F794CB1432A0103A8A`. ESP32 menjalankan pemeriksaan ini sendiri saat menyala (tulisan "Self-test..." di layar). Catatan: standar NIST yang lebih baru (Ascon-AEAD128) memakai parameter yang sedikit berbeda dari versi ini.

### 12.4 EdDSA (Ed25519)

- **Tanda tangan digital** berpasangan kunci. **Kunci privat** (rahasia) dipakai menandatangani, **kunci publik** (boleh diketahui siapa saja) dipakai memeriksa. Ed25519 distandarkan di RFC 8032: kunci publik 32 byte, tanda tangan 64 byte.
- **Di sistem ini:** server menandatangani `nonce permintaan + isi balasan` dengan kunci privatnya (hanya ada di laptop). ESP32 hanya menyimpan kunci **publik** (di `secrets.h`) dan memeriksa tanda tangan itu. Layar baru menampilkan hasil setelah tag ASCON dan tanda tangan sama-sama valid.
- **Manfaatnya:** server palsu tidak punya kunci privat, jadi tidak bisa membuat balasan yang diterima ESP32. Karena nonce permintaan ikut ditandatangani, balasan lama tidak bisa dipakai ulang untuk permintaan lain.
- **Kenapa kunci publik boleh ada di ESP32?** Kunci publik hanya bisa memeriksa, tidak bisa menandatangani. Kalau ESP32 dicuri, penyerang tidak mendapat kemampuan memalsukan balasan.

### 12.5 Nonce dan serangan replay

- **Nonce** adalah angka acak 128-bit yang dibuat baru untuk **setiap** pesan (dari pembangkit angka acak perangkat keras ESP32). Tujuannya agar pesan yang sama tidak pernah tampak sama.
- **Serangan replay:** penyerang merekam pesan yang sah lalu mengirimnya lagi. Server menyimpan semua nonce di tabel `seen_nonces`, dan pesan dengan nonce yang pernah dipakai ditolak (HTTP 409). Kamu bisa melihatnya lewat `demo_serangan.py` (bagian 9).

### 12.6 Urutan pemeriksaan (verifikasi dulu, baru dipakai)

| Di server (saat permintaan masuk) | Di ESP32 (saat balasan masuk) |
|---|---|
| 1. Cek tag ASCON. Salah: tolak (403) | 1. Cek tag ASCON balasan. Salah: tolak |
| 2. Cek nonce. Sudah pernah: tolak (409) | 2. Cek tanda tangan Ed25519. Salah: tolak |
| 3. Baru proses presensi | 3. Baru tampilkan di LCD |

### 12.7 Keamanan lain di website

- Sandi disimpan dalam bentuk acak satu arah (hash), bukan teks asli.
- Formulir dilindungi dari pemalsuan (token CSRF).
- Gagal login 5 kali dalam 5 menit akan diblokir sementara.
- Mahasiswa hanya bisa membuka halamannya sendiri.
- Kartu salinan: UID kartu diingat saat tap pertama, dan NIM yang sama pada kartu lain ditolak.

### 12.8 Keterbatasan (tulis jujur di laporan)

- Kartu hanya berisi **ID biasa**, jadi kartu bisa disalin. Yang membuat salinan ketahuan hanyalah pencocokan UID di server. Kartu "ajaib" yang menyalin UID juga bisa lolos.
- Website memakai **HTTP biasa** di jaringan lokal (bukan HTTPS). Isi pesan dari ESP32 tetap terenkripsi dan terautentikasi, tetapi halaman website sendiri sebaiknya hanya dipakai di jaringan yang dipercaya.
- **EdDSA hanya melindungi arah server ke ESP32.** Arah ESP32 ke server dibuktikan oleh tag ASCON, karena hanya pemegang kunci rahasia bersama yang bisa membuat tag yang valid. Jika dosen mengharapkan ESP32 sendiri yang menandatangani datanya, itu bisa dikembangkan sebagai tahap lanjutan.
- Kunci disimpan di berkas biasa (`keys/` dan `secrets.h`). Jangan dibagikan.

**Rahasia yang harus dijaga:** folder `server\keys`, `credentials.txt`, dan `secrets.h`. Jangan dibagikan atau diunggah. Semua data mahasiswa di proyek ini adalah data demo fiktif.

---

## 13. Panduan mengisi laporan (peta ke template)

Laporan memakai template "Laporan Tutorial Implementasi Sistem" (BAB 1 sampai 5). File `Laporan_Kelompok8_RFID` sudah **terisi tulisannya**. Tugas kalian adalah memahami isinya, menambahkan bukti (foto dan screenshot), mengganti angka contoh dengan hasil sendiri, dan membuat file pendukung.

### 13.1 Penyesuaian istilah (supaya tidak bingung)

Template aslinya untuk sensor IoT (misalnya DHT22 dengan ThingSpeak). Di proyek ini:

| Istilah di template | Padanannya di proyek ini |
|---|---|
| Sensor | Pembaca RFID **MFRC522** |
| Mikrokontroler | **ESP32** |
| Platform IoT | **Website lokal** (Flask + SQLite) di laptop |
| Data sensor | ID mahasiswa dari kartu |
| Paket algoritma | **ASCON-AEAD dan EdDSA** |

### 13.2 Isi tiap bab berasal dari bagian mana

| Bab laporan | Isinya | Bahan dari README ini |
|---|---|---|
| BAB 1.1 Tujuan sistem | Apa yang dilakukan sistem | Bagian 1 |
| BAB 1.2 Identifikasi C, I, A | Tabel algoritma, alasan, dan keluaran | Bagian 12.1 sampai 12.4 |
| BAB 1.3 Spesifikasi | Perangkat keras dan lunak | Bagian 3 dan 4 |
| BAB 2.1 Instalasi | IDE, pustaka, konfigurasi platform | Bagian 5 (Langkah 1, 2, 3, 5, 8) |
| BAB 2.2 Perakitan | Pin yang disambungkan | Bagian 5 (Langkah 4) |
| BAB 3.1 Alur kerja | Enam langkah C, I, A | Bagian 2 dan 12.6 |
| BAB 3.2 Kode sumber | Potongan kode dan penjelasan | Bagian 3 (tabel fungsi kunci) |
| BAB 4 Demonstrasi | Hasil dan bukti saat dijalankan | Bagian 9 |
| BAB 5 Penutup | Kesimpulan dan kendala | Bagian 10 dan 12.8 |

### 13.3 Bukti yang harus kalian ambil sendiri

Di laporan ada kotak putus-putus berisi tulisan "[Sisipkan ...]". Ganti dengan gambar yang kalian ambil dari sistem yang berjalan.

| Letak di laporan | Yang difoto atau di-screenshot | Cara mendapatkannya |
|---|---|---|
| BAB 2.1 | Pustaka **Crypto (Rhys Weatherley)**, MFRC522, dan LiquidCrystal I2C yang sudah terpasang | Library Manager di Arduino IDE (Langkah 3) |
| BAB 2.1 | Konfigurasi platform: website yang berjalan | Halaman login atau dashboard di `http://localhost:5000` (Langkah 8) |
| BAB 2.2 | **Foto** rangkaian nyata yang sudah terpasang | Foto ESP32, pembaca kartu, LCD, dan buzzer |
| BAB 4.1 baris 1 | Serial Monitor: UID, ID kartu, dan plaintext | Bagian 9 (log ESP32) |
| BAB 4.1 baris 2 (C) | Serial Monitor: nonce, ciphertext, hasil dekripsi | Baris `[C]` di Serial Monitor |
| BAB 4.1 baris 3 (I) | Tag dan status VALID. **Bonus:** penolakan 403 | Baris `[I]`; jalankan `py demo_serangan.py` (bagian 9) |
| BAB 4.1 baris 4 (A) | Tanda tangan dan status VALID | Baris `[A]` di Serial Monitor |
| BAB 4.1 baris 5 | Dashboard website, foto LCD yang menampilkan nama | Dashboard setelah tap; foto layar LCD |

### 13.4 File lain yang diminta template

| File | Isinya | Bahan |
|---|---|---|
| `Laporan_Kelompok8_RFID.docx` | Laporan ini | (sudah terisi, lengkapi bukti) |
| `Wiring_Kelompok8_RFID.docx` | Diagram dan tabel pengkabelan | Tabel pin di Langkah 4 + foto rangkaian |
| `UI_Kelompok8_RFID.docx` | Tampilan website | Screenshot: login, dashboard, daftar mahasiswa, halaman mahasiswa, tap log, dan login sebagai mahasiswa |
| `Video_Kelompok8_RFID.mp4` | Demo sistem | Lihat kerangka video di bawah |
| Folder `Artefak_Kelompok8_RFID` | Kode dan bukti | Salin folder `firmware` dan `server` (**tanpa** `keys/`, `credentials.txt`, dan `secrets.h`) |

**Kerangka video** (urutannya sama dengan Bab 2, 3, dan 4 laporan):

1. Tunjukkan rangkaian dan Arduino IDE (instalasi dan pustaka).
2. Jalankan `py app.py` dan tunjukkan website.
3. Mulai sesi, lalu tap kartu. Tunjukkan LCD dan buzzer.
4. Tunjukkan Serial Monitor: baris `[C]`, `[I]`, `[A]`.
5. Tunjukkan jendela `py app.py`: baris `[SERVER]`.
6. Jalankan `py demo_serangan.py`: 200, 409, dan 403.
7. Tunjukkan dashboard (persentase kehadiran dan tap log) dan login sebagai mahasiswa.

### 13.5 Wajib diganti sebelum dikumpulkan

- **Nama dan NIM anggota** di tabel awal.
- **Angka contoh** di tabel BAB 4.1 (nonce, ciphertext, tag, tanda tangan). Itu contoh hitungan, bukan hasil jalankan kalian. Ganti dengan angka dari Serial Monitor kalian sendiri.
- **Versi pustaka** di BAB 1.3 (lihat Library Manager).
- **Daftar kendala** di BAB 5: hapus yang tidak kalian alami, tambahkan yang kalian alami.
- **Nama file** sesuai template (`Laporan_Kelompok8_RFID.docx`, dan seterusnya).

### 13.6 Menjelaskan sistem dalam satu menit

> "Sistem presensi ini memakai kartu RFID yang hanya berisi nomor ID mahasiswa. Saat di-tap, ESP32 membaca ID itu lalu mengirimkannya ke website di laptop lewat Wi-Fi. Pesannya diamankan dengan ASCON-128: isi pesan diacak sehingga tidak terbaca (kerahasiaan), dan ada tag yang menunjukkan pesan tidak diubah (keutuhan). Setiap pesan memakai nonce sekali pakai sehingga pesan rekaman ditolak. Server mencatat presensi di SQLite lalu membalas dengan jawaban yang ditandatangani dengan EdDSA. ESP32 memeriksa tanda tangan itu dengan kunci publik, sehingga server palsu tidak bisa memalsukan jawaban (keaslian). Hasilnya tampil di LCD dan dashboard website."

---

## 14. Tanya jawab (antisipasi pertanyaan dosen)

**Kenapa data pribadi tidak disimpan di kartu?**
Kartu hanya sekitar 700 byte yang bisa dipakai, datanya sulit diubah, dan bisa dibaca siapa saja yang memegang kartu. Dengan hanya menyimpan ID, data pribadi aman di database dan mudah diperbarui.

**Apa bedanya enkripsi dan tanda tangan digital?**
Enkripsi menyembunyikan isi pesan (kerahasiaan). Tanda tangan digital membuktikan siapa pengirimnya (keaslian). Keduanya dipakai bersama di sini.

**Kenapa ASCON, bukan AES?**
ASCON dirancang ringan untuk perangkat kecil, dan satu algoritmanya sudah memberi kerahasiaan sekaligus keutuhan (AEAD). Kodenya pendek sehingga mudah ditulis ulang dan diuji di ESP32.

**Apa itu AEAD?**
*Authenticated Encryption with Associated Data*: enkripsi yang juga menghasilkan tag autentikasi, dan bisa melindungi data pendamping (di sini ID perangkat atau nonce permintaan) tanpa mengacaknya.

**Apa gunanya nonce?**
Agar pesan yang sama tidak menghasilkan ciphertext yang sama, dan agar pesan rekaman yang dikirim ulang ketahuan dan ditolak.

**Kenapa ESP32 hanya menyimpan kunci publik?**
Kunci publik hanya bisa memeriksa tanda tangan, tidak bisa membuatnya. Jika ESP32 dicuri, penyerang tetap tidak bisa memalsukan balasan server.

**Kenapa ESP32 tidak menandatangani datanya sendiri?**
Keaslian pesan dari ESP32 sudah dibuktikan oleh tag ASCON (hanya pemegang kunci rahasia yang bisa membuatnya). Menandatangani di ESP32 butuh kunci privat di perangkat. Itu bisa ditambahkan sebagai pengembangan.

**Apa yang terjadi jika pesan diubah di tengah jalan?**
Tag ASCON tidak cocok, server menolak dengan HTTP 403, dan presensi tidak tercatat. Buktinya bisa dilihat lewat `demo_serangan.py`.

**Apa yang terjadi jika pesan direkam lalu dikirim ulang?**
Nonce-nya sudah ada di tabel `seen_nonces`, jadi server menolak dengan HTTP 409.

**Bagaimana jika kartu disalin?**
UID kartu diingat saat tap pertama. NIM yang sama pada kartu dengan UID lain ditolak ("Card not valid"). Namun kartu "ajaib" yang menyalin UID juga bisa lolos. Ini keterbatasan yang kami sebutkan di laporan.

**Kenapa HTTP, bukan HTTPS?**
Sistem berjalan di jaringan lokal, dan isi pesan sudah dienkripsi dan diautentikasi oleh ASCON dan EdDSA di tingkat aplikasi. Untuk penggunaan nyata, HTTPS tetap disarankan.

**Dari mana ESP32 tahu waktu tap?**
Tidak tahu. Laptop yang mencatat waktunya saat pesan diterima.

**Apakah ASCON buatan sendiri aman?**
Algoritmanya adalah ASCON-128 asli, dan implementasinya diuji dengan *known-answer test* resmi serta dicocokkan antara versi C++ dan Python. Untuk produk nyata, pustaka teruji yang sudah diaudit lebih disarankan.

---

## 15. Mencoba tanpa alat (simulasi Wokwi, opsional)

Wokwi adalah situs gratis yang mensimulasikan ESP32 di browser. Cocok untuk latihan, atau demo jika alatnya tidak ada. Wokwi tidak punya pembaca RFID, dan proyek gratisnya tidak bisa menjangkau website di laptopmu. Jadi versi Wokwi **berpura-pura** untuk keduanya: kamu "men-tap" 5 kartu virtual, dan server mini di dalam program mengerjakan tugas website. Enkripsi dan tanda tangannya **asli**, dengan pesan yang sama seperti sistem sebenarnya.

**Penting:** simulasi ini untuk latihan. Untuk laporan, bukti utama tetap dari **alat sungguhan**.

Kamu butuh tiga file: `sketch.ino`, `diagram.json`, dan `libraries.txt`.

1. Buka wokwi.com dan buat proyek **ESP32** baru.
2. Ganti isi `sketch.ino` dengan isi file `sketch.ino`.
3. Buka tab `diagram.json`, lalu ganti isinya dengan isi file `diagram.json`.
4. Tambahkan tab `libraries.txt` yang berisi dua baris:
   ```
   LiquidCrystal I2C
   Crypto
   ```
5. Tekan tombol play, klik panel Serial Monitor, lalu ketik `h` untuk melihat perintah.

**Perintah** (ketik lalu Enter):

| Ketik | Fungsinya |
|---|---|
| `1` sampai `5` | Tap kartu 1 sampai 5 (kelima tombol di diagram juga sama) |
| `x1` sampai `x5` | Tap **salinan** kartu N (ID sama, kartu berbeda) |
| `s1`, `s2`, `s3` | Mulai sesi: 1 = Operating Systems, 2 = Linear Systems, 3 = Digital Design |
| `e` | Akhiri sesi |
| `w N` atau `w N ID` | Penulis kartu: tulis ID ke kartu virtual N |
| `r N` | Baca ID yang tersimpan di kartu virtual N |
| `p` | Kirim ulang pesan terakhir (menunjukkan serangan replay ditolak) |
| `l` | Tampilkan kehadiran dan tap terbaru |

**Coba urutan ini:** `s1` (mulai kelas), `1` (kartu 1 hadir), `1` lagi ("Already tapped"), `2` ("Not enrolled" untuk kartu 2 di kelas itu), `x1` (kartu salinan ditolak), `p` (pesan ulang ditolak), `l` (lihat kehadiran).

**Perlu diketahui**

- Jika Wokwi mengeluh soal kabel, pakai pin ini dan sambung sendiri: SDA/SCL LCD di GPIO 21/22, buzzer di GPIO 25, tombol 1 sampai 5 di GPIO 13, 14, 27, 26, 33. Hubungkan pin daya LCD ke 5V dan kaki lain tiap komponen ke GND.
- Di bagian atas `sketch.ino`, `USE_REAL_SERVER` bernilai `0` (server bawaan). Mengubahnya menjadi `1` membuatnya berbicara dengan website aslimu, tetapi itu butuh paket Wokwi berbayar dengan Private Gateway, dan kamu harus menyalin kunci dari `secrets.h` aslimu ke sketch.
- Dashboard web bukan bagian dari Wokwi. Perintah `l` menggantikannya.

---

## 16. Memakai Arduino Uno untuk menulis kartu (opsional)

Menulis kartu dengan Arduino Uno bisa dilakukan jika kamu sudah punya programnya. Pembaca presensi hanya membutuhkan kartu yang berisi: ID mahasiswa sebagai teks di **blok 4**, memakai kunci bawaan pabrik, dan sisanya tidak diubah. Jangan pernah menulis ke blok 7, karena blok itu menyimpan kunci kartu. Pengkabelan Uno:

| Komponen | Pin komponen | Pin Uno |
|---|---|---|
| Pembaca kartu | SDA (SS) | 10 |
| Pembaca kartu | SCK | 13 |
| Pembaca kartu | MOSI | 11 |
| Pembaca kartu | MISO | 12 |
| Pembaca kartu | RST | 9 |
| Pembaca kartu | 3.3V dan GND | 3.3V dan GND |
| LCD | SDA / SCL | A4 / A5 |
| LCD | VCC / GND | 5V / GND |
| Buzzer | + / lainnya | 3 / GND |

---

## 17. Kamus istilah

| Istilah | Artinya |
|---|---|
| cmd / Command Prompt | Jendela hitam tempat mengetik perintah |
| Alamat IP | Alamat perangkat di Wi-Fi, misalnya `192.168.43.5` |
| Port (`:5000`) | "Pintu" di laptop yang dipakai website |
| Sesi | Satu pertemuan kelas. Tap hanya dihitung saat sesi terbuka. |
| UID | Nomor pabrik yang tertanam di setiap kartu |
| Database | File `attendance.db` tempat semua data disimpan |
| Upload / flash | Mengirim program dari Arduino IDE ke ESP32 |
| Serial Monitor | Jendela di Arduino IDE yang menampilkan pesan dari ESP32 |
| Plaintext | Pesan asli yang masih terbaca |
| Ciphertext | Pesan yang sudah diacak (dienkripsi) |
| Kunci rahasia | Kode rahasia yang sama di ESP32 dan laptop, untuk mengacak dan membuka pesan |
| Nonce | Angka acak sekali pakai pada setiap pesan |
| Tag | Kode pendek pada pesan yang membuktikan pesan tidak diubah |
| AEAD | Enkripsi yang sekaligus memberi tag autentikasi |
| Kunci privat / publik | Pasangan kunci: privat untuk menandatangani (rahasia), publik untuk memeriksa (boleh diketahui) |
| Tanda tangan digital | Kode yang dibuat dengan kunci privat untuk membuktikan siapa pengirimnya |
| Replay | Serangan dengan merekam pesan sah lalu mengirimnya ulang |
| CIA | Confidentiality, Integrity, Authentication |
| Hash | Pengacakan satu arah, dipakai untuk menyimpan sandi |
| Wokwi | Situs gratis yang mensimulasikan ESP32 di browser |
