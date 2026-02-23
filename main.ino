#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>
#include <math.h>
#include <ESP8266WiFi.h>
#include <ThingerESP8266.h>

#include "secrets.h"  // Externalized security configuration: Thinger.io credentials and WiFi connection parameters

#define DHTPIN 2
#define DHTTYPE DHT22

#define MQ9_PIN A0

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

DHT dht(DHTPIN, DHTTYPE);

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

ThingerESP8266 thing(USERNAME, DEVICE_ID, DEVICE_CREDENTIAL);

float currentTemp = 0;
float currentHum = 0;
float currentPPM = 0;

// MQ9 Constants
const float RL = 10000.0;
float R0 = 12000.0;

float gasThreshold = 200.0;
bool alertSent = false;

// Timing
unsigned long previousMillis = 0;
const long interval = 2000;

void initOLED();
float readMQ9ppm();
void renderUI(float temp, float hum, float ppm);

void setup() {
  Serial.begin(115200);

  dht.begin();

  initOLED();

  thing.add_wifi(WIFI_SSID, WIFI_PASSWORD);

  thing["environment"] >> [](pson &out) {
    out["temperature"] = currentTemp;
    out["humidity"] = currentHum;
    out["ppm"] = currentPPM;
  };

  thing["threshold"] >> [](pson &out) {
    out = gasThreshold;
  };

  thing["threshold"] << [](pson &in) {
    if (!in.is_empty()) {

      float newValue = (float)in;

      if (newValue >= 200 && newValue <= 500) {
        gasThreshold = newValue;

        Serial.print("New threshold: ");
        Serial.println(gasThreshold);
      }
    }
  };
}

void loop() {
  thing.handle();

  unsigned long currentMillis = millis();

  if (currentMillis - previousMillis >= interval) {
    previousMillis = currentMillis;

    currentTemp = dht.readTemperature();
    currentHum = dht.readHumidity();
    currentPPM = readMQ9ppm();

    if (isnan(currentTemp) || isnan(currentHum)) {
      Serial.println("Error reading DHT22");
      return;
    }

    if (currentPPM > gasThreshold && !alertSent) {
      pson data;

      data["ppm"] = currentPPM;
      data["threshold"] = gasThreshold;
      data["temperature"] = currentTemp;
      data["humidity"] = currentHum;

      thing.call_endpoint("gas_alert_email", data);

      alertSent = true;
    }

    if (currentPPM <= gasThreshold) {
      alertSent = false;
    }

    renderUI(currentTemp, currentHum, currentPPM);
  }
}

void initOLED() {
  Wire.begin(4, 5);
  delay(100);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0X3C)) {
    Serial.println("OLED initialize failed");
    while (true)
      ;
  }

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
}

float readMQ9ppm() {
  int adcValue = analogRead(MQ9_PIN);

  if (adcValue == 0) return 0;

  float voltage = adcValue * (3.3 / 1023.0);
  float Rs = (3.3 - voltage) * RL / voltage;
  float ratio = Rs / R0;

  float ppm = 1000 * pow(ratio, -1.5);

  if (ppm < 0) ppm = 0;
  return ppm;
}

void renderUI(float temp, float hum, float ppm) {
  display.clearDisplay();

  display.drawLine(0, 32, 75, 32, SSD1306_WHITE);
  display.drawLine(75, 0, 75, 64, SSD1306_WHITE);

  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("Temperature: ");

  display.setTextSize(2);
  display.setCursor(0, 12);
  display.print(temp, 1);
  display.print(" C");

  display.setTextSize(1);
  display.setCursor(0, 38);
  display.print("Humidity: ");

  display.setTextSize(2);
  display.setCursor(0, 50);
  display.print(hum, 1);
  display.print(" %");

  display.setTextSize(1);
  display.setCursor(82, 10);
  display.print("CO ppm:");

  display.setTextSize(2);

  String ppmText = String(ppm, 0);

  int16_t x1, y1;
  uint16_t w, h;

  display.getTextBounds(ppmText, 0, 0, &x1, &y1, &w, &h);

  int regionWidth = 128 - 75;
  int centeredX = 75 + (regionWidth - w) / 2;

  display.setCursor(centeredX, 24);
  display.print(ppm, 0);

  if (ppm > gasThreshold) {
    display.setTextSize(1);
    display.setCursor(82, 46);
    display.print("ALERT!");
  }

  display.display();
}
