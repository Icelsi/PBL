#include <Arduino.h>

// Libraries
#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BMP280.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <WebServer.h>


//Pin numbers
    #define OLED_DC   16
    #define OLED_CS   17
    #define OLED_RST 21
    #define FAN_PIN 33
    #define POT_PIN 34
    #define SDA_PIN 16
    #define SCL_PIN 17
// Global variables
  // BMP
    Adafruit_BMP280 bmp; // I2C so 
    float temperature;
    const int TEMPERATURE_SAMPLES = 10; 
    float samples[TEMPERATURE_SAMPLES]; 
    int sampleIndex = 0;
    int sampleCount = 0;
    float averageTemperature = 0.0;
    unsigned long lastsensorreading = 0;
    const unsigned long sensorreadinginterval = 2000; // 2 second
 // OLED
    #define SCREEN_WIDTH 128
    #define SCREEN_HEIGHT 64
    Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RST); // Object for the OLED, using hardware SPI 
  // POTENTIOMETER
    int potValue;
    int potPin = 34; 
  // FAN
    const int FAN_SPEED = 5000; // this is the PWM frequency for the fan
    const int PWM_RES = 8; 
    float TEMP_THRESHOLD = 25.0; // Potentiometer threshold for fan control
    const unsigned long FAN_UPDATE_INTERVAL = 2000; 
    unsigned long LAST_FAN_UPDATE_TIME = 0;

  // WIFI
    const char* ssid = "Study Room Data";
    const char* password = "12345";
    WebServer server(80); 



// Functions
  // Function for BMP temperature taking and sampling
  void readTemperature(){
    temperature = bmp.readTemperature();
    samples[sampleIndex] = temperature;
    sampleIndex = (sampleIndex + 1) % TEMPERATURE_SAMPLES;
    if (sampleCount < TEMPERATURE_SAMPLES) {
        sampleCount++;
    }

    float sum = 0;
    for (int i = 0; i < sampleCount; i++) {
        sum = sum + samples[i];
    }
    averageTemperature = sum / sampleCount;

    Serial.print("Temperature: ");
    Serial.print(temperature);
    Serial.print(" °C, Average: ");
    Serial.print(averageTemperature);
    Serial.println(" °C");
  }


