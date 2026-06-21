#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <LittleFS.h>
#include <Preferences.h>

#include <Adafruit_Sensor.h>
#include <DHT.h>
#include <Adafruit_SHT31.h>
#include <Adafruit_AHTX0.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// ================== WIFI AP ==================
const char* ap_ssid = "ESP32_SENSOR";
const char* ap_password = "12345678";

// ================== PIN ESP32 30 PIN ==================
#define I2C_SDA       21
#define I2C_SCL       22

#define DHT22_PIN     27
#define DHT_TYPE      DHT22

#define DS18B20_PIN   26
#define LM35_PIN      34

// ================== FILE ==================
const char* LOG_PATH = "/sensor_log.csv";

// ================== OBJECT ==================
WebServer server(80);
Preferences prefs;

DHT dht(DHT22_PIN, DHT_TYPE);
Adafruit_SHT31 sht30 = Adafruit_SHT31();
Adafruit_AHTX0 aht20;

OneWire oneWire(DS18B20_PIN);
DallasTemperature ds18b20(&oneWire);

// ================== SENSOR STATUS ==================
bool sht30_ok = false;
bool aht20_ok = false;

// ================== SENSOR DATA ==================
float dht22_temp = NAN;
float dht22_hum  = NAN;

float sht30_temp = NAN;
float sht30_hum  = NAN;

float aht20_temp = NAN;
float aht20_hum  = NAN;

float ds18b20_temp = NAN;

float lm35_temp = NAN;
float lm35_voltage = NAN;

// ================== LOGGER SETTINGS ==================
bool isLogging = false;

unsigned long intervalSec = 300;      // mặc định 5 phút
unsigned long intervalMs  = 300000;

unsigned long lastReadMs = 0;
unsigned long lastLogMs = 0;

uint32_t sampleCount = 0;
uint32_t bootId = 0;

// ================== SAFE STRING ==================
String valueText(float v, unsigned int digits = 2) {
  if (isnan(v)) return "NA";
  return String((double)v, digits);
}

// ================== SAVE SETTINGS ==================
void saveSettings() {
  prefs.putBool("logging", isLogging);
  prefs.putULong("interval", intervalSec);
  prefs.putUInt("sample", sampleCount);
  prefs.putUInt("boot_id", bootId);
}

// ================== LOAD SETTINGS ==================
void loadSettings() {
  isLogging = prefs.getBool("logging", false);
  intervalSec = prefs.getULong("interval", 300);
  sampleCount = prefs.getUInt("sample", 0);
  bootId = prefs.getUInt("boot_id", 0);

  if (intervalSec < 2) intervalSec = 2;
  if (intervalSec > 86400) intervalSec = 86400;

  intervalMs = intervalSec * 1000UL;

  bootId++;
  prefs.putUInt("boot_id", bootId);
}

// ================== READ LM35 ==================
float readLM35Temperature() {
  const int samples = 20;
  long sum_mV = 0;

  for (int i = 0; i < samples; i++) {
    sum_mV += analogReadMilliVolts(LM35_PIN);
    delay(5);
  }

  float avg_mV = sum_mV / (float)samples;
  lm35_voltage = avg_mV / 1000.0;

  return avg_mV / 10.0; // LM35: 10mV = 1 độ C
}

// ================== READ ALL SENSOR ==================
void readAllSensors() {
  dht22_temp = dht.readTemperature();
  dht22_hum  = dht.readHumidity();

  if (sht30_ok) {
    sht30_temp = sht30.readTemperature();
    sht30_hum  = sht30.readHumidity();

    if (isnan(sht30_temp) || isnan(sht30_hum)) {
      sht30_temp = NAN;
      sht30_hum = NAN;
    }
  }

  if (aht20_ok) {
    sensors_event_t humidity, temp;
    aht20.getEvent(&humidity, &temp);

    aht20_temp = temp.temperature;
    aht20_hum  = humidity.relative_humidity;

    if (isnan(aht20_temp) || isnan(aht20_hum)) {
      aht20_temp = NAN;
      aht20_hum = NAN;
    }
  }

  ds18b20.requestTemperatures();
  ds18b20_temp = ds18b20.getTempCByIndex(0);

  if (ds18b20_temp == DEVICE_DISCONNECTED_C || ds18b20_temp < -100) {
    ds18b20_temp = NAN;
  }

  lm35_temp = readLM35Temperature();
}

// ================== FILE HELPERS ==================
size_t getFileSize() {
  if (!LittleFS.exists(LOG_PATH)) return 0;

  File f = LittleFS.open(LOG_PATH, "r");
  if (!f) return 0;

  size_t s = f.size();
  f.close();

  return s;
}

void ensureCSVHeader() {
  if (LittleFS.exists(LOG_PATH) && getFileSize() > 0) {
    return;
  }

  File f = LittleFS.open(LOG_PATH, "w");
  if (!f) {
    Serial.println("Khong tao duoc file CSV.");
    return;
  }

  f.println("sample,boot_id,uptime_s,interval_s,DHT22_T,DHT22_H,SHT30_T,SHT30_H,AHT20_T,AHT20_H,DS18B20_T,LM35_T,LM35_V");
  f.close();
}

bool appendCSVLine() {
  ensureCSVHeader();

  File f = LittleFS.open(LOG_PATH, "a");
  if (!f) {
    Serial.println("Khong mo duoc file CSV de ghi.");
    return false;
  }

  unsigned long uptime_s = millis() / 1000UL;

  sampleCount++;

  String line = "";
  line += String(sampleCount);
  line += ",";
  line += String(bootId);
  line += ",";
  line += String(uptime_s);
  line += ",";
  line += String(intervalSec);
  line += ",";

  line += valueText(dht22_temp, 2);
  line += ",";
  line += valueText(dht22_hum, 2);
  line += ",";

  line += valueText(sht30_temp, 2);
  line += ",";
  line += valueText(sht30_hum, 2);
  line += ",";

  line += valueText(aht20_temp, 2);
  line += ",";
  line += valueText(aht20_hum, 2);
  line += ",";

  line += valueText(ds18b20_temp, 2);
  line += ",";

  line += valueText(lm35_temp, 2);
  line += ",";
  line += valueText(lm35_voltage, 3);

  f.println(line);
  f.close();

  prefs.putUInt("sample", sampleCount);

  Serial.print("Ghi mau ");
  Serial.print(sampleCount);
  Serial.print(": ");
  Serial.println(line);

  return true;
}

// ================== I2C SCANNER ==================
void scanI2C() {
  Serial.println();
  Serial.println("Dang quet I2C...");

  byte count = 0;

  for (byte address = 1; address < 127; address++) {
    Wire.beginTransmission(address);
    byte error = Wire.endTransmission();

    if (error == 0) {
      Serial.print("Tim thay I2C address: 0x");
      if (address < 16) Serial.print("0");
      Serial.println(address, HEX);
      count++;
    }
  }

  if (count == 0) {
    Serial.println("Khong tim thay thiet bi I2C nao.");
  }

  Serial.println();
}

// ================== HTML ==================
String htmlPage() {
  String page = "";

  page += "<!DOCTYPE html><html lang='vi'><head>";
  page += "<meta charset='UTF-8'>";
  page += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  page += "<title>ESP32 Sensor Logger</title>";

  page += "<style>";
  page += "body{font-family:Arial;background:#eef2f3;margin:0;padding:20px;color:#222;}";
  page += ".container{max-width:1050px;margin:auto;}";
  page += "h1{text-align:center;color:#0b5f75;}";
  page += ".ip{text-align:center;margin-bottom:20px;font-size:16px;}";
  page += ".panel,.card{background:white;border-radius:14px;padding:18px;box-shadow:0 4px 12px rgba(0,0,0,0.12);}";
  page += ".panel{margin:20px 0;}";
  page += ".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:15px;}";
  page += ".card h2{margin:0 0 12px 0;color:#0b5f75;font-size:20px;}";
  page += ".line{margin:10px 0;}";
  page += ".value{font-size:26px;font-weight:bold;}";
  page += ".unit{font-size:15px;color:#666;}";
  page += ".status{font-size:13px;color:#777;}";
  page += "input{padding:10px;border:1px solid #bbb;border-radius:8px;font-size:16px;width:130px;}";
  page += "button,a.btn{display:inline-block;margin:8px 5px;padding:11px 16px;border:0;border-radius:10px;background:#0b5f75;color:white;font-size:15px;text-decoration:none;cursor:pointer;}";
  page += "button:hover,a.btn:hover{background:#083f4e;}";
  page += ".danger{background:#b3261e!important;}";
  page += ".green{color:green;font-weight:bold;}";
  page += ".red{color:red;font-weight:bold;}";
  page += ".small{font-size:13px;color:#666;}";
  page += "</style>";

  page += "<script>";
  page += "function updateData(){";
  page += "fetch('/data').then(r=>r.json()).then(d=>{";

  page += "document.getElementById('dht22_temp').innerHTML=d.dht22_temp;";
  page += "document.getElementById('dht22_hum').innerHTML=d.dht22_hum;";

  page += "document.getElementById('sht30_temp').innerHTML=d.sht30_temp;";
  page += "document.getElementById('sht30_hum').innerHTML=d.sht30_hum;";
  page += "document.getElementById('sht30_status').innerHTML=d.sht30_status;";

  page += "document.getElementById('aht20_temp').innerHTML=d.aht20_temp;";
  page += "document.getElementById('aht20_hum').innerHTML=d.aht20_hum;";
  page += "document.getElementById('aht20_status').innerHTML=d.aht20_status;";

  page += "document.getElementById('ds18b20_temp').innerHTML=d.ds18b20_temp;";
  page += "document.getElementById('lm35_temp').innerHTML=d.lm35_temp;";
  page += "document.getElementById('lm35_voltage').innerHTML=d.lm35_voltage;";

  page += "document.getElementById('log_status').innerHTML=d.log_status;";
  page += "document.getElementById('interval_now').innerHTML=d.interval_s;";
  page += "document.getElementById('sample_count').innerHTML=d.sample_count;";
  page += "document.getElementById('boot_id').innerHTML=d.boot_id;";
  page += "document.getElementById('file_size').innerHTML=d.file_size;";
  page += "document.getElementById('fs_used').innerHTML=d.fs_used;";
  page += "document.getElementById('fs_total').innerHTML=d.fs_total;";
  page += "document.getElementById('uptime').innerHTML=d.uptime;";

  page += "});";
  page += "}";

  page += "function startLog(){";
  page += "let interval=document.getElementById('interval').value;";
  page += "fetch('/start?interval=' + interval).then(()=>updateData());";
  page += "}";

  page += "function stopLog(){";
  page += "fetch('/stop').then(()=>updateData());";
  page += "}";

  page += "function setIntervalOnly(){";
  page += "let interval=document.getElementById('interval').value;";
  page += "fetch('/set_interval?interval=' + interval).then(()=>updateData());";
  page += "}";

  page += "function deleteLog(){";
  page += "if(confirm('Xoa toan bo file CSV va reset so mau?')){fetch('/delete').then(()=>updateData());}";
  page += "}";

  page += "setInterval(updateData,2000);";
  page += "window.onload=updateData;";
  page += "</script>";

  page += "</head><body><div class='container'>";

  page += "<h1>ESP32 - Logger 5 cam bien</h1>";

  page += "<div class='ip'>WiFi ESP32: <b>";
  page += ap_ssid;
  page += "</b> | IP: <b>";
  page += WiFi.softAPIP().toString();
  page += "</b></div>";

  page += "<div class='panel'>";
  page += "<h2>Dieu khien ghi du lieu</h2>";

  page += "<div class='line'>Chu ky lay mau: ";
  page += "<input id='interval' type='number' value='300' min='2' max='86400'> giay";
  page += "</div>";

  page += "<button onclick='startLog()'>Start / Tiep tuc do</button>";
  page += "<button onclick='stopLog()'>Stop</button>";
  page += "<button onclick='setIntervalOnly()'>Chi doi chu ky</button>";
  page += "<a class='btn' href='/download'>Tai CSV</a>";
  page += "<button class='danger' onclick='deleteLog()'>Xoa CSV</button>";

  page += "<div class='line'>Trang thai: <span id='log_status'>--</span></div>";
  page += "<div class='line'>Chu ky hien tai: <b id='interval_now'>--</b> giay</div>";
  page += "<div class='line'>So mau da ghi: <b id='sample_count'>--</b></div>";
  page += "<div class='line'>Boot ID: <b id='boot_id'>--</b></div>";
  page += "<div class='line'>File CSV: <b id='file_size'>--</b> byte</div>";
  page += "<div class='line small'>LittleFS: <span id='fs_used'>--</span> / <span id='fs_total'>--</span> byte</div>";
  page += "<div class='line small'>Uptime: <span id='uptime'>--</span> giay</div>";
  page += "<div class='small'>Neu mat dien, khi cap dien lai ESP32 se tu do tiep neu truoc do dang Start.</div>";
  page += "</div>";

  page += "<div class='grid'>";

  page += "<div class='card'>";
  page += "<h2>DHT22</h2>";
  page += "<div class='line'>Nhiet do: <span class='value' id='dht22_temp'>--</span> <span class='unit'>°C</span></div>";
  page += "<div class='line'>Do am: <span class='value' id='dht22_hum'>--</span> <span class='unit'>%RH</span></div>";
  page += "<div class='status'>DATA: GPIO27</div>";
  page += "</div>";

  page += "<div class='card'>";
  page += "<h2>SHT30</h2>";
  page += "<div class='line'>Nhiet do: <span class='value' id='sht30_temp'>--</span> <span class='unit'>°C</span></div>";
  page += "<div class='line'>Do am: <span class='value' id='sht30_hum'>--</span> <span class='unit'>%RH</span></div>";
  page += "<div class='status'>Trang thai: <span id='sht30_status'>--</span></div>";
  page += "</div>";

  page += "<div class='card'>";
  page += "<h2>AHT20</h2>";
  page += "<div class='line'>Nhiet do: <span class='value' id='aht20_temp'>--</span> <span class='unit'>°C</span></div>";
  page += "<div class='line'>Do am: <span class='value' id='aht20_hum'>--</span> <span class='unit'>%RH</span></div>";
  page += "<div class='status'>Trang thai: <span id='aht20_status'>--</span></div>";
  page += "</div>";

  page += "<div class='card'>";
  page += "<h2>DS18B20</h2>";
  page += "<div class='line'>Nhiet do: <span class='value' id='ds18b20_temp'>--</span> <span class='unit'>°C</span></div>";
  page += "<div class='status'>DATA: GPIO26</div>";
  page += "</div>";

  page += "<div class='card'>";
  page += "<h2>LM35</h2>";
  page += "<div class='line'>Nhiet do: <span class='value' id='lm35_temp'>--</span> <span class='unit'>°C</span></div>";
  page += "<div class='line'>Dien ap OUT: <span class='value' id='lm35_voltage'>--</span> <span class='unit'>V</span></div>";
  page += "<div class='status'>OUT: GPIO34 ADC</div>";
  page += "</div>";

  page += "</div></div></body></html>";

  return page;
}

// ================== ROUTES ==================
void handleRoot() {
  server.send(200, "text/html", htmlPage());
}

void handleData() {
  size_t totalBytes = LittleFS.totalBytes();
  size_t usedBytes = LittleFS.usedBytes();
  size_t fileSize = getFileSize();

  String json = "{";

  json += "\"dht22_temp\":\"" + valueText(dht22_temp, 2) + "\",";
  json += "\"dht22_hum\":\""  + valueText(dht22_hum, 2)  + "\",";

  json += "\"sht30_temp\":\"" + valueText(sht30_temp, 2) + "\",";
  json += "\"sht30_hum\":\""  + valueText(sht30_hum, 2)  + "\",";
  json += "\"sht30_status\":\"";
  json += sht30_ok ? "OK" : "Khong thay";
  json += "\",";

  json += "\"aht20_temp\":\"" + valueText(aht20_temp, 2) + "\",";
  json += "\"aht20_hum\":\""  + valueText(aht20_hum, 2)  + "\",";
  json += "\"aht20_status\":\"";
  json += aht20_ok ? "OK" : "Khong thay";
  json += "\",";

  json += "\"ds18b20_temp\":\"" + valueText(ds18b20_temp, 2) + "\",";
  json += "\"lm35_temp\":\"" + valueText(lm35_temp, 2) + "\",";
  json += "\"lm35_voltage\":\"" + valueText(lm35_voltage, 3) + "\",";

  if (isLogging) {
    json += "\"log_status\":\"<span class='green'>Dang ghi du lieu</span>\",";
  } else {
    json += "\"log_status\":\"<span class='red'>Dang dung</span>\",";
  }

  json += "\"interval_s\":\"" + String(intervalSec) + "\",";
  json += "\"sample_count\":\"" + String(sampleCount) + "\",";
  json += "\"boot_id\":\"" + String(bootId) + "\",";
  json += "\"file_size\":\"" + String(fileSize) + "\",";
  json += "\"fs_used\":\"" + String(usedBytes) + "\",";
  json += "\"fs_total\":\"" + String(totalBytes) + "\",";
  json += "\"uptime\":\"" + String(millis() / 1000UL) + "\"";

  json += "}";

  server.send(200, "application/json", json);
}

void handleStart() {
  if (server.hasArg("interval")) {
    unsigned long newInterval = server.arg("interval").toInt();

    if (newInterval < 2) newInterval = 2;
    if (newInterval > 86400) newInterval = 86400;

    intervalSec = newInterval;
    intervalMs = intervalSec * 1000UL;
  }

  isLogging = true;
  lastLogMs = 0;

  saveSettings();
  ensureCSVHeader();

  server.send(200, "text/plain", "OK START");
}

void handleStop() {
  isLogging = false;
  saveSettings();

  server.send(200, "text/plain", "OK STOP");
}

void handleSetInterval() {
  if (server.hasArg("interval")) {
    unsigned long newInterval = server.arg("interval").toInt();

    if (newInterval < 2) newInterval = 2;
    if (newInterval > 86400) newInterval = 86400;

    intervalSec = newInterval;
    intervalMs = intervalSec * 1000UL;

    saveSettings();
  }

  server.send(200, "text/plain", "OK SET INTERVAL");
}

void handleDownload() {
  if (!LittleFS.exists(LOG_PATH)) {
    server.send(404, "text/plain", "Chua co file CSV.");
    return;
  }

  File f = LittleFS.open(LOG_PATH, "r");
  if (!f) {
    server.send(500, "text/plain", "Khong mo duoc file CSV.");
    return;
  }

  server.sendHeader("Content-Disposition", "attachment; filename=sensor_log.csv");
  server.streamFile(f, "text/csv");
  f.close();
}

void handleDelete() {
  if (LittleFS.exists(LOG_PATH)) {
    LittleFS.remove(LOG_PATH);
  }

  sampleCount = 0;
  prefs.putUInt("sample", sampleCount);

  ensureCSVHeader();

  server.send(200, "text/plain", "OK DELETE");
}

// ================== WIFI AP SETUP ==================
void setupWiFiAP() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(ap_ssid, ap_password);

  Serial.println();
  Serial.println("ESP32 dang phat WiFi rieng.");
  Serial.print("Ten WiFi: ");
  Serial.println(ap_ssid);
  Serial.print("Mat khau: ");
  Serial.println(ap_password);
  Serial.print("Dia chi IP: ");
  Serial.println(WiFi.softAPIP());
}

// ================== SETUP ==================
void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("ESP32 SENSOR AUTO RESUME LOGGER");

  prefs.begin("logger", false);
  loadSettings();

  if (!LittleFS.begin(true)) {
    Serial.println("Loi LittleFS.");
  } else {
    Serial.println("LittleFS OK.");
    Serial.print("Tong dung luong: ");
    Serial.println(LittleFS.totalBytes());
    Serial.print("Da dung: ");
    Serial.println(LittleFS.usedBytes());
  }

  ensureCSVHeader();

  analogReadResolution(12);
  analogSetPinAttenuation(LM35_PIN, ADC_11db);

  Wire.begin(I2C_SDA, I2C_SCL);
  delay(500);
  scanI2C();

  dht.begin();
  ds18b20.begin();

  if (sht30.begin(0x44)) {
    sht30_ok = true;
    Serial.println("SHT30 OK - address 0x44");
  } else if (sht30.begin(0x45)) {
    sht30_ok = true;
    Serial.println("SHT30 OK - address 0x45");
  } else {
    sht30_ok = false;
    Serial.println("Khong tim thay SHT30.");
  }

  if (aht20.begin()) {
    aht20_ok = true;
    Serial.println("AHT20 OK - address 0x38");
  } else {
    aht20_ok = false;
    Serial.println("Khong tim thay AHT20.");
  }

  readAllSensors();

  setupWiFiAP();

  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.on("/start", handleStart);
  server.on("/stop", handleStop);
  server.on("/set_interval", handleSetInterval);
  server.on("/download", handleDownload);
  server.on("/delete", handleDelete);

  server.begin();

  Serial.println("Web server da chay.");
  Serial.println("Ket noi WiFi ESP32_SENSOR, vao: http://192.168.4.1");

  if (isLogging) {
    Serial.println("Trang thai truoc khi mat dien: DANG DO -> Tu dong do tiep.");
  } else {
    Serial.println("Trang thai: DANG DUNG. Vao web bam Start de do.");
  }
}

// ================== LOOP ==================
void loop() {
  server.handleClient();

  unsigned long now = millis();

  // đọc live mỗi 2 giây để web cập nhật
  if (now - lastReadMs >= 2000) {
    lastReadMs = now;
    readAllSensors();

    Serial.println("========== LIVE ==========");
    Serial.print("DHT22: "); Serial.print(valueText(dht22_temp)); Serial.print(" C, "); Serial.print(valueText(dht22_hum)); Serial.println(" %");
    Serial.print("SHT30: "); Serial.print(valueText(sht30_temp)); Serial.print(" C, "); Serial.print(valueText(sht30_hum)); Serial.println(" %");
    Serial.print("AHT20: "); Serial.print(valueText(aht20_temp)); Serial.print(" C, "); Serial.print(valueText(aht20_hum)); Serial.println(" %");
    Serial.print("DS18B20: "); Serial.print(valueText(ds18b20_temp)); Serial.println(" C");
    Serial.print("LM35: "); Serial.print(valueText(lm35_temp)); Serial.print(" C, "); Serial.print(valueText(lm35_voltage, 3)); Serial.println(" V");
    Serial.print("Logging: "); Serial.println(isLogging ? "ON" : "OFF");
    Serial.println();
  }

  // nếu đang ghi, ghi theo chu kỳ
  if (isLogging) {
    if (lastLogMs == 0 || now - lastLogMs >= intervalMs) {
      lastLogMs = now;

      readAllSensors();
      appendCSVLine();
      saveSettings();
    }
  }
}