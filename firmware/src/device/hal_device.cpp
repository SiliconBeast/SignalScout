#include "hal_device.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <esp_random.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <NimBLEDevice.h>
#include <RadioLib.h>
#include <esp_sleep.h>
#include "pins.h"
#include "board.h"
#include "battery.h"
#include "i2c_dev.h"
#include "display.h"
#include "net_device.h"

using namespace ss;
namespace dev {

static Expander expander;
static FuelGauge gauge_ic;
static Haptic haptic_ic;
static Bme280 bme;
static Imu imu_ic;

// ---- buttons: seven keys + lock on the expander, SOS straight on a GPIO --------
struct Buttons : IButtons {
  uint16_t read() override {
    uint16_t in = expander.inputs(), k = 0; // keys pull the line low
    if (!(in & (1u << EXP_KEY_UP))) k |= KEY_UP;
    if (!(in & (1u << EXP_KEY_DOWN))) k |= KEY_DOWN;
    if (!(in & (1u << EXP_KEY_LEFT))) k |= KEY_LEFT;
    if (!(in & (1u << EXP_KEY_RIGHT))) k |= KEY_RIGHT;
    if (!(in & (1u << EXP_KEY_A))) k |= KEY_A;
    if (!(in & (1u << EXP_KEY_B))) k |= KEY_B;
    if (!(in & (1u << EXP_KEY_SIDE))) k |= KEY_SIDE;
    if (!(in & (1u << EXP_KEY_LOCK))) k |= KEY_LOCK;
    if (!expander.ok()) k = 0;
    if (digitalRead(PIN_KEY_SOS) == LOW) k |= KEY_SOS; // SOS never depends on the I2C bus
    return k;
  }
};
struct Led : ILed { void set(uint8_t r, uint8_t g, uint8_t b) override { if (r != r_ || g != g_ || b != b_) { r_ = r; g_ = g; b_ = b; expander.led(r, g, b); } } uint8_t r_ = 1, g_ = 1, b_ = 1; };
struct Backlight : IBacklight { void set(uint8_t pct) override { display_brightness(pct); } };
struct Gauge : IFuelGauge {
  bool read(float& v, float& soc, float& rate) override {
    uint16_t a, b, c; if (!gauge_ic.read(a, b, c)) return false;
    v = battery::vcell_volts(a); soc = battery::soc_percent(b); rate = battery::crate_pct_per_hr(c); return true;
  }
};
// Rev C7: charger PGOOD (low = valid input) and the IMU free-fall interrupt share SPARE_IO.
// On C6b the line just reads high through R30, so this falls back to "charging".
struct Charger : ICharger {
  bool charging() override { return expander.ok() && !(expander.inputs() & (1u << EXP_CHG_N)); }
  bool usb_present() override {
    if (charging()) return true;
    bool spare_low = expander.ok() && !(expander.inputs() & (1u << EXP_SPARE_IO));
    return spare_low && !imu_ic.free_fall();
  }
};
struct Haptics : IHaptics { void play(uint8_t e) override { haptic_ic.play(e); } };
struct Siren : ISiren {
  bool on_ = false;
  void set(bool on, uint16_t hz) override {
    if (on) { if (!on_) digitalWrite(PIN_SIREN_EN, HIGH); ledcWriteTone(0, hz); }
    else if (on_) { ledcWriteTone(0, 0); digitalWrite(PIN_SIREN_EN, LOW); }
    on_ = on;
  }
};
struct ImuDev : IImu { bool read(float& x, float& y, float& z) override { return imu_ic.read(x, y, z); } };
struct EnvDev : IEnv { bool read(float& t, float& h, float& p) override { return bme.read(t, h, p); } };

// ---- Wi-Fi / BLE: passive receive only --------------------------------------------
struct Wifi : IWifiScanner {
  void start(uint8_t ch) override { WiFi.scanNetworks(true /*async*/, true /*hidden*/, true /*passive*/, 110 /*ms per channel*/, ch /*0 = all*/); }
  int poll(WifiAp* out, int max) override {
    int16_t n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return -1;
    if (n < 0) return 0; // failed: report an empty scan, the service retries
    int k = 0;
    for (int i = 0; i < n && k < max; i++) {
      WifiAp& a = out[k++]; memset(&a, 0, sizeof a);
      strlcpy(a.ssid, WiFi.SSID(i).c_str(), sizeof a.ssid);
      const uint8_t* b = WiFi.BSSID(i); if (b) memcpy(a.bssid, b, 6);
      a.channel = (uint8_t)WiFi.channel(i); a.rssi = (int8_t)WiFi.RSSI(i);
      switch (WiFi.encryptionType(i)) {
        case WIFI_AUTH_OPEN: a.auth = AUTH_OPEN; break;
        case WIFI_AUTH_WEP: a.auth = AUTH_WEP; break;
        case WIFI_AUTH_WPA_PSK: a.auth = AUTH_WPA; break;
        case WIFI_AUTH_WPA2_ENTERPRISE: a.auth = AUTH_ENT; break;
        case WIFI_AUTH_WPA3_PSK: case WIFI_AUTH_WPA2_WPA3_PSK: a.auth = AUTH_WPA3; break;
        default: a.auth = AUTH_WPA2; break;
      }
    }
    WiFi.scanDelete();
    return k;
  }
};
struct Ble : IBleScanner {
  uint16_t ms_ = 0; bool pending_ = false;
  void start(uint16_t ms) override { ms_ = ms; pending_ = true; }
  int poll(BleDev* out, int max) override { // runs in the scan task, so blocking for the scan window is fine
    if (!pending_) return 0;
    pending_ = false;
    NimBLEScan* scan = NimBLEDevice::getScan();
    scan->setActiveScan(false); scan->setInterval(97); scan->setWindow(67);
    NimBLEScanResults res = scan->start((uint32_t)((ms_ + 999) / 1000), false);
    int k = 0;
    for (int i = 0; i < res.getCount() && k < max; i++) {
      NimBLEAdvertisedDevice d = res.getDevice((uint32_t)i);
      BleDev& o = out[k++]; memset(&o, 0, sizeof o);
      strlcpy(o.name, d.getName().c_str(), sizeof o.name);
      const uint8_t* a = d.getAddress().getNative(); for (int j = 0; j < 6; j++) o.addr[j] = a[5 - j];
      o.rssi = (int8_t)d.getRSSI();
      o.stable = d.getAddress().getType() == BLE_ADDR_PUBLIC || (o.addr[0] >> 6) == 3; // public or static random; the others change every few minutes
    }
    scan->clearResults();
    return k;
  }
};

// ---- GNSS (UART1) and sled link (UART0) --------------------------------------------
struct Gnss : IGnss {
  int read(uint8_t* buf, int max) override { int n = Serial1.available(); if (n > max) n = max; return n > 0 ? (int)Serial1.readBytes(buf, (size_t)n) : 0; }
  void write(const uint8_t* buf, int n) override { Serial1.write(buf, (size_t)n); }
  void reset() override { expander.out(EXP_GNSS_RST, false); delay(20); expander.out(EXP_GNSS_RST, true); }
};
struct SledLink : ISledLink {
  int read(uint8_t* buf, int max) override { int n = Serial0.available(); if (n > max) n = max; return n > 0 ? (int)Serial0.readBytes(buf, (size_t)n) : 0; }
  void write(const uint8_t* buf, int n) override { Serial0.write(buf, (size_t)n); }
  void wake(bool on) override { expander.out(EXP_SLED_WAKE, on); }
};

// ---- LoRa: SX1262 inside the E22-900M22S -------------------------------------------
static SX1262 radio = new Module(PIN_LORA_NSS, PIN_LORA_DIO1, PIN_LORA_NRST, PIN_LORA_BUSY, SPI);
struct LoRa : ILoRa {
  bool ok_ = false;
  bool begin(const LoraConfig& c) override {
    // E22: 1.8 V TCXO on DIO3, DC-DC regulator, DIO2 drives TXEN (hard-wired), RXEN on a GPIO.
    int st = radio.begin(c.freq_mhz, c.bw_khz, c.sf, c.cr, c.sync, c.power_dbm, c.preamble, 1.8f, false);
    if (st != RADIOLIB_ERR_NONE) { ok_ = false; return false; }
    radio.setDio2AsRfSwitch(true);
    radio.setRfSwitchPins(PIN_LORA_RXEN, RADIOLIB_NC);
    radio.setCRC(2);
    radio.setCurrentLimit(140.0f);
    ok_ = radio.startReceive() == RADIOLIB_ERR_NONE;
    return ok_;
  }
  void sleep() override { ok_ = false; radio.sleep(); }
  bool send(const uint8_t* buf, size_t n) override {
    if (!ok_) return false;
    int st = radio.transmit(const_cast<uint8_t*>(buf), n);
    radio.startReceive();
    return st == RADIOLIB_ERR_NONE;
  }
  int receive(uint8_t* buf, size_t max, float& rssi, float& snr) override {
    if (!ok_ || digitalRead(PIN_LORA_DIO1) == LOW) return 0; // DIO1 goes high on RX done
    size_t n = radio.getPacketLength();
    int st = (n > 0 && n <= max) ? radio.readData(buf, n) : RADIOLIB_ERR_PACKET_TOO_LONG;
    rssi = radio.getRSSI(); snr = radio.getSNR();
    radio.startReceive();
    return st == RADIOLIB_ERR_NONE ? (int)n : 0;
  }
};

// ---- microSD on the shared SPI bus ---------------------------------------------------
struct Storage : IStorage {
  bool mounted_ = false; uint32_t t_try_ = 0;
  bool mounted() override {
    sd_lock();
    if (mounted_) { if (SD.cardType() == CARD_NONE) { SD.end(); mounted_ = false; } }
    else if (!t_try_ || millis() - t_try_ >= 3000) { t_try_ = millis() | 1; mounted_ = SD.begin(PIN_SD_CS, SPI, 20000000); }
    sd_unlock(); return mounted_;
  }
  // Every card access holds the SD lock: the web console reads the card from its own task.
  bool append(const char* path, const char* line) override {
    if (!mounted_) return false;
    sd_lock(); File f = SD.open(path, FILE_APPEND); bool ok = (bool)f;
    if (ok) { f.println(line); f.close(); }
    sd_unlock(); return ok;
  }
  int read(const char* path, char* buf, int max) override {
    if (!mounted_) return -1;
    sd_lock(); File f = SD.open(path, FILE_READ); int n = -1;
    if (f) { n = (int)f.read((uint8_t*)buf, (size_t)max); f.close(); }
    sd_unlock(); return n;
  }
  bool write(const char* path, const char* data) override {
    if (!mounted_) return false;
    sd_lock(); File f = SD.open(path, FILE_WRITE); bool ok = (bool)f;
    if (ok) { f.print(data); f.close(); }
    sd_unlock(); return ok;
  }
};

// ---- small texts in the NVS partition --------------------------------------------------
struct Flash : IFlash {
  Preferences p_; bool open_ = false; SemaphoreHandle_t m_ = nullptr;
  bool wiped_ = false; void erase() override { if (!ready()) return; xSemaphoreTake(m_, portMAX_DELAY); p_.clear(); wiped_ = true; xSemaphoreGive(m_); }
  bool ready() { if (!m_) m_ = xSemaphoreCreateMutex(); if (!open_) open_ = p_.begin("signalscout", false); return open_; }
  int read(const char* key, char* buf, int max) override {
    if (!ready()) return -1;
    xSemaphoreTake(m_, portMAX_DELAY); int n = -1;
    if (p_.isKey(key)) { String s = p_.getString(key); n = (int)s.length() < max ? (int)s.length() : max; memcpy(buf, s.c_str(), (size_t)n); }
    xSemaphoreGive(m_); return n;
  }
  bool write(const char* key, const char* data) override {
    if (!ready()) return false;
    xSemaphoreTake(m_, portMAX_DELAY); bool ok = !wiped_ && p_.putString(key, data) == strlen(data); xSemaphoreGive(m_); return ok;
  }
};
static Flash flash;

struct System : ISystem {
  uint32_t random() override { return esp_random(); }
  bool crashed() override { switch (esp_reset_reason()) { case ESP_RST_PANIC: case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: case ESP_RST_BROWNOUT: return true; default: return false; } }
  bool went_back() override { // the bootloader gave up on an update: say so once per failed version
    const esp_partition_t* bad = esp_ota_get_last_invalid_partition(); esp_app_desc_t d; if (!bad || esp_ota_get_partition_description(bad, &d) != ESP_OK) return false;
    char now[17], was[17] = {0}; for (int i = 0; i < 8; i++) sprintf(now + 2 * i, "%02x", d.app_elf_sha256[i]);
    int n = flash.read("bad_fw", was, 16); if (n == 16 && !strcmp(now, was)) return false;
    flash.write("bad_fw", now); return true;
  }
  uint16_t node_id() override { // low 16 bits of the factory MAC (bytes 4 and 5)
    uint64_t mac = ESP.getEfuseMac(); uint16_t id = (uint16_t)((((mac >> 32) & 0xFF) << 8) | ((mac >> 40) & 0xFF));
    return (id == 0 || id == 0xFFFF) ? 0x5353 : id;
  }
  void deep_sleep() override {
    ota_mark_good(); // switched off on purpose: a fresh update that got this far is fine, or waking up would undo it
    display_sleep();
    expander.out(EXP_DISP_PWR_EN, false); expander.out(EXP_SLED_WAKE, false); expander.led(0, 0, 0);
    radio.sleep();
    digitalWrite(PIN_HAPTIC_EN, LOW); digitalWrite(PIN_SIREN_EN, LOW);
    expander.inputs(); // reading the inputs releases EXP_INT
    // Wake on any key (expander interrupt, active low) or the SOS button.
    esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_EXP_INT, 0);
    esp_sleep_enable_ext1_wakeup(1ULL << PIN_KEY_SOS, ESP_EXT1_WAKEUP_ANY_LOW);
    esp_deep_sleep_start();
  }
};

static Buttons buttons; static Led led; static Backlight backlight; static Gauge gauge; static Charger charger; static Haptics haptics;
static Siren siren; static ImuDev imu; static EnvDev env; static Wifi wifi; static Ble ble; static Gnss gnss; static LoRa lora;
static SledLink sled; static Storage storage; static System sys;

uint32_t hal_begin(Hal& hal) {
  uint32_t faults = 0;
  pinMode(PIN_KEY_SOS, INPUT); pinMode(PIN_EXP_INT, INPUT); pinMode(PIN_DISP_TE, INPUT); pinMode(PIN_TP_INT, INPUT);
  pinMode(PIN_SIREN_EN, OUTPUT); digitalWrite(PIN_SIREN_EN, LOW);
  ledcSetup(0, 2700, 8); ledcAttachPin(PIN_SIREN_PWM, 0); ledcWriteTone(0, 0);
  // Keep every chip-select on the shared SPI bus high before any of them is initialised.
  pinMode(PIN_LORA_NSS, OUTPUT); digitalWrite(PIN_LORA_NSS, HIGH);
  pinMode(PIN_SD_CS, OUTPUT); digitalWrite(PIN_SD_CS, HIGH);
  pinMode(PIN_LORA_DIO1, INPUT);

  i2c_begin();
  if (!expander.begin()) faults |= F_EXPANDER; // also switches the display rail on
  delay(30);
  if (!display_begin()) faults |= F_DISPLAY;
  else if (!touch_begin()) faults |= F_TOUCH;
  if (!gauge_ic.begin()) faults |= F_GAUGE;
  if (!haptic_ic.begin()) faults |= F_HAPTIC;
  if (!bme.begin()) faults |= F_BME;
  if (!imu_ic.begin()) faults |= F_IMU;

  SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI);
  if (!storage.mounted()) faults |= F_SD;

  Serial1.setRxBufferSize(1024);
  Serial1.begin(SS_GNSS_BAUD, SERIAL_8N1, PIN_GNSS_TXD /* module TXD -> our RX */, PIN_GNSS_RXD /* our TX -> module RXD */);
  Serial0.setRxBufferSize(2048);
  Serial0.begin(SS_SLED_BAUD, SERIAL_8N1, PIN_SLED_RX, PIN_SLED_TX);
  gnss.reset();

  // Station mode for passive scans. It joins a network only when the user turns Wi-Fi on (NetSvc),
  // and runs a hotspot only while the web console is open.
  WiFi.mode(WIFI_STA); WiFi.disconnect(); WiFi.setAutoReconnect(false);
  NimBLEDevice::init("");

  hal.buttons = &buttons; hal.led = &led; hal.backlight = &backlight; hal.gauge = &gauge; hal.charger = &charger; hal.haptics = &haptics;
  hal.siren = &siren; hal.imu = &imu; hal.env = &env; hal.wifi = &wifi; hal.ble = &ble; hal.gnss = &gnss; hal.lora = &lora;
  hal.sled = &sled; hal.storage = &storage; hal.sys = &sys; hal.net = net_device(); hal.flash = &flash; hal.faults = faults;
  return faults;
}
}
