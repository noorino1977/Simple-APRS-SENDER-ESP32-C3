#include <Arduino.h>

#define AUDIO_PIN 2   // pin digital ESP32-C3 untuk output audio
#define BAUD 1200

const int MARK = 1200;   // 1
const int SPACE = 2200;  // 0
hw_timer_t *timer = NULL;

String callsign = "YD1GSE"; 
String ssid     = "-9";     // -9 mobil, -0 rumah, dll
String path     = "WIDE1"; // path standar APRS

float latitude  = -7.007938;   // contoh bandung  Posisi dalam format dd.dddd
float longitude = 107.567707;  // contoh bandung
// Simbol APRS
char symbol_table = '/';
char symbol_code  = '-'; // "-" mobil, "h" rumah, "R" repeater, dll

String comment = "ESP32C3 V/UHF RADIO";

// =================== Format Koordinat ===================
String formatAPRS(float lat, float lon, char table, char symbol, String comment) {
  // Latitude
  char ns = (lat >= 0) ? 'N' : 'S';
  lat = fabs(lat);
  int lat_deg = (int)lat;
  float lat_min = (lat - lat_deg) * 60.0;
  char lat_str[10];
  sprintf(lat_str, "%02d%05.2f%c", lat_deg, lat_min, ns);

  // Longitude
  char ew = (lon >= 0) ? 'E' : 'W';
  lon = fabs(lon);
  int lon_deg = (int)lon;
  float lon_min = (lon - lon_deg) * 60.0;
  char lon_str[11];
  sprintf(lon_str, "%03d%05.2f%c", lon_deg, lon_min, ew);

  // Format APRS string
  String aprs = "=";  aprs += lat_str;  aprs += table;  aprs += lon_str;  aprs += symbol;  aprs += comment;
  return aprs;
}

// ======== CRC-16 CCITT ========
uint16_t crc_ccitt(const uint8_t *buf, int len) {
  uint16_t crc = 0xFFFF;
  for (int i = 0; i < len; i++) {
    crc ^= buf[i];
    for (int j = 0; j < 8; j++) {
      if (crc & 0x0001)
        crc = (crc >> 1) ^ 0x8408;
      else
        crc >>= 1;
    }
  }
  return ~crc;
}
 
// ======== Encode Callsign ========
void encodeCall(uint8_t *dest, const char *call, int ssid, bool last) {
  for (int i = 0; i < 6; i++) {
    if (*call)
      dest[i] = (*call++ << 1);
    else
      dest[i] = (' ' << 1);
  }
  dest[6] = ((ssid & 0x0F) << 1) | 0x60;
  if (last) dest[6] |= 0x01;
}

// ======== Build AX.25 Frame ========
int buildAX25(uint8_t *frame) {
  uint8_t *p = frame;

  encodeCall(p, "APRS", 0, false); p += 7;
  encodeCall(p, callsign.c_str(), 7, false); p += 7;  // ganti callsign kamu
  encodeCall(p, path.c_str(), 1, true); p += 7;   //"WIDE1-1,WIDE2-1"; // path standar APRS
 
 
  *p++ = 0x03; // UI frame
  *p++ = 0xF0; // no layer 3

  String pos = formatAPRS(latitude, longitude, symbol_table, symbol_code, "-" + comment);
  const char *info = pos.c_str();//"=0614.12N/10649.11E-ESP32C3 APRS test!";

  while (*info) *p++ = *info++;

  int lenNoCRC = p - frame;
  uint16_t crc = crc_ccitt(frame, lenNoCRC);
  *p++ = crc & 0xFF;
  *p++ = (crc >> 8) & 0xFF;

  return p - frame;
}

// ======== AFSK via PWM ========
void setTone(int freq) {
  // Atur PWM (LEDC)
  ledcAttachPin(AUDIO_PIN, 0);
  ledcWriteTone(0, freq);
  ledcWrite(0, 127); // duty 50%
}

void sendAFSKBit(bool bit) {
  static bool freqState = false;
  if (!bit) freqState = !freqState; // NRZI: toggle on "0"
  int freq = freqState ? MARK : SPACE;

  setTone(freq);
  delayMicroseconds(833); // 1200 baud ≈ 833 µs per bit
}

void sendFlag() {
  uint8_t flag = 0x7E;
  for (int i = 0; i < 8; i++) {
    sendAFSKBit(flag & 0x01);
    flag >>= 1;
  }
}

void sendFrame(uint8_t *frame, int len) {
  int ones = 0;

  for (int i = 0; i < 30; i++) sendFlag(); // preamble

  for (int i = 0; i < len; i++) {
    uint8_t b = frame[i];
    for (int j = 0; j < 8; j++) {
      bool bit = b & 0x01;
      b >>= 1;

      sendAFSKBit(bit);

      if (bit) {
        ones++;
        if (ones == 5) {
          sendAFSKBit(0); // stuff 0
          ones = 0;
        }
      } else {
        ones = 0;
      }
    }
  }

  for (int i = 0; i < 3; i++) sendFlag(); // tail
  setTone(0); // stop audio
}

void setup() {
  Serial.begin(115200);
  delay(2000);
  Serial.println("APRS Sender ESP32-C3 (PWM)");

  uint8_t frame[300];
  int len = buildAX25(frame);
  sendFrame(frame, len);
  Serial.println("Frame sent");
}

void loop() {
  static unsigned long last = 0;
  if (millis() - last > 6000) {
    last = millis();
    uint8_t frame[300];
    int len = buildAX25(frame);
    sendFrame(frame, len);
    Serial.println("Frame sent again");
  }
}
