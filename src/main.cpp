#include <Arduino.h> // <-- BẮT BUỘC CHO PLATFORMIO

/*
 * DỰ ÁN CẢNH BÁO GAS & NHIỆT ĐỘ (IoT)
 * * TÍCH HỢP: Màn hình OLED
 * * ĐÃ BỎ: PIR, Relay, và Lệnh đọc từ ThingSpeak
 */

// --- THƯ VIỆN CƠ BẢN ---
#include <WiFi.h>
#include "ThingSpeak.h"
#include "DHT.h" 
#include <Adafruit_Sensor.h> 

// --- THƯ VIỆN CHO MÀN HÌNH OLED ---
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// --- KHAI BÁO HÀM (PROTOTYPES) ---
void handleWiFiReconnect();
void readSensorsAndProcessLogic();
void updateStatusOnTransition(int newLevel);
void handleActuators(unsigned long currentTime);
void updateOLED();
void sendDataToThingSpeak();

// --- CẤU HÌNH MÀN HÌNH ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET    -1
#define SCREEN_ADDRESS 0x3C 
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// --- 1. CẤU HÌNH WIFI ---
// !! THAY WIFI THẬT NẾU DÙNG MẠCH THẬT !!
const char* WIFI_SSID = "Wokwi-GUEST"; 
const char* WIFI_PASS = "";
// const char* WIFI_SSID = "TEN_WIFI_NHA_BAN";
// const char* WIFI_PASS = "MAT_KHAU_WIFI";

// --- 2. CẤU HÌNH THINGSPEAK ---
unsigned long myChannelNumber = 3142655; 
const char * myWriteAPIKey = "DELDWO1BICWZQOZA"; 

// --- 3. CẤU HÌNH CHÂN CẢM BIẾN & THIẾT BỊ ---
const int MQ2_PIN = 34;
const int DHT_PIN = 27;
const int BUZZER_PIN = 13; 
const int LED_GREEN = 2;
const int LED_YELLOW = 4;
const int LED_RED = 16;
// I2C: SDA=21, SCL=22

#define DHTTYPE DHT22

// --- 4. KHAI BÁO ĐỐI TƯỢNG ---
DHT dht(DHT_PIN, DHTTYPE);
WiFiClient client;

// --- 5. BIẾN THỜI GIAN VÀ NGƯỠNG CẢNH BÁO ---
unsigned long lastSensorReadTime = 0;
const long SENSOR_READ_INTERVAL = 2000; 

unsigned long lastSendTime = 0;
const long sendInterval = 30000; 

unsigned long lastBlinkTime = 0;
const long BLINK_INTERVAL = 500; 
unsigned long lastDisplayTime = 0;
const long DISPLAY_INTERVAL = 1000; 

// Ngưỡng cảnh báo
const int MQ2_WARNING_THRESHOLD = 1500; 
const int MQ2_DANGER_THRESHOLD = 2500; 
const float TEMP_WARNING_THRESHOLD = 35.0; 
const float TEMP_DANGER_THRESHOLD = 45.0;

// --- 6. BIẾN TRẠNG THÁI ---
int currentDangerLevel = 0; 
bool isYellowLedOn = false;

// --- 7. BIẾN LƯU TRỮ GIÁ TRỊ CẢM BIẾN ---
int mq2_value = 0;
float temperature = 0;
float humidity = 0;

void setup() {
  Serial.begin(115200);

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_YELLOW, OUTPUT);
  pinMode(LED_RED, OUTPUT);

  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(LED_GREEN, LOW);
  digitalWrite(LED_YELLOW, LOW);
  digitalWrite(LED_RED, LOW);

  dht.begin();
  Wire.begin();
  if(!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println(F("Khong tim thay man hinh SSD1306"));
  }
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0,0);
  display.println("He thong khoi dong...");
  display.display();
  delay(1000);
  
  handleWiFiReconnect(); 
  ThingSpeak.begin(client); 

  updateStatusOnTransition(0); 
  updateOLED(); 
}

void loop() {
  unsigned long currentTime = millis(); 

  if (WiFi.status() != WL_CONNECTED) {
    handleWiFiReconnect();
  }

  if (currentTime - lastSensorReadTime > SENSOR_READ_INTERVAL) {
    readSensorsAndProcessLogic();
    lastSensorReadTime = currentTime;
  }
  if (currentTime - lastSendTime > sendInterval) {
    sendDataToThingSpeak();
    lastSendTime = currentTime;
  }
  if (currentTime - lastDisplayTime > DISPLAY_INTERVAL) {
    updateOLED();
    lastDisplayTime = currentTime;
  }
  
  handleActuators(currentTime);
}

// --- CÁC HÀM CHỨC NĂNG ---

void handleWiFiReconnect() {
  display.clearDisplay();
  display.setCursor(0,0);
  display.println("Dang ket noi WiFi...");
  display.display();
  Serial.print("Dang ket noi WiFi...");
  
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nDa ket noi WiFi!");
  display.println("Da ket noi WiFi!");
  display.display();
  delay(1000);
}

void readSensorsAndProcessLogic() {
  mq2_value = analogRead(MQ2_PIN);
  float temp_read = dht.readTemperature();
  float hum_read = dht.readHumidity();

  if (!isnan(temp_read)) temperature = temp_read;
  if (!isnan(hum_read)) humidity = hum_read;

  int newDangerLevel = 0; 
  
  if (temperature >= TEMP_DANGER_THRESHOLD || mq2_value >= MQ2_DANGER_THRESHOLD) {
    newDangerLevel = 2; 
  } else if (temperature >= TEMP_WARNING_THRESHOLD || mq2_value >= MQ2_WARNING_THRESHOLD) {
    newDangerLevel = 1; 
  }
  
  if (newDangerLevel != currentDangerLevel) {
    updateStatusOnTransition(newDangerLevel);
  }
}

void updateStatusOnTransition(int newLevel) {
  Serial.print("Chuyen trang thai: Tu ");
  Serial.print(currentDangerLevel);
  Serial.print(" -> ");
  Serial.println(newLevel);

  digitalWrite(LED_GREEN, LOW);
  digitalWrite(LED_YELLOW, LOW);
  digitalWrite(LED_RED, LOW);
  noTone(BUZZER_PIN);
  isYellowLedOn = false;

  switch (newLevel) {
    case 0: // SAFE
      digitalWrite(LED_GREEN, HIGH);
      Serial.println("Trang thai: AN TOAN.");
      break;
    case 1: // WARNING
      isYellowLedOn = true;
      digitalWrite(LED_YELLOW, isYellowLedOn);
      lastBlinkTime = millis();
      tone(BUZZER_PIN, 1000); // Luôn kêu
      Serial.println("Trang thai: CANH BAO!");
      break;
    case 2: // DANGER
      digitalWrite(LED_RED, HIGH);
      tone(BUZZER_PIN, 2500); // Luôn kêu
      Serial.println("Trang thai: NGUY HIEM!");
      break;
  }
  currentDangerLevel = newLevel;
  updateOLED(); 
}

void handleActuators(unsigned long currentTime) {
  if (currentDangerLevel == 1) {
    if (currentTime - lastBlinkTime > BLINK_INTERVAL) {
      lastBlinkTime = currentTime;
      isYellowLedOn = !isYellowLedOn;
      digitalWrite(LED_YELLOW, isYellowLedOn);
      if (isYellowLedOn) tone(BUZZER_PIN, 1000); 
      else noTone(BUZZER_PIN);
    }
  } 
  else if (currentDangerLevel == 2) { 
    if (currentTime % 2000 < 1000) { 
        tone(BUZZER_PIN, 2500); 
    }
  }
}

void updateOLED() {
  display.clearDisplay();
  display.setCursor(0, 0);
  display.setTextSize(2); 

  switch (currentDangerLevel) {
    case 0: display.println("AN TOAN"); break;
    case 1: display.println("CANH BAO!"); break;
    case 2: display.println("NGUY HIEM!"); break;
  }

  display.setTextSize(1);
  display.print("Nhiet do: ");
  display.print(temperature, 1); 
  display.println(" C");

  display.print("Do am:    ");
  display.print(humidity, 0); 
  display.println(" %");

  display.print("Khi Gas:   ");
  display.println(mq2_value);
  
  display.display(); 
}

void sendDataToThingSpeak() {
  if (WiFi.status() != WL_CONNECTED) return;
  Serial.println("\n--- GUI DU LIEU THINGSPEAK ---");
  
  ThingSpeak.setField(1, mq2_value);
  ThingSpeak.setField(2, temperature);
  ThingSpeak.setField(3, humidity);
  // ThingSpeak.setField(4, ...); // Bỏ Field 4 (PIR)
  ThingSpeak.setField(5, currentDangerLevel);

  int httpCode = ThingSpeak.writeFields(myChannelNumber, myWriteAPIKey);
  if (httpCode == 200) {
    Serial.println("Da gui du lieu len ThingSpeak thanh cong.");
  } else {
    Serial.println("Loi gui du lieu ThingSpeak: " + String(httpCode));
  }
}