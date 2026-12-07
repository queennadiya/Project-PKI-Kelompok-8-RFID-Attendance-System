# Project-PKI-Kelompok-8-RFID-Attendance-System
Jika sambung wifi gagal ikuti langkah dibawah:
- Hapus flash sekali. Di Arduino IDE: Tools > Erase All Flash Before Sketch Upload > Enabled. Upload sketch apa saja, lalu kembalikan ke Disabled.
- Upload wifi_test.ino. Isi WIFI_NAME, WIFI_PASSWORD, dan SERVER_IP (IP laptop dari ipconfig, website harus sedang jalan). Buka Serial Monitor 115200 baud. Program ini mencetak:nama dan panjang sandi yang benar-benar ada di firmware, daftar jaringan yang terlihat, dengan kanal dan jenis keamanannya, kode alasan kalau gagal, dengan artinya, apakah laptopmu terjangkau dari ESP32.
- Coba di jaringan yang selama ini gagal.
- Kalau wifi_test berhasil, upload attendance_esp32.ino yang baru, dengan config.h diisi nama, sandi, dan IP yang sama.
