// Pengukur Stres — sensor GSR + OLED SSD1306 + ESP32.
//
// Cara kerja: dua elektroda sensor GSR ditempel di dua jari. Saat stres,
// kelenjar keringat aktif, hambatan kulit turun, tegangan keluaran sensor
// naik. ESP32 membaca tegangan itu, meratakan, lalu membandingkannya
// dengan garis dasar (baseline) yang dikalibrasi saat alat dinyalakan
// atau saat tombol kalibrasi ditekan. Hasilnya berupa indeks stres 0-100
// dan level TENANG / WASPADA / STRES yang tampil di OLED. Saat level
// STRES, buzzer berbunyi tiga kali dan LED merah menyala.
//
// Wiring:
//   Sensor GSR SIG -> GPIO34 (ADC1), VCC -> 3V3, GND -> GND
//   OLED SSD1306   -> SDA GPIO21, SCL GPIO22, alamat I2C 0x3C, VCC 3V3
//   Buzzer aktif   -> GPIO25 (HIGH = bunyi), GND -> GND
//   LED merah      -> GPIO26 via resistor 220 ohm ke GND
//   Tombol kalibrasi -> GPIO15 -> GND (aktif LOW, INPUT_PULLUP)
//
// Kalibrasi: tempelkan jari dalam keadaan santai, tekan tombol sekali,
// garis dasar diperbarui. Ambang level dihitung relatif terhadap garis
// dasar, jadi alat tetap bekerja walau tiap orang beda keringatnya.

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ---------------- Konfigurasi pin ----------------
const uint8_t PIN_GSR_SIG = 34;        // keluaran analog sensor GSR (ADC1)
const uint8_t PIN_OLED_SDA = 21;       // SDA I2C OLED
const uint8_t PIN_OLED_SCL = 22;       // SCL I2C OLED
const uint8_t PIN_BUZZER = 25;         // buzzer aktif, HIGH = bunyi
const uint8_t PIN_LED_MERAH = 26;      // LED merah, HIGH = menyala
const uint8_t PIN_TOMBOL_KALIBRASI = 15;  // tombol kalibrasi garis dasar

// ---------------- Konfigurasi OLED ----------------
const uint8_t OLED_ALAMAT_I2C = 0x3C;
const uint8_t OLED_LEBAR = 128;
const uint8_t OLED_TINGGI = 64;

// ---------------- Konfigurasi pengukuran ----------------
const uint8_t JUMLAH_SAMPEL = 10;           // sampel per pembacaan
const unsigned long INTERVAL_BACA_MS = 500;  // baca sensor tiap 0,5 detik
const float FAKTOR_HALUS = 0.2f;            // bobot sampel baru (EMA)
const uint16_t NILAI_ADC_MAKSIMUM = 4095;   // ADC ESP32 12 bit
const uint16_t NILAI_ADC_MINIMUM = 0;

// Ambang level stres (persen naik dari garis dasar)
const float AMBANG_WASPADA_PERSEN = 15.0f;  // naik 15% -> WASPADA
const float AMBANG_STRES_PERSEN = 40.0f;    // naik 40% -> STRES
const float FAKTOR_INDEKS = 2.5f;           // 40% naik = indeks 100
const uint8_t INDEKS_MAKSIMUM = 100;

// Level stres
const uint8_t LEVEL_TENANG = 0;
const uint8_t LEVEL_WASPADA = 1;
const uint8_t LEVEL_STRES = 2;

// ---------------- Konfigurasi buzzer ----------------
const uint8_t JUMLAH_BEEP_STRES = 3;        // beep 3 kali saat masuk STRES
const unsigned long DURASI_BEEP_MS = 150;   // tiap beep 150 ms
const unsigned long JEDA_BEEP_MS = 150;     // jeda antar beep 150 ms

// ---------------- Konfigurasi tombol ----------------
const unsigned long WAKTU_DEBOUNCE_MS = 50;  // debounce tombol kalibrasi

Adafruit_SSD1306 oled(OLED_LEBAR, OLED_TINGGI, &Wire, -1);

// Keadaan pengukuran
float nilaiRata = 0.0f;          // nilai ADC hasil perataan (EMA)
float garisDasar = 0.0f;         // baseline saat santai
bool garisDasarSiap = false;     // true setelah kalibrasi pertama
uint8_t levelSekarang = LEVEL_TENANG;
uint8_t levelSebelumnya = LEVEL_TENANG;
uint8_t indeksStres = 0;
unsigned long waktuBacaTerakhir = 0;

// Keadaan beep stres (non-blocking, pakai millis)
uint8_t beepTersisa = 0;
bool beepMenyala = false;
unsigned long waktuBeepTerakhir = 0;

// Keadaan tombol kalibrasi (debounce)
bool keadaanTombolTerakhir = HIGH;
bool keadaanTombolStabil = HIGH;
unsigned long waktuTombolTerakhirBerubah = 0;

// ---------------- Fungsi bantu ----------------

// Baca sensor GSR: rata-rata beberapa sampel ADC mentah.
uint16_t bacaGsrMentah() {
  uint32_t jumlah = 0;
  for (uint8_t i = 0; i < JUMLAH_SAMPEL; i++) {
    jumlah += analogRead(PIN_GSR_SIG);
    delay(2);
  }
  return jumlah / JUMLAH_SAMPEL;
}

// Tentukan level dari persen kenaikan terhadap garis dasar.
uint8_t tentukanLevel(float persenNaik) {
  if (persenNaik >= AMBANG_STRES_PERSEN) {
    return LEVEL_STRES;
  }
  if (persenNaik >= AMBANG_WASPADA_PERSEN) {
    return LEVEL_WASPADA;
  }
  return LEVEL_TENANG;
}

// Nama level untuk tampil di OLED dan Serial.
const char* namaLevel(uint8_t level) {
  if (level == LEVEL_STRES) {
    return "STRES";
  }
  if (level == LEVEL_WASPADA) {
    return "WASPADA";
  }
  return "TENANG";
}

// Mulai rangkaian beep saat baru masuk level STRES.
void mulaiBeepStres() {
  beepTersisa = JUMLAH_BEEP_STRES;
  beepMenyala = false;
  waktuBeepTerakhir = millis();
}

// Jalankan pola beep tanpa menahan program (dipanggil tiap loop).
void jalankanBeep() {
  if (beepTersisa == 0 && !beepMenyala) {
    digitalWrite(PIN_BUZZER, LOW);
    return;
  }
  unsigned long sekarang = millis();
  if (beepMenyala) {
    if (sekarang - waktuBeepTerakhir >= DURASI_BEEP_MS) {
      digitalWrite(PIN_BUZZER, LOW);
      beepMenyala = false;
      beepTersisa--;
      waktuBeepTerakhir = sekarang;
    }
  } else {
    if (sekarang - waktuBeepTerakhir >= JEDA_BEEP_MS) {
      digitalWrite(PIN_BUZZER, HIGH);
      beepMenyala = true;
      waktuBeepTerakhir = sekarang;
    }
  }
}

// Tampilkan indeks, level, dan nilai mentah di OLED.
void tampilkanOled(float persenNaik) {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);

  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print("STRES METER");

  oled.setTextSize(3);
  oled.setCursor(0, 14);
  oled.print(indeksStres);

  oled.setTextSize(1);
  oled.setCursor(72, 20);
  oled.print("/100");

  oled.setTextSize(2);
  oled.setCursor(0, 42);
  oled.print(namaLevel(levelSekarang));

  oled.setTextSize(1);
  oled.setCursor(0, 56);
  oled.print("GSR ");
  oled.print((uint16_t)nilaiRata);
  oled.print("  +");
  oled.print((uint16_t)persenNaik);
  oled.print("%");

  oled.display();
}

// Kalibrasi garis dasar dari nilai rata-rata saat ini.
void kalibrasiGarisDasar() {
  garisDasar = nilaiRata;
  garisDasarSiap = true;
  Serial.print("Garis dasar dikalibrasi: ");
  Serial.println((uint16_t)garisDasar);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_LED_MERAH, OUTPUT);
  pinMode(PIN_TOMBOL_KALIBRASI, INPUT_PULLUP);
  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_LED_MERAH, LOW);

  // ADC ESP32 12 bit (0-4095), tanpa atenuasi tambahan.
  analogReadResolution(12);

  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  if (!oled.begin(SSD1306_SWITCHCAPVCC, OLED_ALAMAT_I2C)) {
    // OLED tidak ditemukan: alat tetap mengukur dan lapor via Serial.
    Serial.println("OLED tidak ditemukan, lanjut tanpa tampilan.");
  } else {
    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextSize(1);
    oled.setCursor(0, 0);
    oled.print("STRES METER");
    oled.setCursor(0, 16);
    oled.print("Tempel 2 jari");
    oled.setCursor(0, 28);
    oled.print("di sensor GSR...");
    oled.display();
  }
  Serial.println("Pengukur stres GSR siap.");
}

void loop() {
  unsigned long sekarang = millis();

  // Tombol kalibrasi (debounce): tekan = garis dasar dari bacaan saat ini.
  bool keadaanTombol = digitalRead(PIN_TOMBOL_KALIBRASI);
  if (keadaanTombol != keadaanTombolTerakhir) {
    waktuTombolTerakhirBerubah = sekarang;
  }
  if (sekarang - waktuTombolTerakhirBerubah > WAKTU_DEBOUNCE_MS) {
    if (keadaanTombol != keadaanTombolStabil) {
      keadaanTombolStabil = keadaanTombol;
      if (keadaanTombolStabil == LOW) {
        kalibrasiGarisDasar();
      }
    }
  }
  keadaanTombolTerakhir = keadaanTombol;

  // Baca sensor tiap interval, ratakan dengan EMA.
  if (sekarang - waktuBacaTerakhir >= INTERVAL_BACA_MS) {
    waktuBacaTerakhir = sekarang;
    uint16_t mentah = bacaGsrMentah();
    if (!garisDasarSiap) {
      // Kalibrasi pertama otomatis dari bacaan awal (anggap santai).
      nilaiRata = mentah;
      kalibrasiGarisDasar();
    } else {
      nilaiRata = nilaiRata * (1.0f - FAKTOR_HALUS) + mentah * FAKTOR_HALUS;
    }

    float persenNaik = 0.0f;
    if (garisDasar > 0) {
      persenNaik = (nilaiRata - garisDasar) / garisDasar * 100.0f;
      if (persenNaik < 0) {
        persenNaik = 0;
      }
    }
    indeksStres = (uint8_t)constrain(persenNaik * FAKTOR_INDEKS, 0.0f, 100.0f);
    levelSebelumnya = levelSekarang;
    levelSekarang = tentukanLevel(persenNaik);

    // Baru masuk STRES: bunyikan beep 3 kali.
    if (levelSekarang == LEVEL_STRES && levelSebelumnya != LEVEL_STRES) {
      mulaiBeepStres();
    }
    // LED merah menyala selama level STRES.
    digitalWrite(PIN_LED_MERAH,
                 levelSekarang == LEVEL_STRES ? HIGH : LOW);

    tampilkanOled(persenNaik);
    Serial.print("GSR ");
    Serial.print((uint16_t)nilaiRata);
    Serial.print("  indeks ");
    Serial.print(indeksStres);
    Serial.print("  ");
    Serial.println(namaLevel(levelSekarang));
  }

  jalankanBeep();
}
