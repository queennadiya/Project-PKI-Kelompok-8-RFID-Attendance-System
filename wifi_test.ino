/*
  WIFI TEST - uji Wi-Fi dan akses ke laptop, terpisah dari program presensi.
  Cara pakai: isi 3 baris di bawah, upload, buka Serial Monitor 115200 baud, lalu baca hasilnya.
  Ganti isinya untuk mencoba jaringan lain; baris "Firmware ini memakai Wi-Fi" membuktikan
  bahwa upload terbaru benar-benar membawa nama dan sandi yang baru.
*/
#include <WiFi.h>
#include <HTTPClient.h>

const char *WIFI_NAME     = "ISI_NAMA_WIFI";
const char *WIFI_PASSWORD = "ISI_SANDI_WIFI";
const char *SERVER_IP     = "192.168.1.10";     // alamat IPv4 laptop (ipconfig), website harus sedang berjalan

static const char *alasan(int r) {
  switch (r) {
    case 201: return "jaringan TIDAK ditemukan (nama salah, hotspot 5 GHz, atau terlalu jauh)";
    case 202: return "autentikasi gagal (sandi salah atau jenis keamanan tidak cocok)";
    case 15:  return "handshake 4 arah habis waktu (biasanya sandi salah)";
    case 203: return "ditolak saat asosiasi";
    case 205: return "gagal tersambung";
    case 8:   return "diputus oleh router/hotspot";
    default:  return "kode lain (cari 'WIFI_REASON' di dokumentasi ESP-IDF)";
  }
}

static const char *namaAuth(int a) {
  switch (a) {
    case 0: return "TERBUKA";
    case 1: return "WEP";
    case 2: return "WPA";
    case 3: return "WPA2";
    case 4: return "WPA/WPA2";
    case 5: return "WPA2-ENTERPRISE (tidak bisa dipakai)";
    case 6: return "WPA3 saja (bisa bermasalah)";
    case 7: return "WPA2/WPA3";
    default: return "lainnya";
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("\n===== WIFI TEST =====");
  Serial.printf("Firmware ini memakai Wi-Fi: '%s' (sandi %d karakter)\n", WIFI_NAME, (int)strlen(WIFI_PASSWORD));

  WiFi.persistent(false);          // jangan memakai/menyimpan Wi-Fi lama di flash
  WiFi.disconnect(true, true);     // hapus Wi-Fi yang tersimpan
  delay(500);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.onEvent([](WiFiEvent_t e, WiFiEventInfo_t info) {
    int r = info.wifi_sta_disconnected.reason;
    Serial.printf("   [putus] kode alasan %d: %s\n", r, alasan(r));
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);

  Serial.println("Memindai jaringan di sekitar ...");
  int n = WiFi.scanNetworks();
  bool ketemu = false;
  for (int i = 0; i < n; i++) {
    bool sama = WiFi.SSID(i) == String(WIFI_NAME);
    if (sama) ketemu = true;
    Serial.printf("  %s%-24s kanal %2d  %4d dBm  %s\n", sama ? "-> " : "   ", WiFi.SSID(i).c_str(), WiFi.channel(i), WiFi.RSSI(i), namaAuth(WiFi.encryptionType(i)));
  }
  Serial.println(ketemu ? "Jaringan yang dituju TERLIHAT oleh ESP32." : "Jaringan yang dituju TIDAK terlihat (periksa nama, pita 2,4 GHz, jarak).");

  Serial.println("Menyambung ...");
  WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 30000) {
    Serial.printf("   status Wi-Fi: %d (3 = tersambung, 1 = jaringan tidak ada, 4 = gagal login)\n", (int)WiFi.status());
    delay(1500);
  }
  if (WiFi.status() != WL_CONNECTED) { Serial.println("HASIL: GAGAL tersambung ke Wi-Fi."); return; }

  Serial.printf("HASIL: tersambung. IP ESP32: %s, gateway: %s, sinyal: %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.gatewayIP().toString().c_str(), WiFi.RSSI());
  Serial.println("Tiga angka pertama IP ESP32 harus sama dengan IP laptop.");

  String url = String("http://") + SERVER_IP + ":5000/login";
  HTTPClient http;
  http.setTimeout(5000);
  http.begin(url);
  int code = http.GET();
  if (code == 200) Serial.println("LAPTOP TERJANGKAU: website menjawab (200). Wi-Fi dan jaringan sudah benar.");
  else Serial.printf("LAPTOP TIDAK terjangkau (kode %d: %s). Periksa IP laptop, jaringan Private, firewall, atau isolasi perangkat.\n", code, code < 0 ? HTTPClient::errorToString(code).c_str() : "respon HTTP bukan 200");
  http.end();
}

void loop() { delay(1000); }
