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
// Global variables
  // BMP
    Adafruit_BMP280 bmp; // I2C 
    float temperature;
    const int TEMPERATURE_SAMPLES = 10; 
    float samples[TEMPERATURE_SAMPLES]; 
    int sampleIndex = 0;
    int sampleCount = 0;
    float averageTemperature = 0.0;
    unsigned long lastsensorreading = 0;
    const unsigned long sensorreadinginterval = 2000; // 1 second interval
 // OLED
    #define SCREEN_WIDTH 128
    #define SCREEN_HEIGHT 64
    Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RST);
  // POTENTIOMETER
    int potValue;
    int potPin = 34; 
    


