
#include <SPI.h>
#include <MFRC522.h>
#include <string.h>

#define SS_PIN 10
#define RST_PIN 9
#define BUZZER_PIN 3

MFRC522 rfid(SS_PIN, RST_PIN);
MFRC522::MIFARE_Key key;

// EDIT THE STUDENT BIOGRAPHY HERE
const char biography[] =
  "Lilypad|"
  "Student ID:20261`045|"
  "DOB:12-05-2006|"
  "Department:Computer Engineering|"
  "Address:14 Example Street|"
  "Medical:Penicillin allergy|"
  "Emergency:081234567890|"
  "Biography:Enjoys robotics and programming";

const byte FIRST_BLOCK = 4;
const byte MAX_BLOCKS = 45;
const unsigned int MAX_LENGTH = 719;

void beepSuccess() {
  tone(BUZZER_PIN, 2000, 150);
  delay(200);
}

void beepFailure() {
  for (byte i = 0; i < 3; i++) {
    tone(BUZZER_PIN, 500, 150);
    delay(250);
  }
  noTone(BUZZER_PIN);
}

void beepWaiting() {
  tone(BUZZER_PIN, 1200, 80);
  delay(120);
}

byte getDataBlock(byte index) {
  byte block = FIRST_BLOCK;

  while (index > 0) {
    block++;
    if (block % 4 != 3) {
      index--;
    }
  }

  return block;
}

bool authenticateBlock(byte block) {
  MFRC522::StatusCode status = rfid.PCD_Authenticate(
    MFRC522::PICC_CMD_MF_AUTH_KEY_A,
    block,
    &key,
    &(rfid.uid)
  );

  if (status != MFRC522::STATUS_OK) {
    Serial.print("Authentication failed: ");
    Serial.println(rfid.GetStatusCodeName(status));
    return false;
  }

  return true;
}

void finishCard() {
  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
}

void setup() {
  Serial.begin(9600);
  SPI.begin();
  rfid.PCD_Init();

  pinMode(BUZZER_PIN, OUTPUT);

  for (byte i = 0; i < 6; i++) {
    key.keyByte[i] = 0xFF;
  }

  Serial.println("=== RFID BIOGRAPHY WRITER ===");
  Serial.println("Biography is defined in the code.");
  Serial.println("Place the card on the RC522 to write.");
  Serial.print("Biography length: ");
  Serial.println(strlen(biography));
}

void loop() {
  // Validate the biography before writing
  size_t len = strlen(biography);

  if (len == 0 || len > MAX_LENGTH ||
      strchr(biography, '|') == nullptr) {
    Serial.println("Invalid biography. Check the code.");
    beepFailure();
    delay(3000);
    return;
  }

  if (!rfid.PICC_IsNewCardPresent()) return;
  if (!rfid.PICC_ReadCardSerial()) return;

  Serial.println("Card detected. Writing...");

  // Brief indication that writing has started
  beepWaiting();

  byte blocksNeeded = (len + 15) / 16;
  bool success = true;

  for (byte b = 0; b < blocksNeeded; b++) {
    byte block = getDataBlock(b);

    if (!authenticateBlock(block)) {
      success = false;
      break;
    }

    byte data[16] = {0};
    unsigned int offset = b * 16;

    for (byte i = 0; i < 16; i++) {
      if (offset + i < len) {
        data[i] = biography[offset + i];
      }
    }

    MFRC522::StatusCode status =
      rfid.MIFARE_Write(block, data, 16);

    if (status != MFRC522::STATUS_OK) {
      Serial.print("Write failed: ");
      Serial.println(rfid.GetStatusCodeName(status));
      success = false;
      break;
    }
  }

  if (success) {
    Serial.println("SUCCESS: Biography written!");
    Serial.println("One short beep = successful write.");
    beepSuccess();
  } else {
    Serial.println("FAILED: Biography not fully written.");
    beepFailure();
  }

  finishCard();

  Serial.println("Remove card before the next write.");
  delay(1500);
}
