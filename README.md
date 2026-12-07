# Pengukur Stres GSR + OLED — ESP32

Tidak sadar lagi stres? Keringat jarimu membocorkannya. Alat kecil ini
mengukur tingkat stresmu dari keringat kulit: dua elektroda sensor GSR
ditempel di dua jari, ESP32 membaca tegangan sensor, menghitung indeks
stres 0–100 terhadap garis dasarmu, dan menampilkannya di OLED bersama
level TENANG / WASPADA / STRES. Saat level STRES, buzzer berbunyi tiga
kali dan LED merah menyala — tanda waktunya istirahat.

Video penjelasan (60 detik):
https://www.youtube.com/shorts/xKhLjd6df_w

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat |
| Sensor GSR (Grove) | Dua elektroda jari, keluaran analog |
| OLED SSD1306 128x64 I2C (0x3C) | Tampil indeks + level stres |
| Buzzer aktif | Bunyi 3x saat level STRES |
| LED merah + resistor 220 Ω | Menyala selama level STRES |
| Tombol | Kalibrasi garis dasar (INPUT_PULLUP) |

## Wiring

| Dari | Ke |
|---|---|
| Sensor GSR SIG | ESP32 GPIO34 (ADC1) |
| Sensor GSR VCC | ESP32 3V3 |
| OLED SDA | ESP32 GPIO21 |
| OLED SCL | ESP32 GPIO22 |
| OLED VCC | ESP32 3V3 |
| Buzzer + | ESP32 GPIO25 (HIGH = bunyi) |
| LED merah anoda | ESP32 GPIO26 via resistor 220 Ω |
| Tombol kalibrasi | ESP32 GPIO15 → GND |
| Semua GND | Digabung |

Skema lengkap: [schematic.png](schematic.png)

## Cara kerja

1. Tempelkan dua jari (telunjuk + tengah) pada dua elektroda sensor GSR.
2. Saat stres, kelenjar keringat aktif, hambatan kulit turun, tegangan
   keluaran sensor naik.
3. ESP32 membaca tegangan tiap 0,5 detik (rata-rata 10 sampel, lalu
   diratakan lagi dengan EMA) dan membandingkannya dengan garis dasar.
4. Indeks stres 0–100 dihitung dari persen kenaikan terhadap garis
   dasar: naik 15% ke atas = WASPADA, naik 40% ke atas = STRES
   (indeks 100 pada kenaikan 40%).
5. OLED menampilkan indeks besar, level, nilai GSR mentah, dan persen
   kenaikan. Buzzer berbunyi 3x saat baru masuk STRES, LED merah
   menyala selama STRES.

## Kalibrasi (penting!)

Garis dasar (baseline) tiap orang berbeda karena keringat tiap orang
beda. Alat mengkalibrasi otomatis dari bacaan pertama saat dinyalakan
(anggap keadaan santai). Untuk hasil yang lebih akurat: tempelkan jari
dalam keadaan santai, lalu tekan tombol kalibrasi sekali — garis dasar
diperbarui dari bacaan saat itu. Ulangi kalibrasi kapan pun, misal
setelah tangan berkeringat karena panas, bukan karena stres.

Catatan: alat ini BUKAN alat medis. Angkanya menunjukkan perubahan
keringat kulit relatif terhadap keadaan santaimu, bukan diagnosis
stres klinis.

## Konfigurasi (di awal sketch)

- `AMBANG_WASPADA_PERSEN` (15) — persen naik dari garis dasar untuk level WASPADA.
- `AMBANG_STRES_PERSEN` (40) — persen naik dari garis dasar untuk level STRES.
- `FAKTOR_INDEKS` (2.5) — pengali persen naik menjadi indeks 0–100.
- `INTERVAL_BACA_MS` (500) — baca sensor tiap 0,5 detik.
- `JUMLAH_SAMPEL` (10) — sampel ADC yang dirata-rata tiap pembacaan.
- `PIN_GSR_SIG` (34), `PIN_BUZZER` (25), `PIN_LED_MERAH` (26),
  `PIN_TOMBOL_KALIBRASI` (15), OLED SDA 21 / SCL 22, alamat 0x3C.

## Library yang dibutuhkan

| Library | Versi | Keterangan |
|---|---|---|
| Adafruit SSD1306 | 2.5.18 | OLED 128x64 I2C |
| Adafruit GFX Library | 2.0.0 | Grafis OLED (dependensi SSD1306) |
| Adafruit BusIO | — | Bus I2C/SPI (dependensi SSD1306) |

Semua library di atas juga tersedia sebagai ZIP di folder [`libraries/`](libraries/)
— install lewat Arduino IDE: Sketch → Include Library → Add .ZIP Library.

## Compile

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 PengukurStresGsrOled
```

Terverifikasi 7 Des 2026: sketch 336.509 byte (25% flash),
RAM 24.912 byte (7%), ESP32 core 4.0.0.

## Lisensi

MIT — lihat [LICENSE](LICENSE).
