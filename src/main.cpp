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

// Global variables
  // BMP
    float temperature;
    #define SCREEN_WIDTH 128
    #define SCREEN_HEIGHT 64
    //#define OLED_MOSI 11
    //#define OLED_CLK 13
    #define OLED_DC   16
    #define OLED_CS   17
    #define OLED_RST 21
    const int TEMPERATURE_SAMPLES = 10; 
    float samples[TEMPERATURE_SAMPLES]; 
    int sampleIndex = 0;
    int sampleCount = 0;
    float averageTemperature = 0.0;
  // POTENTIOMETER
    int potValue;
    int potPin = 34; 
    


