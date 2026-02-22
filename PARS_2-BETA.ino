#include <lsm6dsm.h>
#include <TinyGPSPlus.h>
#include <EEPROM.h>

// ===== Komutlar =====
String Unlock = "/unlock";
String Password = "1453";
String deUnlock = "/de-unlock";
String getID = "/getID";
String getLastLocationData = "/getLLD";
String getRisk = "/getRisk";

bool sifredurumu = 0;

// ===== GPS =====
#define GPS_RX 16
#define GPS_TX 17
HardwareSerial GPS(1);
TinyGPSPlus gps1;

// ===== Risk =====
int RiskSkore = 0;

// ===== EEPROM =====
#define EEPROM_SIZE 256
#define EEPROM_ADDR_LLD 0
#define EEPROM_ADDR_ID  150

// ===== Donanım =====
int laser_pin = 2;
int touch_pin = 4;
LSM6DSM imu1;

// ===== Zaman =====
const unsigned long OLCUM_ARALIGI = 180000;
unsigned long sonOlcum = 0;

// Donma kontrol değişkenleri
unsigned long durmaBaslangic = 0;
bool hareketVardi = false;

// ===== ID =====
char ID[16] = "25-345-YA";

// ===== Struct =====
struct KonumVeZaman {
  double enlem;
  double boylam;
  uint8_t gun;
  uint8_t ay;
  uint16_t yil;
  uint8_t saat;
  uint8_t dakika;
  uint8_t saniye;
  int riskSkor;
};

// =============================
// EEPROM ID Oku
// =============================
void EEPROM_ID_Oku() {
  EEPROM.get(EEPROM_ADDR_ID, ID);

  if (ID[0] == 0xFF || ID[0] == '\0') {
    strcpy(ID, "25-345-YA");
    EEPROM.put(EEPROM_ADDR_ID, ID);
    EEPROM.commit();
  }
}

// =============================
// Seri Komut İşleme
// =============================
void SeriKomutIsle() {

  if (Serial.available() <= 0) return;

  String serialData = Serial.readStringUntil('\n');
  serialData.trim();

  if (serialData.startsWith(Unlock)) {
    String pass = serialData.substring(Unlock.length());
    pass.trim();

    if (pass == Password) {
      Serial.println("Sifre Dogru. Kilit acildi.");
      sifredurumu = 1;
    } else {
      Serial.println("Sifre Yanlis!");
    }
    return;
  }

  if (serialData == deUnlock) {
    sifredurumu = 0;
    Serial.println("Kilit kapatildi.");
    return;
  }

  if (serialData == getID) {
    Serial.print("ID: ");
    Serial.println(ID);
    return;
  }

  if (serialData == getLastLocationData || serialData == getRisk) {

    if (!sifredurumu) {
      Serial.println("HATA: Once /unlock1453 yapmalisin.");
      return;
    }

    KonumVeZaman okunan;
    EEPROM.get(EEPROM_ADDR_LLD, okunan);

    Serial.println("---- SON VERI ----");
    Serial.print("Enlem: "); Serial.println(okunan.enlem, 6);
    Serial.print("Boylam: "); Serial.println(okunan.boylam, 6);

    Serial.print("Tarih: ");
    Serial.print(okunan.gun); Serial.print("/");
    Serial.print(okunan.ay); Serial.print("/");
    Serial.println(okunan.yil);

    Serial.print("Saat: ");
    Serial.print(okunan.saat); Serial.print(":");
    Serial.print(okunan.dakika); Serial.print(":");
    Serial.println(okunan.saniye);

    Serial.print("Risk Skoru: ");
    Serial.println(okunan.riskSkor);

    return;
  }

  Serial.println("Bilinmeyen komut!");
}

// =============================
// SETUP
// =============================
void setup() {

  Serial.begin(9600);
  imu1.begin();

  GPS.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);
  EEPROM.begin(EEPROM_SIZE);

  pinMode(laser_pin, OUTPUT);
  pinMode(touch_pin, INPUT);

  EEPROM_ID_Oku();

  Serial.println("Sistem basladi.");
}

// =============================
// LOOP
// =============================
void loop() {

  SeriKomutIsle();

  // GPS sürekli okunur
  while (GPS.available()) {
    gps1.encode(GPS.read());
  }

  // Lazer kontrol
  if (digitalRead(touch_pin) == HIGH)
    digitalWrite(laser_pin, HIGH);
  else
    digitalWrite(laser_pin, LOW);

  // ===== IMU Hareket Okuma =====
  float ax = imu1.readFloatAccelX();
  float ay = imu1.readFloatAccelY();
  float az = imu1.readFloatAccelZ();

  float toplamHareket = abs(ax) + abs(ay) + abs(az);

  // Hareket varsa
  if (toplamHareket > 0.5) {
    hareketVardi = true;
    durmaBaslangic = 0;
  }
  else {
    // Daha önce hareket vardıysa ve şimdi durduysa
    if (hareketVardi && durmaBaslangic == 0) {
      durmaBaslangic = millis();
    }

    // 10 saniye hareketsizse ve lazer kapalıysa → donma
    if (hareketVardi &&
        durmaBaslangic > 0 &&
        millis() - durmaBaslangic > 10000 &&
        digitalRead(touch_pin) == LOW) {

      RiskSkore++;
      hareketVardi = false;
      durmaBaslangic = 0;

      Serial.println("Donma algilandi! RiskSkore++");
    }
  }

  // ===== 3 Dakika Ölçüm =====
  if (millis() - sonOlcum < OLCUM_ARALIGI) return;

  if (!gps1.location.isValid()) return;
  if (!gps1.date.isValid() || !gps1.time.isValid()) return;

  sonOlcum = millis();

  KonumVeZaman olcumData;

  olcumData.enlem  = gps1.location.lat();
  olcumData.boylam = gps1.location.lng();
  olcumData.gun    = gps1.date.day();
  olcumData.ay     = gps1.date.month();
  olcumData.yil    = gps1.date.year();
  olcumData.saat   = (gps1.time.hour() + 3) % 24;
  olcumData.dakika = gps1.time.minute();
  olcumData.saniye = gps1.time.second();
  olcumData.riskSkor = RiskSkore;

  EEPROM.put(EEPROM_ADDR_LLD, olcumData);
  EEPROM.commit();

  Serial.println("Son konum ve Risk EEPROM'a yazildi.");
}