#include <SPI.h>
#include <Wire.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <esp_random.h>
#include <MFRC522.h>
#include <LiquidCrystal_I2C.h>
#include <Ed25519.h>
#include "config.h"
#include "secrets.h"
#include "ascon128.h"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);   // Ed25519 needs more stack than the default 8 KB

#define SS_PIN     5
#define RST_PIN    27
#define BUZZER_PIN 25
#define LCD_ADDR   0x27

#define ID_BLOCK   4        // student ID is in block 4 (sector 1)
#define ID_TRAILER 7

MFRC522 rfid(SS_PIN, RST_PIN);
MFRC522::MIFARE_Key keyA;
LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);
unsigned long lastWifiTry = 0;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  #define BUZ_ID BUZZER_PIN
#else
  #define BUZ_ID 0
#endif
void buzzerInit() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(BUZZER_PIN, 2000, 8);
#else
  ledcSetup(0, 2000, 8);
  ledcAttachPin(BUZZER_PIN, 0);
#endif
}
void beep(int freq, int ms) { ledcWriteTone(BUZ_ID, freq); delay(ms); ledcWriteTone(BUZ_ID, 0); }
void beepOK()  { beep(2200, 120); }
void beepDup() { beep(1500, 80); delay(70); beep(1500, 80); }
void beepErr() { beep(400, 450); }

void show(const char *a, const char *b = "") {
  char l1[17], l2[17];
  snprintf(l1, sizeof(l1), "%-16.16s", a);
  snprintf(l2, sizeof(l2), "%-16.16s", b);
  lcd.setCursor(0, 0); lcd.print(l1);
  lcd.setCursor(0, 1); lcd.print(l2);
}
void showIdle() { show("Tap your card", WiFi.status() == WL_CONNECTED ? "WiFi OK" : "WiFi lost!"); }

void toHex(const uint8_t *in, size_t n, char *out) {
  static const char *H = "0123456789ABCDEF";
  for (size_t i = 0; i < n; i++) { out[2 * i] = H[in[i] >> 4]; out[2 * i + 1] = H[in[i] & 15]; }
  out[2 * n] = 0;
}
int hv(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
bool fromHex(const char *s, size_t nbytes, uint8_t *out) {
  for (size_t i = 0; i < nbytes; i++) {
    int h = hv(s[2 * i]), l = hv(s[2 * i + 1]);
    if (h < 0 || l < 0) return false;
    out[i] = (h << 4) | l;
  }
  return true;
}

bool asconSelfTest() {   // official known-answer test: key = nonce = 00..0F, empty message
  uint8_t k[16], n[16], out[16], z[1] = {0};
  for (int i = 0; i < 16; i++) k[i] = n[i] = i;
  ascon128::encrypt(k, n, z, 0, z, 0, out);
  const uint8_t exp[16] = {0xE3,0x55,0x15,0x9F,0x29,0x29,0x11,0xF7,0x94,0xCB,0x14,0x32,0xA0,0x10,0x3A,0x8A};
  return memcmp(out, exp, 16) == 0;
}

void wifiConnect(unsigned long maxMs) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < maxMs) delay(250);
  if (WiFi.status() == WL_CONNECTED) { Serial.print("WiFi OK, ESP32 IP: "); Serial.println(WiFi.localIP()); }
  else Serial.println("WiFi not connected");
}

// Reads the student ID from the card. Returns false if the card is unreadable or empty.
bool readStudentId(char *sid17) {
  if (rfid.PCD_Authenticate(MFRC522::PICC_CMD_MF_AUTH_KEY_A, ID_TRAILER, &keyA, &(rfid.uid)) != MFRC522::STATUS_OK) return false;
  byte buf[18]; byte sz = sizeof(buf);
  if (rfid.MIFARE_Read(ID_BLOCK, buf, &sz) != MFRC522::STATUS_OK) return false;
  memcpy(sid17, buf, 16); sid17[16] = 0;
  if (sid17[0] == 0) return false;
  for (int i = 0; sid17[i]; i++) if (!isalnum((unsigned char)sid17[i]) && sid17[i] != '-') return false;
  return true;
}

// Request : DEVICE_ID . nonce . ASCON(key, nonce, AD=DEVICE_ID, "T|studentId|uid|millis")
// Reply   : nonce2 . ASCON(key, nonce2, AD=request nonce, "STATUS|name|class|time") . EdDSA signature
//           signature covers  request nonce + reply text
bool sendTap(const char *sid, const char *uidHex, char *status, char *name, char *cls, char *when) {
  uint8_t pt[64], nonce[16], ct[64 + 16];
  int ptLen = snprintf((char *)pt, sizeof(pt), "T|%s|%s|%lu", sid, uidHex, millis());
  esp_fill_random(nonce, sizeof(nonce));
  size_t ctLen = ascon128::encrypt(ASCON_KEY, nonce, (const uint8_t *)DEVICE_ID, strlen(DEVICE_ID), pt, ptLen, ct);

  char body[24 + 1 + 32 + 1 + 2 * (64 + 16) + 1];
  int p = snprintf(body, sizeof(body), "%s.", DEVICE_ID);
  toHex(nonce, 16, body + p); p += 32; body[p++] = '.';
  toHex(ct, ctLen, body + p);

  HTTPClient http;
  http.setTimeout(5000);
  http.begin(SERVER_URL);
  http.addHeader("Content-Type", "text/plain");
  int code = http.POST((uint8_t *)body, strlen(body));
  String resp = (code == 200) ? http.getString() : String("");
  http.end();
  if (code != 200) { Serial.printf("HTTP error %d (is the laptop IP right and app.py running?)\n", code); return false; }

  int d1 = resp.indexOf('.');
  int d2 = resp.indexOf('.', d1 + 1);
  if (d1 != 32 || d2 < 0) return false;
  size_t cHexLen = d2 - d1 - 1;
  if (cHexLen < 32 || cHexLen > 2 * 160 || (cHexLen & 1)) return false;
  if (resp.length() - d2 - 1 != 128) return false;
  uint8_t rn[16], rc[160], sig[64], out[160];
  if (!fromHex(resp.c_str(), 16, rn)) return false;
  if (!fromHex(resp.c_str() + d1 + 1, cHexLen / 2, rc)) return false;
  if (!fromHex(resp.c_str() + d2 + 1, 64, sig)) return false;
  int n = ascon128::decrypt(ASCON_KEY, rn, nonce, 16, rc, cHexLen / 2, out);
  if (n < 0) { Serial.println("Reply failed ASCON authentication!"); return false; }

  uint8_t signedMsg[16 + 160];
  memcpy(signedMsg, nonce, 16); memcpy(signedMsg + 16, out, n);
  if (!Ed25519::verify(sig, ED_PUBKEY, signedMsg, 16 + n)) { Serial.println("Reply signature INVALID - not our server!"); return false; }
  out[n] = 0;

  char *f[4] = {(char *)out, NULL, NULL, NULL};          // split "STATUS|name|class|time"
  int k = 0;
  for (char *c = (char *)out; *c && k < 3; c++) if (*c == '|') { *c = 0; f[++k] = c + 1; }
  if (k != 3) return false;
  snprintf(status, 8, "%s", f[0]); snprintf(name, 24, "%s", f[1]);
  snprintf(cls, 20, "%s", f[2]);   snprintf(when, 12, "%s", f[3]);
  return true;
}

void handleCard() {
  char uidHex[21];
  toHex(rfid.uid.uidByte, rfid.uid.size, uidHex);
  Serial.printf("Card UID: %s\n", uidHex);

  MFRC522::PICC_Type type = rfid.PICC_GetType(rfid.uid.sak);
  if (type != MFRC522::PICC_TYPE_MIFARE_1K && type != MFRC522::PICC_TYPE_MIFARE_4K && type != MFRC522::PICC_TYPE_MIFARE_MINI) {
    show("Unsupported card"); beepErr(); delay(1500); return;
  }

  char sid[17];
  if (!readStudentId(sid)) { show("Card has no ID", "or read error"); beepErr(); delay(1800); return; }
  Serial.printf("Student ID on card: %s\n", sid);

  show("Sending...", sid);
  char status[8], name[24], cls[20], when[12];
  if (!sendTap(sid, uidHex, status, name, cls, when)) { show("Server error", "Try again"); beepErr(); delay(2000); return; }
  Serial.printf("Server: %s | %s | %s | %s\n", status, name, cls, when);

  if      (!strcmp(status, "OK"))     { show(name, cls); beepOK(); delay(1400); show("Present", when); delay(1200); }
  else if (!strcmp(status, "DUP"))    { show("Already tapped", when); beepDup(); delay(1800); }
  else if (!strcmp(status, "NOSESS")) { show("No class session", "is open"); beepErr(); delay(1800); }
  else if (!strcmp(status, "NOENR"))  { show("Not enrolled in", cls); beepErr(); delay(1800); }
  else if (!strcmp(status, "UNK"))    { show("Unknown student", "ID"); beepErr(); delay(1800); }
  else                                { show("Card not valid", "for this ID"); beepErr(); delay(1800); }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  lcd.init(); lcd.backlight();
  buzzerInit();
  for (byte i = 0; i < 6; i++) keyA.keyByte[i] = 0xFF;      // factory-default key
  SPI.begin();
  rfid.PCD_Init();

  show("Self-test...");
  if (!asconSelfTest()) { show("ASCON self-test", "FAILED"); Serial.println("ASCON self-test FAILED"); while (true) delay(1000); }
  byte v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  Serial.printf("MFRC522 version: 0x%02X (0x00 or 0xFF means a wiring problem)\n", v);

  show("Connecting WiFi", WIFI_SSID);
  wifiConnect(15000);
  beepOK();
  showIdle();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED && millis() - lastWifiTry > 10000) {
    lastWifiTry = millis(); WiFi.disconnect(); WiFi.begin(WIFI_SSID, WIFI_PASS); showIdle();
  }
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) { delay(30); return; }
  handleCard();
  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
  showIdle();
}