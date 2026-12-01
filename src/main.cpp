// Libraries
#include <Arduino.h>

// Libraries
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
#include <SD.h>


//Pin numbers
    #define OLED_DC  14
    #define OLED_CS  13
    #define OLED_RST 21
    #define FAN_PIN 33
    #define POT_PIN 34
    #define SDA_PIN 16
    #define SCL_PIN 17
    #define BUTTON_PIN 32
    #define RED_LED_PIN 26
    #define GREEN_LED_PIN 25
    #define BUZZER_PIN 27
// Global variables
  // Status Byte and Masks


 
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
    Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &SPI, OLED_DC, OLED_RST, OLED_CS); // Object for the OLED, using hardware SPI 
  // FAN
    const int FAN_SPEED = 5000; // this is the PWM frequency for the fan
    const int PWM_RES = 8; 
    int DUTY_CYCLE = 0; 
    float TEMP_THRESHOLD = 25.0; // Potentiometer threshold for fan control
    const unsigned long FAN_UPDATE_INTERVAL = 2000; 
    unsigned long LAST_FAN_UPDATE_TIME = 0;

  // WIFI
    const char* ssid = "Study Room Data";
    const char* password = "12345678";
    WebServer server(80); 

 // Room Status (to delete once we merge??)
 bool roomBusy = false;

// Functions
  // Function for BMP temperature taking and sampling (Lab )
  void readTemperature(){
    temperature = bmp.readTemperature();
    samples[sampleIndex] = temperature; // store new sample in the array
    sampleIndex = (sampleIndex + 1) % TEMPERATURE_SAMPLES; // 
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

// Potentiometer & PWM
void adjustFanSpeed(){
  int potValue = analogRead(POT_PIN);
  TEMP_THRESHOLD = 15 + potValue *20 / 4095.0; // Convert our potentiometer values to the temperature range

  if (roomBusy == true && averageTemperature > TEMP_THRESHOLD) {
    DUTY_CYCLE = (averageTemperature - TEMP_THRESHOLD) * 50; // The range is from 0-255, so we multiply by 50 to scale the temperature difference to the duty cycle range
    DUTY_CYCLE = constrain(DUTY_CYCLE, 0, 255); // Ensure the duty cycle is within the correct range (Claude AI helped me figure this out, see AI Use Log)
  }
  else{ 
    DUTY_CYCLE = 0; 
  }
  ledcWrite(FAN_PIN, DUTY_CYCLE);
}
  

void updateOLED (){
  display.clearDisplay();
  display.setCursor(0, 0);
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  if (roomBusy == true) {
    display.println("Room Status: Busy");
  } else {
    display.println("Room Status: Free");
  }

  display.print("Temperature: ");
  display.print(averageTemperature);
  display.println(" C");

  display.print("Fan Speed: ");
  display.print(DUTY_CYCLE * 100 / 255); 
  display.println("%");

  // if (statusByte & helpmask) display,println("Help Requested");
  display.display(); 
}

void JsonData(){  // Function to send JSON data to the web server, parts from Lab 7 and Lab 8, as well as an external source for more compact code
  JsonDocument doc;
  if (roomBusy == true) {
    doc["Room Status"] = "Busy";
  } else {
    doc["Room Status"] = "Free";
  }
  doc["Temperature"] = averageTemperature;
  doc["Fan Speed"] = DUTY_CYCLE * 100 / 255; 
  // doc[statusbyte] once it's time to merge
  String json;
  serializeJson(doc, json);
  server.send(200, "application/json", json);

}


void setup(){
  Serial.begin(115200);


  //BMP280 (Lab 6)
  Wire.begin(SDA_PIN, SCL_PIN);
  if (bmp.begin(0x76)){
    Serial.println("BMP280 found at 0x76!");
  }
  else if (bmp.begin(0x77)){
    Serial.println("BMP280 found at 0x77!");
  }
  else{
    Serial.println("BMP280 not found!");
  }


  // OLED (from lab 8)
  display.begin(SSD1306_SWITCHCAPVCC);
  Serial.println("OLED started");

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.display();

  // ADC and PWM for fan control (Lab 12)
  analogReadResolution(12); // Set ADC resolution to 12 bits
  analogSetAttenuation(ADC_11db); // Set ADC attenuation to 11 dB for full range
  ledcAttach(FAN_PIN, FAN_SPEED, PWM_RES); // Set up PWM on the fan pin 

  // WIFI (Lab 7)
  WiFi.softAP(ssid, password);
  Serial.println("IP Address: ");
  Serial.println(WiFi.softAPIP());
  server.on("/data", JsonData);
  server.begin();
  Serial.println("Server started");

  readTemperature(); 

}


void loop(){
  server.handleClient(); 

  //Read temperature every 2 seconds 
  if (millis() - lastsensorreading >= sensorreadinginterval) { // If 2 seconds have passed since the last reading, take a new reading and update last reading time
    lastsensorreading = millis();
    readTemperature(); // Read temperature and update average
  }

  // Peripheral update for the fan, OLED and potentiometer. Kind of similar to the previous block of code
  if (millis() - LAST_FAN_UPDATE_TIME >= FAN_UPDATE_INTERVAL) { // Same logic here, If 2 seconds have passed since the last update, update fan speed and OLED display
    LAST_FAN_UPDATE_TIME = millis();
    adjustFanSpeed(); 
    updateOLED(); 
  }
}