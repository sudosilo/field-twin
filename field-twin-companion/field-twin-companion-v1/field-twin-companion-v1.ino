// Field Twin Companion v1
// Dashboard for Field Twin on the Waveshare ESP32-C6-LCD-1.47 with a round GC9A01 screen (240 x 240) on top.
// It pairs with the Field Twin phone app over Bluetooth Low Energy as "FT Companion". The round screen shows the
// directions: distance to the next turn, the turn, a heading up map with the route, speed and miles to go. The board's
// own small screen works as a signal light: it flashes a color, along with the board's RGB LED, when a new turn comes
// up, when a notice arrives, on arrival, when off route, and for Field Chat. It reads the car through the OBD port over
// CAN bus (speed, engine speed, coolant, fuel, distance and odometer where the car offers them) and counts the miles
// driven from the car's own speed, and measures road roughness with an accelerometer. Position comes from the phone.
// Everything is controlled from the phone.
//
// Wiring:
//   Round GC9A01 screen soldered on the left header: RST to GPIO4, CS to GPIO3, DC to GPIO2, SDA to GPIO1,
//     SCL to GPIO0, VCC to 3V3, GND to GND. The board copies its screen clock and data onto GPIO0 and GPIO1, so both
//     screens share one SPI controller.
//   CAN transceiver board (WCMCU-230): CTX to GPIO19, CRX to GPIO20, 3V3 to GPIO18 (held high as its power), GND to GND.
//     Its CANH goes to the OBD plug's CAN high wire (blue), CANL to CAN low (yellow), and the plug's ground (black) to GND.
//   LIS3DH accelerometer board (WCMCU-LIS3DH): SDA to GPIO23, SCL to RXD (GPIO17), VCC to TXD (GPIO16, held high as its
//     power), GND to GND. A LIS3DSH or an MPU6050 (GY-521) on the same two pins works too; the board finds whichever is there.
//   The old GPS wiring on RXD and TXD is replaced by the accelerometer; USE_GPS turns the GPS code back on if it returns.

#include <Arduino_GFX_Library.h>
#include <TinyGPSPlus.h>
#include <Wire.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <math.h>
#include "driver/twai.h"
#include "driver/gpio.h"

#define FTC_VERSION "v1.7"

// Board pins, from the Waveshare ESP32-C6-LCD-1.47 schematic
#define PIN_LCD_MOSI 6
#define PIN_LCD_SCK 7
#define PIN_LCD_CS 14
#define PIN_LCD_DC 15
#define PIN_LCD_RST 21
#define PIN_LCD_BL 22

// Add-on pins
#define USE_GPS 0
#define PIN_GPS_RX 17
#define PIN_GPS_TX 16
#define GPS_BAUD 9600
#define PIN_I2C_SDA 23
#define PIN_I2C_SCL 17
#define PIN_IMU_PWR 16
#define PIN_CAN_TX 19
#define PIN_CAN_RX 20
#define PIN_CAN_PWR 18
#define PIN_RGB 8
#define MPU_ADDR 0x68
#define LIS_ADDR_A 0x1D
#define LIS_ADDR_B 0x1E
#define LIS3DH_ADDR_A 0x18
#define LIS3DH_ADDR_B 0x19

// Round screen pins
#define PIN_RND_MOSI 1
#define PIN_RND_SCK 0
#define PIN_RND_DC 2
#define PIN_RND_CS 3
#define PIN_RND_RST 4
#define RW 240

// Bluetooth names
#define BLE_NAME "FT Companion"
#define UUID_SERVICE "b2f0a001-6c1e-4f2a-9d4b-667477000001"
#define UUID_NAV "b2f0a001-6c1e-4f2a-9d4b-667477000002"
#define UUID_POS "b2f0a001-6c1e-4f2a-9d4b-667477000003"
#define UUID_ROAD "b2f0a001-6c1e-4f2a-9d4b-667477000004"
#define UUID_CAR "b2f0a001-6c1e-4f2a-9d4b-667477000005"

// Colors, light theme with Field Twin blue
#define C_WHITE 0xFFFF
#define C_INK 0x08C5
#define C_BLUE 0x0A74
#define C_PALE 0xEFBF
#define C_GREEN 0x2CE9
#define C_ORANGE 0xE3C0
#define C_RED 0xC145
#define C_GREY 0x8CB5
#define C_LINE 0xCE79

#define W 172
#define H 320

Arduino_DataBus *bus = new Arduino_ESP32SPI(PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_SCK, PIN_LCD_MOSI, GFX_NOT_DEFINED);
Arduino_GFX *panel = new Arduino_ST7789(bus, PIN_LCD_RST, 0, true, W, H, 34, 0, 34, 0);
// The small screen is only a signal light now, so it gets no canvas; it is filled with one color at a time.
// The round screen gets its own chip select and data/command pins on the same SPI controller. Its canvas stores one
// byte per pixel with a small color table, half the memory of full color, so Bluetooth keeps its room.
Arduino_DataBus *rbus = new Arduino_ESP32SPI(PIN_RND_DC, PIN_RND_CS, PIN_RND_SCK, PIN_RND_MOSI, GFX_NOT_DEFINED);
Arduino_GFX *rpanel = new Arduino_GC9A01(rbus, PIN_RND_RST, 0, true);
Arduino_Canvas_Indexed *rnd = new Arduino_Canvas_Indexed(RW, RW, rpanel);
bool roundOk = false;

TinyGPSPlus gps;
HardwareSerial GPSSerial(1);

// ---------- state ----------
struct Step { float lat; float lon; char text[64]; };
#define MAX_ROUTE 500
#define MAX_STEPS 80
#define MAX_LOCKERS 120
float routeLat[MAX_ROUTE], routeLon[MAX_ROUTE];
int routeN = 0;
Step steps[MAX_STEPS];
int stepN = 0, stepNext = 1;
bool routeActive = false;
float lockerLat[MAX_LOCKERS], lockerLon[MAX_LOCKERS];
// Streets around you, sent by the phone as simple lines. Each street is a run of points; streetStart marks where
// each run begins, and streetMajor marks the big roads, which draw thicker.
#define MAX_STREET_PTS 2400
#define MAX_STREETS 400
float streetLat[MAX_STREET_PTS], streetLon[MAX_STREET_PTS];
int streetPtN = 0;
int streetStart[MAX_STREETS];
bool streetMajor[MAX_STREETS];
int streetN = 0;
int lockerN = 0;

char turnText[96] = "";
float phoneDistNext = -1, phoneDistLeft = -1;
float distNext = -1, distLeft = -1;
int offCount = 0;
unsigned long lastOffSent = 0;
bool arrived = false;

bool haveFix = false;
double myLat = 0, myLon = 0;
float mySpeed = 0, myCourse = 0;
int mySats = 0;
double phoneLat = 0, phoneLon = 0;
unsigned long phonePosAt = 0;

bool imuOk = false;
uint8_t imuKind = 0;  // 1 MPU6050, 2 LIS3DSH, 3 LIS3DH
uint8_t imuAddr = 0;
float accMean = 1.0f;
double sqSum = 0;
float peak = 0;
int sampleN = 0;
float roughNow = 0;
float roughHist[60];
int roughIdx = 0;
unsigned long lastSample = 0, lastWindow = 0;

unsigned long strobeUntil = 0;
char notice[48] = "";
unsigned long noticeUntil = 0;
int brightness = 220;

bool bleLinked = false;
unsigned long usbSeenAt = 0;  // last command that came in over the USB cable
static bool usbLinked() { return usbSeenAt && millis() - usbSeenAt < 8000; }
BLEServer *server = nullptr;
BLECharacteristic *chPos = nullptr, *chRoad = nullptr, *chCar = nullptr;
QueueHandle_t cmdQueue;
#define CMD_LEN 240

// ---------- helpers ----------
static float metersBetween(double aLat, double aLon, double bLat, double bLon) {
  const double k = 0.017453292519943295;
  double dLat = (bLat - aLat) * k, dLon = (bLon - aLon) * k;
  double s = sin(dLat / 2) * sin(dLat / 2) + cos(aLat * k) * cos(bLat * k) * sin(dLon / 2) * sin(dLon / 2);
  return (float)(6371000.0 * 2 * atan2(sqrt(s), sqrt(1 - s)));
}

static float metersToSegment(double pLat, double pLon, double aLat, double aLon, double bLat, double bLon) {
  double k = cos(pLat * 0.017453292519943295) * 111320.0;
  double ax = (aLon - pLon) * k, ay = (aLat - pLat) * 110540.0;
  double bx = (bLon - pLon) * k, by = (bLat - pLat) * 110540.0;
  double dx = bx - ax, dy = by - ay, len = dx * dx + dy * dy;
  double t = len > 0 ? -(ax * dx + ay * dy) / len : 0;
  if (t < 0) t = 0; if (t > 1) t = 1;
  double x = ax + t * dx, y = ay + t * dy;
  return (float)sqrt(x * x + y * y);
}

static void distText(float m, char *out, size_t n) {
  if (m < 0) { snprintf(out, n, " "); return; }
  float mi = m / 1609.34f;
  if (mi >= 0.2f) snprintf(out, n, "%.1f mi", mi);
  else snprintf(out, n, "%d ft", (int)(roundf(m * 3.28084f / 50.0f) * 50));
}

// ---------- signal light ----------
// The small screen and the RGB LED flash together. A flash is a color and a number of blinks.
volatile uint16_t lightColor = 0;
volatile unsigned long lightStart = 0;
volatile int lightBlinks = 0;
static void flashLight(uint16_t color, int blinks) { lightColor = color; lightBlinks = blinks; lightStart = millis(); }

static void showNotice(const char *t, unsigned long ms) {
  strncpy(notice, t, sizeof(notice) - 1);
  notice[sizeof(notice) - 1] = 0;
  noticeUntil = millis() + ms;
  flashLight(C_BLUE, 2);
}

static bool hasPosition() { return haveFix || (phonePosAt && millis() - phonePosAt < 30000); }
static double posLat() { return haveFix ? myLat : phoneLat; }
static double posLon() { return haveFix ? myLon : phoneLon; }

static void notify(BLECharacteristic *ch, const char *msg) {
  if (usbLinked()) Serial.println(msg);
  if (!bleLinked || !ch) return;
  ch->setValue((uint8_t *)msg, strlen(msg));
  ch->notify();
}

// ---------- Bluetooth ----------
class ServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer *s) override { bleLinked = true; showNotice("phone linked", 3000); }
  void onDisconnect(BLEServer *s) override { bleLinked = false; showNotice("phone link lost", 4000); BLEDevice::startAdvertising(); }
};

// Each write is one command. The Bluetooth task only queues it; the main loop does the work.
class NavCB : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    String v = c->getValue();
    char buf[CMD_LEN];
    size_t n = v.length() < CMD_LEN - 1 ? v.length() : CMD_LEN - 1;
    memcpy(buf, v.c_str(), n);
    buf[n] = 0;
    xQueueSend(cmdQueue, buf, 0);
  }
};

static void bleStart() {
  BLEDevice::init(BLE_NAME);
  BLEDevice::setMTU(247);
  server = BLEDevice::createServer();
  server->setCallbacks(new ServerCB());
  BLEService *svc = server->createService(UUID_SERVICE);
  BLECharacteristic *nav = svc->createCharacteristic(UUID_NAV, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  nav->setCallbacks(new NavCB());
  chPos = svc->createCharacteristic(UUID_POS, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  chPos->addDescriptor(new BLE2902());
  chRoad = svc->createCharacteristic(UUID_ROAD, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  chRoad->addDescriptor(new BLE2902());
  chCar = svc->createCharacteristic(UUID_CAR, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  chCar->addDescriptor(new BLE2902());
  svc->start();
  // An advert packet holds very little. The name goes in the advert, so every phone lists it as FT Companion, and
  // the service ID goes in the scan response. Both together do not fit in one packet.
  BLEAdvertising *adv = BLEDevice::getAdvertising();
  BLEAdvertisementData ad;
  ad.setFlags(0x06);
  ad.setName(BLE_NAME);
  BLEAdvertisementData sr;
  sr.setCompleteServices(BLEUUID(UUID_SERVICE));
  adv->setAdvertisementData(ad);
  adv->setScanResponseData(sr);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();
}

// ---------- commands from the phone ----------
// R0                 clear the route
// RP|lat,lon;lat,lon add route line points
// RS|lat|lon|text    add a turn
// RG                 start following the route
// T|text             turn text from the phone
// D|meters|meters    distance to next turn and to the end, from the phone
// X                  end the route
// H|lat|lon          phone position, used when this board has no GPS fix
// L0 / L|lat|lon     clear or add locker pins
// B|0-255            screen brightness
// W0                 clear the streets
// WN|0 or WN|1       start a new street, 1 for a major road
// WP|lat,lon;...     add points to the current street
// N|text             show a short notice
// F                  Field Chat message: rainbow flash for a moment
uint32_t clockBase = 0;      // unix time from the GPS or the phone
unsigned long clockAt = 0;   // millis() when clockBase was set
float phoneHeading = 0;
unsigned long phoneHeadingAt = 0;
static void handleCommand(char *c) {
  if (c[0] == 'R' && c[1] == '0') { routeN = 0; stepN = 0; stepNext = 1; routeActive = false; arrived = false; turnText[0] = 0; return; }
  if (c[0] == 'R' && c[1] == 'P' && c[2] == '|') {
    char *p = c + 3;
    while (*p && routeN < MAX_ROUTE) {
      char *comma = strchr(p, ',');
      if (!comma) break;
      float la = atof(p), lo = atof(comma + 1);
      routeLat[routeN] = la; routeLon[routeN] = lo; routeN++;
      char *semi = strchr(comma, ';');
      if (!semi) break;
      p = semi + 1;
    }
    return;
  }
  if (c[0] == 'R' && c[1] == 'S' && c[2] == '|' && stepN < MAX_STEPS) {
    char *a = c + 3, *b = strchr(a, '|'); if (!b) return;
    char *t = strchr(b + 1, '|'); if (!t) return;
    steps[stepN].lat = atof(a); steps[stepN].lon = atof(b + 1);
    strncpy(steps[stepN].text, t + 1, sizeof(steps[stepN].text) - 1);
    steps[stepN].text[sizeof(steps[stepN].text) - 1] = 0;
    stepN++;
    return;
  }
  if (c[0] == 'R' && c[1] == 'G') { routeActive = true; arrived = false; stepNext = stepN > 1 ? 1 : 0; offCount = 0; showNotice("route started", 3000); return; }
  if (c[0] == 'T' && c[1] == '|') { strncpy(turnText, c + 2, sizeof(turnText) - 1); turnText[sizeof(turnText) - 1] = 0; return; }
  if (c[0] == 'D' && c[1] == '|') { phoneDistNext = atof(c + 2); char *b = strchr(c + 2, '|'); phoneDistLeft = b ? atof(b + 1) : -1; return; }
  if (c[0] == 'X') { routeActive = false; routeN = 0; stepN = 0; turnText[0] = 0; showNotice("route ended", 3000); return; }
  if (c[0] == 'H' && c[1] == '|') { phoneLat = atof(c + 2); char *b = strchr(c + 2, '|'); if (b) { phoneLon = atof(b + 1); phonePosAt = millis(); } return; }
  if (c[0] == 'W' && c[1] == '0') { streetN = 0; streetPtN = 0; return; }
  if (c[0] == 'W' && c[1] == 'N' && streetN < MAX_STREETS) { streetStart[streetN] = streetPtN; streetMajor[streetN] = c[3] == '1'; streetN++; return; }
  if (c[0] == 'W' && c[1] == 'P' && c[2] == '|' && streetN > 0) {
    char *p = c + 3;
    while (*p && streetPtN < MAX_STREET_PTS) {
      char *comma = strchr(p, ',');
      if (!comma) break;
      streetLat[streetPtN] = atof(p); streetLon[streetPtN] = atof(comma + 1); streetPtN++;
      char *semi = strchr(comma, ';');
      if (!semi) break;
      p = semi + 1;
    }
    return;
  }
  if (c[0] == 'L' && c[1] == '0') { lockerN = 0; return; }
  if (c[0] == 'L' && c[1] == '|' && lockerN < MAX_LOCKERS) { lockerLat[lockerN] = atof(c + 2); char *b = strchr(c + 2, '|'); if (b) { lockerLon[lockerN] = atof(b + 1); lockerN++; } return; }
  if (c[0] == 'B' && c[1] == '|') { brightness = constrain(atoi(c + 2), 10, 255); return; }
  if (c[0] == 'N' && c[1] == '|') { showNotice(c + 2, 5000); return; }
  if (c[0] == 'F') { strobeUntil = millis() + 1500; return; }
  if (c[0] == 'Z' && c[1] == '|') { clockBase = (uint32_t)atol(c + 2); clockAt = millis(); return; }
  if (c[0] == 'C' && c[1] == '|') { phoneHeading = atof(c + 2); phoneHeadingAt = millis(); return; }
}

// ---------- USB link ----------
// Plugged into the phone, the same commands arrive one per line over the USB cable, and readings go back the same way.
static char usbLine[CMD_LEN];
static int usbLen = 0;
static void usbTick() {
  while (Serial.available()) {
    int ch = Serial.read();
    if (ch < 0) break;
    if (ch == '\n' || ch == '\r') {
      if (usbLen > 0) {
        usbLine[usbLen] = 0;
        bool was = usbLinked();
        usbSeenAt = millis();
        if (!was) showNotice("phone linked by USB", 3000);
        if (strcmp(usbLine, "PING") != 0) handleCommand(usbLine);
        usbLen = 0;
      }
    } else if (usbLen < CMD_LEN - 1) usbLine[usbLen++] = (char)ch;
  }
}

// ---------- route following on the board's own GPS ----------
static void followRoute() {
  if (!routeActive || !haveFix || stepN == 0) return;
  if (stepNext >= stepN) stepNext = stepN - 1;
  float d = metersBetween(myLat, myLon, steps[stepNext].lat, steps[stepNext].lon);
  if (d < 30 && stepNext < stepN - 1) { stepNext++; d = metersBetween(myLat, myLon, steps[stepNext].lat, steps[stepNext].lon); }
  distNext = d;
  if (routeN > 1) {
    int best = 0; float bestD = 1e9;
    for (int i = 1; i < routeN; i++) {
      float s = metersToSegment(myLat, myLon, routeLat[i - 1], routeLon[i - 1], routeLat[i], routeLon[i]);
      if (s < bestD) { bestD = s; best = i; }
    }
    float left = metersBetween(myLat, myLon, routeLat[best], routeLon[best]);
    for (int i = best + 1; i < routeN; i++) left += metersBetween(routeLat[i - 1], routeLon[i - 1], routeLat[i], routeLon[i]);
    distLeft = left;
    if (bestD > 60) offCount++; else offCount = 0;
    if (offCount >= 3 && millis() - lastOffSent > 20000) {
      char m[64];
      snprintf(m, sizeof(m), "O|%.6f|%.6f", myLat, myLon);
      notify(chPos, m);
      lastOffSent = millis();
      showNotice("off route, asking phone", 4000); flashLight(C_ORANGE, 4);
    }
    float toEnd = metersBetween(myLat, myLon, routeLat[routeN - 1], routeLon[routeN - 1]);
    if (toEnd < 60 && !arrived) { arrived = true; notify(chPos, "A"); showNotice("you have arrived", 8000); flashLight(C_GREEN, 4); }
  }
}

// ---------- car, OBD over CAN bus ----------
// The board asks the car for standard OBD readings on the CAN bus, one request at a time, and listens for the
// engine computer's answers. It tries 500 kbit first, then 250 kbit, until the car answers. Speed is asked for every
// other request, and the miles driven are added up from it. Readings the car does not offer are skipped.
bool canOk = false;
uint32_t canRate = 500000;
unsigned long canStartAt = 0, canHeardAt = 0, canAskAt = 0, carSentAt = 0;
uint32_t pidMask[8];
bool pidMaskGot[8];
float carKmh = -1; int carRpm = -1; int carCoolant = -999; float carFuel = -1; long carClearKm = -1; double carOdoKm = -1;
unsigned long carSpeedAt = 0;
double carTripM = 0;
int canAskIdx = 0;
static bool carFresh() { return carSpeedAt && millis() - carSpeedAt < 3000; }
// Speed in meters a second: the car's own when it is talking, otherwise the GPS.
static float speedNow() { return carFresh() ? carKmh / 3.6f : mySpeed; }
static bool pidOk(uint8_t pid) {
  if (pid == 0x0D) return true;
  int i = (pid - 1) / 32;
  if (i < 0 || i > 7) return false;
  if (!pidMaskGot[i]) return false;
  return (pidMask[i] >> (31 - ((pid - 1) % 32))) & 1;
}
static void canStart(uint32_t rate) {
  if (canOk) { twai_stop(); twai_driver_uninstall(); canOk = false; }
  canRate = rate;
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)PIN_CAN_TX, (gpio_num_t)PIN_CAN_RX, TWAI_MODE_NORMAL);
  g.rx_queue_len = 32;
  g.tx_queue_len = 4;
  g.alerts_enabled = TWAI_ALERT_BUS_OFF | TWAI_ALERT_BUS_RECOVERED;
  twai_timing_config_t t500 = TWAI_TIMING_CONFIG_500KBITS();
  twai_timing_config_t t250 = TWAI_TIMING_CONFIG_250KBITS();
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  if (twai_driver_install(&g, rate == 250000 ? &t250 : &t500, &f) == ESP_OK) {
    if (twai_start() == ESP_OK) canOk = true; else twai_driver_uninstall();
  }
  canStartAt = millis();
}
static void canAsk(uint8_t pid) {
  twai_message_t m = {};
  m.identifier = 0x7DF;
  m.ss = 1;
  m.data_length_code = 8;
  uint8_t d[8] = { 0x02, 0x01, pid, 0x55, 0x55, 0x55, 0x55, 0x55 };
  memcpy(m.data, d, 8);
  twai_transmit(&m, 0);
}
static void carAnswer(const twai_message_t &m) {
  if (m.extd || m.identifier < 0x7E8 || m.identifier > 0x7EF || m.data_length_code < 4) return;
  if (m.data[1] != 0x41) return;
  canHeardAt = millis();
  uint8_t pid = m.data[2];
  const uint8_t *v = m.data + 3;
  if (pid % 0x20 == 0 && pid <= 0xE0 && m.data_length_code >= 7) {
    int i = pid / 0x20;
    pidMask[i] = ((uint32_t)v[0] << 24) | ((uint32_t)v[1] << 16) | ((uint32_t)v[2] << 8) | v[3];
    pidMaskGot[i] = true;
    return;
  }
  switch (pid) {
    case 0x0D: {
      float kmh = v[0];
      unsigned long now = millis();
      if (carSpeedAt && now - carSpeedAt < 2000 && carKmh >= 0) carTripM += (carKmh + kmh) / 2.0f / 3.6f * (now - carSpeedAt) / 1000.0;
      carKmh = kmh; carSpeedAt = now;
      break;
    }
    case 0x0C: carRpm = ((v[0] << 8) | v[1]) / 4; break;
    case 0x05: carCoolant = (int)v[0] - 40; break;
    case 0x2F: carFuel = v[0] * 100.0f / 255.0f; break;
    case 0x31: carClearKm = (v[0] << 8) | v[1]; break;
    case 0xA6: carOdoKm = (((uint32_t)v[0] << 24) | ((uint32_t)v[1] << 16) | ((uint32_t)v[2] << 8) | v[3]) / 10.0; break;
  }
}
static void canTick() {
  if (!canOk) { if (millis() - canStartAt > 5000) canStart(canRate); return; }
  uint32_t alerts = 0;
  if (twai_read_alerts(&alerts, 0) == ESP_OK) {
    if (alerts & TWAI_ALERT_BUS_OFF) twai_initiate_recovery();
    if (alerts & TWAI_ALERT_BUS_RECOVERED) twai_start();
  }
  twai_message_t m;
  while (twai_receive(&m, 0) == ESP_OK) carAnswer(m);
  unsigned long now = millis();
  bool talking = canHeardAt && now - canHeardAt < 5000;
  // no answer yet at this speed: try the other bus speed
  if (!talking && now - canStartAt > 4000 && (!canHeardAt || now - canHeardAt > 15000)) {
    canStart(canRate == 500000 ? 250000 : 500000);
    return;
  }
  // with the car quiet, ask slowly; with the car answering, ask about ten times a second
  if (now - canAskAt < (talking ? 100UL : 1000UL)) return;
  canAskAt = now;
  for (int i = 0; i < 7; i++) if (!pidMaskGot[i] && (i == 0 || pidOk(i * 0x20))) { canAsk(i * 0x20); return; }
  static const uint8_t others[5] = { 0x0C, 0x05, 0x2F, 0x31, 0xA6 };
  canAskIdx = (canAskIdx + 1) % 10;
  if (canAskIdx % 2 == 0) { canAsk(0x0D); return; }
  for (int k = 0; k < 5; k++) {
    uint8_t p = others[(canAskIdx / 2 + k) % 5];
    if (pidOk(p)) { canAsk(p); return; }
  }
  canAsk(0x0D);
}
// Once a second, the car readings go to the phone:
// V|km/h|rpm|coolant C|fuel percent|km since codes cleared|odometer km|miles counted since power on
static void carSend() {
  if (millis() - carSentAt < 1000) return;
  carSentAt = millis();
  if (!canHeardAt) return;
  char m[120];
  snprintf(m, sizeof(m), "V|%.0f|%d|%d|%.0f|%ld|%.1f|%.3f", carFresh() ? carKmh : -1.0f, carRpm, carCoolant, carFuel, carClearKm, carOdoKm, carTripM / 1609.344);
  notify(chCar, m);
}

// ---------- accelerometer ----------
static bool regWrite(uint8_t addr, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr); Wire.write(reg); Wire.write(val);
  return Wire.endTransmission() == 0;
}
static int regRead(uint8_t addr, uint8_t reg) {
  Wire.beginTransmission(addr); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom(addr, (uint8_t)1) != 1) return -1;
  return Wire.read();
}
// Reads one acceleration sample in g, from whichever accelerometer was found.
static bool imuRead(float &ax, float &ay, float &az) {
  if (imuKind == 1) {
    Wire.beginTransmission(imuAddr); Wire.write(0x3B);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(imuAddr, (uint8_t)6) != 6) return false;
    int16_t x = (Wire.read() << 8) | Wire.read();
    int16_t y = (Wire.read() << 8) | Wire.read();
    int16_t z = (Wire.read() << 8) | Wire.read();
    ax = x / 8192.0f; ay = y / 8192.0f; az = z / 8192.0f;
    return true;
  }
  if (imuKind == 2) {
    Wire.beginTransmission(imuAddr); Wire.write(0x28);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(imuAddr, (uint8_t)6) != 6) return false;
    int16_t x = Wire.read() | (Wire.read() << 8);
    int16_t y = Wire.read() | (Wire.read() << 8);
    int16_t z = Wire.read() | (Wire.read() << 8);
    const float k = 0.00012f;  // plus or minus four g range
    ax = x * k; ay = y * k; az = z * k;
    return true;
  }
  if (imuKind == 3) {
    // LIS3DH: the top bit of the register number asks for the six registers in a row
    Wire.beginTransmission(imuAddr); Wire.write(0xA8);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(imuAddr, (uint8_t)6) != 6) return false;
    int16_t x = Wire.read() | (Wire.read() << 8);
    int16_t y = Wire.read() | (Wire.read() << 8);
    int16_t z = Wire.read() | (Wire.read() << 8);
    const float k = 0.002f;  // high resolution, plus or minus four g, two thousandths of a g per step
    ax = (x >> 4) * k; ay = (y >> 4) * k; az = (z >> 4) * k;
    return true;
  }
  return false;
}
static void imuStart() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  for (int i = 0; i < 60; i++) roughHist[i] = 0;
  // LIS3DH answers 0x33 to its who am I register
  const uint8_t lis3dh[2] = { LIS3DH_ADDR_A, LIS3DH_ADDR_B };
  for (int i = 0; i < 2; i++) {
    if (regRead(lis3dh[i], 0x0F) == 0x33) {
      imuAddr = lis3dh[i];
      // 400 samples a second on all three axes, readings locked together, plus or minus four g, high resolution
      if (regWrite(imuAddr, 0x20, 0x77) && regWrite(imuAddr, 0x23, 0x98)) { imuKind = 3; imuOk = true; return; }
    }
  }
  // LIS3DSH answers 0x3F to its who am I register
  const uint8_t lis[2] = { LIS_ADDR_A, LIS_ADDR_B };
  for (int i = 0; i < 2; i++) {
    if (regRead(lis[i], 0x0F) == 0x3F) {
      imuAddr = lis[i];
      // 400 samples a second on all three axes, plus or minus four g, registers read in a row
      if (regWrite(imuAddr, 0x20, 0x77) && regWrite(imuAddr, 0x24, 0x08) && regWrite(imuAddr, 0x25, 0x10)) { imuKind = 2; imuOk = true; return; }
    }
  }
  int who = regRead(MPU_ADDR, 0x75);
  if (who == 0x68 || who == 0x70 || who == 0x72 || who == 0x98) {
    imuAddr = MPU_ADDR;
    if (regWrite(imuAddr, 0x6B, 0x00) && regWrite(imuAddr, 0x1C, 0x08) && regWrite(imuAddr, 0x1A, 0x03)) { imuKind = 1; imuOk = true; }
  }
}
// Samples about two hundred times a second. Each second it turns the shaking, with gravity taken out, into one
// roughness number in thousandths of a g, and sends it to the phone with the spot it was measured.
static void imuTick() {
  if (!imuOk) return;
  unsigned long now = micros();
  if (now - lastSample < 5000) return;
  lastSample = now;
  float ax, ay, az;
  if (!imuRead(ax, ay, az)) return;
  float mag = sqrtf(ax * ax + ay * ay + az * az);
  accMean += (mag - accMean) * 0.01f;
  float dev = mag - accMean;
  sqSum += dev * dev;
  if (fabsf(dev) > peak) peak = fabsf(dev);
  sampleN++;
  if (millis() - lastWindow >= 1000 && sampleN > 20) {
    roughNow = sqrtf(sqSum / sampleN) * 1000.0f;
    roughHist[roughIdx] = roughNow;
    roughIdx = (roughIdx + 1) % 60;
    if (hasPosition() && speedNow() > 2.0f) {
      char m[80];
      snprintf(m, sizeof(m), "Q|%.6f|%.6f|%d|%d|%.1f", posLat(), posLon(), (int)roughNow, (int)(peak * 1000), speedNow());
      notify(chRoad, m);
    }
    sqSum = 0; peak = 0; sampleN = 0; lastWindow = millis();
  }
}

// ---------- GPS ----------
static unsigned long lastPosSent = 0;
static const uint32_t gpsBauds[3] = { 9600, 38400, 115200 };
static int gpsBaudIdx = 0;
static unsigned long gpsBaudAt = 0;
static uint32_t gpsGoodAt = 0;
static bool gpsSwapped = false;
// Tries each common GPS speed until whole NMEA sentences come through, then stays on it. After a full round of speeds
// with nothing, it swaps the two GPS pins, so the data wires work in either order.
static void gpsTick() {
  while (GPSSerial.available()) gps.encode(GPSSerial.read());
  if (gps.passedChecksum() > gpsGoodAt) { gpsGoodAt = gps.passedChecksum(); gpsBaudAt = millis(); }
  if (millis() - gpsBaudAt > 3000) {
    gpsBaudIdx = (gpsBaudIdx + 1) % 3;
    if (gpsBaudIdx == 0 && gpsGoodAt == 0) {
      gpsSwapped = !gpsSwapped;
      GPSSerial.end();
      if (gpsSwapped) GPSSerial.begin(gpsBauds[0], SERIAL_8N1, PIN_GPS_TX, PIN_GPS_RX);
      else GPSSerial.begin(gpsBauds[0], SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
    } else GPSSerial.updateBaudRate(gpsBauds[gpsBaudIdx]);
    gpsBaudAt = millis();
  }
  if (gps.location.isUpdated()) {
    haveFix = gps.location.isValid() && gps.location.age() < 3000;
    myLat = gps.location.lat(); myLon = gps.location.lng();
    if (gps.speed.isValid()) mySpeed = gps.speed.mps();
    if (gps.course.isValid() && mySpeed > 1.5f) myCourse = gps.course.deg();
    followRoute();
  }
  if (gps.location.isValid() && gps.location.age() > 5000) haveFix = false;
  if (gps.satellites.isValid()) mySats = gps.satellites.value();
  if (gps.date.isValid() && gps.time.isValid() && gps.date.year() >= 2024 && gps.time.age() < 2000 && millis() - clockAt > 60000) {
    // days since 1970 from the calendar date
    int y = gps.date.year(), m = gps.date.month(), d = gps.date.day();
    y -= m <= 2; int era = y / 400; int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long days = (long)era * 146097 + doe - 719468;
    clockBase = (uint32_t)(days * 86400L + gps.time.hour() * 3600L + gps.time.minute() * 60L + gps.time.second());
    clockAt = millis();
  }
  if (haveFix && millis() - lastPosSent > 1000) {
    char m[96];
    snprintf(m, sizeof(m), "P|%.6f|%.6f|%.1f|%.0f|%d", myLat, myLon, mySpeed, myCourse, mySats);
    notify(chPos, m);
    lastPosSent = millis();
  }
}

// ---------- drawing ----------
// ---------- day and night ----------
// The round screen goes dark when the sun is down where you are, worked out from the clock and your position, the way
// a car dashboard does. It does not follow the phone's own dark mode.
uint16_t T_BG = C_WHITE, T_INK = C_INK, T_MINOR = C_LINE, T_MAJOR = C_GREY, T_DIM = C_GREY, T_BLUE = C_BLUE;
bool nightNow = false;
static float sunElevation(double lat, double lon, uint32_t t) {
  const double k = 0.017453292519943295;
  double d = t / 86400.0 - 10957.5;  // days since the start of the year 2000
  double g = fmod(357.529 + 0.98560028 * d, 360.0) * k;
  double q = fmod(280.459 + 0.98564736 * d, 360.0);
  double L = (q + 1.915 * sin(g) + 0.020 * sin(2 * g)) * k;
  double e = (23.439 - 0.00000036 * d) * k;
  double ra = atan2(cos(e) * sin(L), cos(L));
  double dec = asin(sin(e) * sin(L));
  double gmst = fmod(18.697374558 + 24.06570982441908 * d, 24.0) * 15.0;
  double ha = (gmst + lon) * k - ra;
  return (float)(asin(sin(lat * k) * sin(dec) + cos(lat * k) * cos(dec) * cos(ha)) / k);
}
static void themeTick() {
  if (!clockAt) return;
  uint32_t now = clockBase + (millis() - clockAt) / 1000;
  double la = hasPosition() ? posLat() : 36.1, lo = hasPosition() ? posLon() : -115.0;
  float el = sunElevation(la, lo, now);
  // a small gap between the two switch points stops it flicking back and forth at dusk
  if (!nightNow && el < -3.0f) nightNow = true;
  else if (nightNow && el > -1.0f) nightNow = false;
  if (nightNow) { T_BG = 0x0841; T_INK = 0xDEFB; T_MINOR = 0x2124; T_MAJOR = 0x52AA; T_DIM = 0x7BCF; T_BLUE = 0x3D3F; }
  else { T_BG = C_WHITE; T_INK = C_INK; T_MINOR = C_LINE; T_MAJOR = C_GREY; T_DIM = C_GREY; T_BLUE = C_BLUE; }
}

static void rndCenterText(const char *t, int y, int size, uint16_t col) {
  rnd->setTextSize(size); rnd->setTextColor(col);
  int w = strlen(t) * 6 * size;
  rnd->setCursor((RW - w) / 2, y); rnd->print(t);
}
static void rndTextAt(const char *t, int cx, int y, int size, uint16_t col) {
  rnd->setTextSize(size); rnd->setTextColor(col);
  rnd->setCursor(cx - (int)strlen(t) * 3 * size, y); rnd->print(t);
}

// Word wraps centered lines, each line with its own width so text stays inside the circle.
static void rndWrapCentered(const char *t, int y, int size, uint16_t col, const int *widths, int maxLines) {
  int lh = 8 * size + 2;
  char line[48];
  const char *p = t;
  int lines = 0;
  while (*p && lines < maxLines) {
    while (*p == ' ') p++;
    int perLine = widths[lines] / (6 * size);
    if (perLine > 44) perLine = 44;
    int len = strlen(p);
    int take = len <= perLine ? len : perLine;
    if (len > perLine) {
      int cut = take; while (cut > 0 && p[cut] != ' ') cut--;
      if (cut > 0) take = cut;
      if (lines == maxLines - 1) take = perLine - 2;
    }
    memcpy(line, p, take); line[take] = 0;
    if (lines == maxLines - 1 && (int)strlen(p) > take) { int l = strlen(line); line[l] = '.'; line[l + 1] = '.'; line[l + 2] = 0; }
    rndCenterText(line, y + lines * lh, size, col);
    p += take;
    lines++;
  }
}

// Heading up map: the way you are driving points to the top of the screen, and the scale zooms so the next turn fits.
static float mapHeading = 0;
static void drawMapRound(int cx, int cy, float aheadPx) {
  double cLat, cLon;
  if (hasPosition()) { cLat = posLat(); cLon = posLon(); }
  else if (routeN) { cLat = routeLat[0]; cLon = routeLon[0]; }
  else { rndCenterText("waiting for GPS", cy - 4, 1, T_DIM); return; }
  // Driving, the GPS course is the heading. Parked or without a GPS fix, the phone's compass says where north is.
  if (haveFix && mySpeed > 1.5f) mapHeading = myCourse;
  else if (phoneHeadingAt && millis() - phoneHeadingAt < 6000) mapHeading = phoneHeading;
  float radius = 400;
  if (routeActive && stepN && stepNext < stepN) {
    float d = metersBetween(cLat, cLon, steps[stepNext].lat, steps[stepNext].lon);
    radius = constrain(d * 1.25f, 120.0f, 4000.0f);
  }
  float mPerPx = radius / aheadPx;
  double kx = cos(cLat * 0.017453292519943295) * 111320.0;
  float h = mapHeading * 0.017453292519943295f, ch = cosf(h), sh = sinf(h);
  auto px = [&](double la, double lo, int &x, int &y) {
    float e = (float)((lo - cLon) * kx), n = (float)((la - cLat) * 110540.0);
    x = cx + (int)((e * ch - n * sh) / mPerPx);
    y = cy - (int)((e * sh + n * ch) / mPerPx);
  };
  auto off = [&](int x0, int y0, int x1, int y1) {
    return (x0 < 0 && x1 < 0) || (x0 > RW && x1 > RW) || (y0 < 0 && y1 < 0) || (y0 > RW && y1 > RW);
  };
  for (int w = 0; w < streetN; w++) {
    int a = streetStart[w], b = (w + 1 < streetN) ? streetStart[w + 1] : streetPtN;
    uint16_t col = streetMajor[w] ? T_MAJOR : T_MINOR;
    for (int i = a + 1; i < b; i++) {
      int x0, y0, x1, y1;
      px(streetLat[i - 1], streetLon[i - 1], x0, y0);
      px(streetLat[i], streetLon[i], x1, y1);
      if (off(x0, y0, x1, y1)) continue;
      // a jump longer than the screen means a dropped message joined two streets; skip it
      if (abs(x1 - x0) > RW || abs(y1 - y0) > RW) continue;
      rnd->drawLine(x0, y0, x1, y1, col);
      if (streetMajor[w]) { rnd->drawLine(x0 + 1, y0, x1 + 1, y1, col); rnd->drawLine(x0, y0 + 1, x1, y1 + 1, col); }
    }
  }
  for (int i = 0; i < lockerN; i++) {
    int x, y; px(lockerLat[i], lockerLon[i], x, y);
    if (x > 2 && x < RW - 2 && y > 2 && y < RW - 2) rnd->fillRect(x - 2, y - 2, 5, 5, C_ORANGE);
  }
  for (int i = 1; i < routeN; i++) {
    int x0, y0, x1, y1;
    px(routeLat[i - 1], routeLon[i - 1], x0, y0);
    px(routeLat[i], routeLon[i], x1, y1);
    if (off(x0, y0, x1, y1)) continue;
    for (int o = -1; o <= 1; o++) { rnd->drawLine(x0 + o, y0, x1 + o, y1, T_BLUE); rnd->drawLine(x0, y0 + o, x1, y1 + o, T_BLUE); }
  }
  if (routeActive && stepN && stepNext < stepN) {
    int x, y; px(steps[stepNext].lat, steps[stepNext].lon, x, y);
    rnd->fillCircle(x, y, 5, T_BG); rnd->drawCircle(x, y, 5, T_INK);
  }
  if (routeN > 1) {
    int x, y; px(routeLat[routeN - 1], routeLon[routeN - 1], x, y);
    rnd->fillCircle(x, y, 6, C_GREEN); rnd->drawCircle(x, y, 6, T_INK);
  }
  if (hasPosition()) {
    rnd->fillTriangle(cx, cy - 11, cx - 8, cy + 7, cx + 8, cy + 7, T_BLUE);
    rnd->drawTriangle(cx, cy - 11, cx - 8, cy + 7, cx + 8, cy + 7, T_INK);
  }
}

// Readouts that follow the rim, so the middle stays clear for the map. Angles are in degrees on the screen: right is
// zero, bottom is ninety, left is one eighty, top is two seventy.
// Writes text along a circle, each letter upright, centered on the given angle. On the top half it reads left to
// right going clockwise; on the bottom half it runs the other way so it still reads left to right.
static void rndArcText(const char *t, float angDeg, int radius, int size, uint16_t col) {
  const int c = RW / 2;
  int n = strlen(t);
  float a0 = angDeg * 0.017453292519943295f;
  bool bottom = sinf(a0) > 0;
  float step = (6.0f * size) / radius * (bottom ? -1 : 1);
  float start = a0 - step * (n - 1) / 2.0f;
  rnd->setTextSize(size); rnd->setTextColor(col);
  for (int i = 0; i < n; i++) {
    float a = start + step * i;
    int x = c + (int)(cosf(a) * radius) - 3 * size, y = c + (int)(sinf(a) * radius) - 4 * size;
    rnd->setCursor(x, y); rnd->print(t[i]);
  }
}
// A curved panel along the rim, the same shape as the edge, so readouts sit in it cleanly.
static void rimPanel(float angDeg, float spanDeg, int inner) {
  rnd->fillArc(RW / 2, RW / 2, 115, inner, angDeg - spanDeg / 2, angDeg + spanDeg / 2, T_BG);
}
// Speed: a thin blue bar along the rim that grows with speed, with the number and mph inside the curve.
static void drawSpeedAt(float angDeg) {
  bool bottom = sinf(angDeg * 0.017453292519943295f) > 0;
  rimPanel(angDeg, 56, 70);
  bool known = carFresh() || hasPosition();
  float mph = known ? speedNow() * 2.23694f : 0;
  float frac = constrain(mph / 80.0f, 0.0f, 1.0f);
  rnd->fillArc(RW / 2, RW / 2, 112, 109, angDeg - 26, angDeg + 26, T_MINOR);
  if (frac > 0.01f) {
    if (!bottom) rnd->fillArc(RW / 2, RW / 2, 112, 109, angDeg - 26, angDeg - 26 + 52 * frac, T_BLUE);
    else rnd->fillArc(RW / 2, RW / 2, 112, 109, angDeg + 26 - 52 * frac, angDeg + 26, T_BLUE);
  }
  char sp[8];
  if (known) snprintf(sp, sizeof(sp), "%d", (int)roundf(mph)); else snprintf(sp, sizeof(sp), "--");
  // the number and mph sit level inside the curved panel
  float a = angDeg * 0.017453292519943295f;
  int x = RW / 2 + (int)(cosf(a) * 88), y = RW / 2 + (int)(sinf(a) * 88);
  rndTextAt(sp, x, y - 10, 2, T_INK);
  rndTextAt("mph", x, y + 8, 1, T_DIM);
}
// Signal: three curved bars along the rim, blue when the phone is linked and grey when not, with a dot under them that
// is green with a GPS fix and red without.
static void drawSignalAt(float angDeg) {
  bool linked = bleLinked || usbLinked();
  rimPanel(angDeg, 40, 78);
  for (int i = 0; i < 3; i++) {
    int ro = 112 - i * 7;
    float half = 15 - i * 4;
    rnd->fillArc(RW / 2, RW / 2, ro, ro - 4, angDeg - half, angDeg + half, linked ? T_BLUE : T_DIM);
  }
  float a = angDeg * 0.017453292519943295f;
  rnd->fillCircle(RW / 2 + (int)(cosf(a) * 85), RW / 2 + (int)(sinf(a) * 85), 3, (haveFix || carFresh()) ? C_GREEN : C_RED);
}

static void drawRoundFrame() {
  const int c = RW / 2;
  rnd->fillArc(c, c, 119, 116, 0, 360, T_BLUE);
  if (strobeUntil > millis()) {
    static const uint16_t bands[6] = { 0xF800, 0xFD20, 0xFFE0, 0x07E0, 0x041F, 0xA81F };
    int k = (millis() / 70) % 6;
    for (int i = 0; i < 6; i++) rnd->fillArc(c, c, 119 - i * 3, 117 - i * 3, 0, 360, bands[(k + i) % 6]);
  }
  if (noticeUntil > millis()) {
    rnd->fillRoundRect(34, c + 58, RW - 68, 20, 6, T_BLUE);
    rnd->setTextSize(1); rnd->setTextColor(C_WHITE);
    char n[28]; strncpy(n, notice, 27); n[27] = 0;
    int w = strlen(n) * 6;
    rnd->setCursor((RW - w) / 2, c + 64); rnd->print(n);
  }
}

// Directions view: distance and turn in a small band at the top, the heading up map fills the rest, speed sits in
// the lower left of the rim, the signal in the lower right, and miles left along the bottom.
static void drawRoundNav() {
  const int c = RW / 2;
  char a[24], b[32];
  rnd->fillScreen(T_BG);
  drawMapRound(c, 150, 70);
  rnd->fillRect(0, 0, RW, 72, T_BG);
  rnd->drawFastHLine(40, 72, RW - 80, T_MINOR);

  const char *t = turnText;
  if (haveFix && routeActive && stepN && stepNext < stepN) t = steps[stepNext].text;
  float dn = (haveFix && distNext >= 0) ? distNext : phoneDistNext;
  float dl = (haveFix && distLeft >= 0) ? distLeft : phoneDistLeft;
  distText(dn, a, sizeof(a));
  rndCenterText(a, 22, 2, T_BLUE);
  static const int widths[2] = { 168, 186 };
  rndWrapCentered(t[0] ? t : "Getting a route", 44, 1, T_INK, widths, 2);

  drawSpeedAt(135);
  drawSignalAt(45);
  if (dl >= 0) {
    distText(dl, a, sizeof(a)); snprintf(b, sizeof(b), "%s left", a);
    rimPanel(90, 40, 98);
    rndArcText(b, 90, 106, 1, T_DIM);
  }
  drawRoundFrame();
  rnd->flush();
}

// Map view when there is no route: heading up map with small compass letters on the rim, speed in the upper left,
// signal in the upper right.
static void drawRoundGauge() {
  const int c = RW / 2;
  rnd->fillScreen(T_BG);
  drawMapRound(c, c, 100);
  float head = mapHeading;
  rnd->fillArc(c, c, 115, 102, 0, 360, T_BG);
  for (int d = 0; d < 360; d += 30) {
    float a = (d - head - 90) * 0.017453292519943295f;
    int r0 = (d % 90 == 0) ? 106 : 110;
    rnd->drawLine(c + (int)(cosf(a) * r0), c + (int)(sinf(a) * r0), c + (int)(cosf(a) * 114), c + (int)(sinf(a) * 114), T_DIM);
  }
  drawSpeedAt(225);
  drawSignalAt(315);
  if (canHeardAt && millis() - canHeardAt < 10000) {
    char b[32];
    snprintf(b, sizeof(b), "car %.1f mi", carTripM / 1609.344);
    rimPanel(90, 40, 98);
    rndArcText(b, 90, 106, 1, T_DIM);
  }
  static const char *card[4] = { "N", "E", "S", "W" };
  for (int i = 0; i < 4; i++) {
    float a = (i * 90 - head - 90) * 0.017453292519943295f;
    int x = c + (int)(cosf(a) * 98), y = c + (int)(sinf(a) * 98);
    rnd->fillCircle(x, y, 6, T_BG);
    rnd->setTextSize(1); rnd->setTextColor(i == 0 ? C_RED : T_INK);
    rnd->setCursor(x - 2, y - 3); rnd->print(card[i]);
  }
  drawRoundFrame();
  rnd->flush();
}

static void drawRound() {
  if (!roundOk) return;
  themeTick();
  if (routeActive || turnText[0]) drawRoundNav(); else drawRoundGauge();
}

// Watches for a new turn coming up and runs the signal light.
static int lastStepSeen = -1;
static uint32_t lastTurnHash = 0;
static uint16_t lightShown = 1;
static void lightTick() {
  if (routeActive || turnText[0]) {
    uint32_t hsh = 5381;
    for (const char *q = turnText; *q; q++) hsh = hsh * 33 + (uint8_t)*q;
    int st = (haveFix && routeActive) ? stepNext : -1;
    if ((st != lastStepSeen && st >= 0) || (st < 0 && hsh != lastTurnHash && turnText[0])) flashLight(C_BLUE, 3);
    lastStepSeen = st; lastTurnHash = hsh;
  } else { lastStepSeen = -1; lastTurnHash = 0; }

  uint16_t want = 0;
  unsigned long now = millis();
  if (strobeUntil > now) {
    static const uint16_t bands[6] = { 0xF800, 0xFD20, 0xFFE0, 0x07E0, 0x041F, 0xA81F };
    want = bands[(now / 120) % 6];
  } else if (lightBlinks > 0) {
    unsigned long t = now - lightStart;
    if (t < (unsigned long)lightBlinks * 400UL) want = (t % 400) < 250 ? lightColor : 0;
    else lightBlinks = 0;
  }
  if (want == lightShown) return;
  lightShown = want;
  if (want) {
    panel->fillScreen(want);
    analogWrite(PIN_LCD_BL, brightness);
    uint8_t r = ((want >> 11) & 0x1F) << 3, g = ((want >> 5) & 0x3F) << 2, bl = (want & 0x1F) << 3;
    rgbLedWrite(PIN_RGB, r / 4, g / 4, bl / 4);
  } else {
    analogWrite(PIN_LCD_BL, 0);
    panel->fillScreen(0x0000);
    rgbLedWrite(PIN_RGB, 0, 0, 0);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LCD_BL, OUTPUT);
  analogWrite(PIN_LCD_BL, 0);
  panel->begin(40000000);
  panel->fillScreen(0x0000);
  rgbLedWrite(PIN_RGB, 0, 0, 0);
  // Round screen: started after the small screen, it adds its own two pins to the same SPI controller.
  roundOk = rnd->begin(40000000);
  if (roundOk) {
    rnd->fillScreen(C_WHITE);
    rnd->fillArc(RW / 2, RW / 2, 119, 114, 0, 360, C_BLUE);
    rndCenterText("FT Companion", RW / 2 - 14, 2, C_BLUE);
    rndCenterText("firmware " FTC_VERSION, RW / 2 + 8, 1, C_GREY);
    rnd->flush();
  }
  flashLight(C_BLUE, 2);
  cmdQueue = xQueueCreate(128, CMD_LEN);
  // The CAN transceiver and the accelerometer run off two pins held high, at full drive strength.
  pinMode(PIN_CAN_PWR, OUTPUT);
  gpio_set_drive_capability((gpio_num_t)PIN_CAN_PWR, GPIO_DRIVE_CAP_3);
  digitalWrite(PIN_CAN_PWR, HIGH);
  pinMode(PIN_IMU_PWR, OUTPUT);
  gpio_set_drive_capability((gpio_num_t)PIN_IMU_PWR, GPIO_DRIVE_CAP_3);
  digitalWrite(PIN_IMU_PWR, HIGH);
  delay(30);
#if USE_GPS
  GPSSerial.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
#endif
  imuStart();
  canStart(500000);
  bleStart();
  Serial.printf("FT Companion %s ready, imu %s, can %s, round screen %s, free memory %u\n", FTC_VERSION, imuOk ? "found" : "missing", canOk ? "on" : "off", roundOk ? "on" : "off", (unsigned)ESP.getFreeHeap());
}

unsigned long lastDraw = 0;
void loop() {
  char c[CMD_LEN];
  while (xQueueReceive(cmdQueue, c, 0) == pdTRUE) handleCommand(c);
  usbTick();
#if USE_GPS
  gpsTick();
#endif
  canTick();
  carSend();
  imuTick();
  if (millis() - lastDraw > (strobeUntil > millis() ? 60UL : 200UL)) { drawRound(); lastDraw = millis(); }
  lightTick();
  delay(1);
}
