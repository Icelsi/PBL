// Libraries
#include <Arduino.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BMP280.h>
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
    #define BUTTON_HELP 33

// Status byte and masks
// Bit 0: Free (0) or Occupied (1)
// Bit 1: Room is too hot
// Bit 2: Help requested
uint8_t statusByte = 0;     // (8 bits, so 00000000)
uint8_t lastStatusByte = 0; // (8 bits, so 00000000)
const uint8_t BIT_OCCUPIED = (1 << 0); // (00000001)
const uint8_t BIT_TOO_HOT  = (1 << 1); // (00000010)
const uint8_t BIT_HELP     = (1 << 2); // (00000100)

// Interrupt button
volatile bool buttonHelpFlag = false;
volatile unsigned long lastInterruptHelp = 0;

// RFID
#define RFID_SS 5
#define RFID_RST 22
String authorizedUIDs[] = {"D0 25 AF 5F"};
int numAuthorized = 1;
String lastScannedUID = {};
// SD card
#define SD_CS 4
unsigned long timeValue = 0;
File dataFile;

// Room state
//bool roomBusy = false;
String currentOccupantUID = "";

// Automatic check-out with warning (our Enhanced feature)
unsigned long occupyStart = 0;
bool occupyTimerActive = false;
bool warningSent = false;
const unsigned long WARNING_TIME = 15000;      // 15s warning for testing
const unsigned long AUTO_SIGNOUT_TIME = 30000; // 30s limit for testing

// Non-blocking timer for LEDs and buzzer
unsigned long indicatorStart = 0;
unsigned long indicatorTime = 0;
bool indicatorOn = false;

// onCardScanned
String lastUID = "";
unsigned long lastScanTime = 0;
// Create object for the RFID reader
MFRC522 rfid(RFID_SS, RFID_RST);

// getUID() turns the card's UID bytes into text, for example "D0 25 AF 5F"
String getUID() {
  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++)
  {
    if (rfid.uid.uidByte[i] < 0x10)
    {
      uid = uid + "0";
    }
    uid = uid + String(rfid.uid.uidByte[i], HEX);
    if (i < rfid.uid.size - 1)
    {
      uid = uid + " ";
    }
  }
  uid.toUpperCase();
  return uid;
}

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
  display.display(); 
}
  // if (statusByte & helpmask) display,println("Help Requested");

void writeToSD(String eventName, String uid) {  // Function to write to SD card
  timeValue = millis() / 1000;                  // Function takes in 2 Strings
  dataFile = SD.open("/Study_room_log.csv", FILE_APPEND); // Lab 5 as reference
  dataFile.print(timeValue);    // 2 input Strings when calling this function
  dataFile.print(",");          // The 1st String is eventName
  dataFile.print(eventName);    // eventName is what will be written to SD
  dataFile.print(",");          // Ex.: writeToSD("Text to be written", uid);
  dataFile.println(uid);        // The 2nd String is the uid
  dataFile.close();             // The uid must be passed, so it can be printed
}

bool isRoomBusy() {      // Check if the room is busy
  uint8_t occupiedBit = statusByte & BIT_OCCUPIED; // Apply the mask
  // With the mask applied (only looking at Bit 0), we expect 0 is free
  if (occupiedBit > 0) { // If bigger than 0, then the room is busy
    return true;
  }
  else {                 // Else (equals to 0), the room is free
    return false;
  }
}

bool isRoomTooHot() {    // Check if the room is too hot
  if (temperature >= 30.00) { // If the avg. temperature ...
    return true;         // ... is equal or bigger than 30 and Bit 1 is ...
  }                      // ... bigger than 0, then the room is too hot
  else {
    return false;        // Else (equals to 0), the room is NOT too hot
  }
}

bool isHelpRequested() { // Check if help has already been requested
  uint8_t helpBit = statusByte & BIT_HELP; // Apply the mask
  // With the mask applied (only looking at Bit 2), we expect 0 is free
  if (helpBit > 0) { // If bigger than 0, help is active (1)
    return true;
  }
  else {           // Else (equals to 0), help is not active
    return false;
  }
}

void printStatusIfChanged() {  // Print the byte in binary when it changes
  if (statusByte == lastStatusByte) { // If nothing has changed since...
    return;                           // ...do nothing and leave function
  }
  lastStatusByte = statusByte; // Remember this new status for next time
  
  Serial.print("Status byte: ");
  for (int bitPosition = 7; bitPosition >= 0; bitPosition--) {
    int bitValue = bitRead(statusByte, bitPosition);
    Serial.print(bitValue); // Print each bit from left (7) to right (0)
  }
  Serial.println();
}

bool isAuthorized(String uid) {
  for (int i = 0; i < numAuthorized; i++)
  {
    if (uid == authorizedUIDs[i])
    {
      return true;
    }
  }
  return false;
}

void startIndicatorTimer(unsigned long duration) {
  indicatorStart = millis();
  indicatorTime = duration;
  indicatorOn = true;
} 

void allIndicatorsOff() {
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, LOW);
  digitalWrite(BUZZER, LOW);
} 

// Callbacks
typedef void (*Callback)();
Callback buttonHelpCallback; // what BUTTON_HELP [33] does

// Event handlers
void onButtonHelpPressed() {        // Called from loop(), never from the ISR
  if (isHelpRequested() == false) { // If help has not yet been requested...
    statusByte |= BIT_HELP;         // Set Bit 2 to 1 (call for help)
    printStatusIfChanged();         // Print status byte, as it has changed

    if (currentOccupantUID == "") {
      allIndicatorsOff();
      digitalWrite(RED_LED, HIGH);
      startIndicatorTimer(2500);
      Serial.print("Help requested from the Study Room door");
      Serial.println();
      writeToSD("Help requested", "from door keypad");
    }
    else {
      allIndicatorsOff();
      digitalWrite(RED_LED, HIGH);
      startIndicatorTimer(2500);
      Serial.print("Help requested from the current occupant");
      Serial.println();
      writeToSD("Help requested", currentOccupantUID);
    }
  }

  else {                     // If help has already been requested...
    statusByte &= ~BIT_HELP; // Clear Bit 2 to 0 (cancel call for help)
    printStatusIfChanged();  // Print status byte, since it changed

    if (currentOccupantUID == "") {
      allIndicatorsOff();
      digitalWrite(RED_LED, HIGH);
      startIndicatorTimer(2500);
      Serial.print("Help cancelled from the Study Room door");
      Serial.println();
      writeToSD("Help cancelled", "from door keypad");
    }
    else {
      allIndicatorsOff();
      digitalWrite(RED_LED, HIGH);
      startIndicatorTimer(2500);
      Serial.print("Help cancelled from the current occupant");
      Serial.println();
      writeToSD("Help cancelled", currentOccupantUID);
    }
  }
}

// Interrupt Service Routines (ISRs)
void IRAM_ATTR buttonHelp_ISR() {           // We want ISRs short
  if (millis() - lastInterruptHelp > 200) { // No Serial.print; or delay();
    lastInterruptHelp = millis();           // Remember when press happened
    buttonHelpFlag = true;                  // Raise the flag for loop()
  }
}

void startOccupyTimer() {   // Function to remember when someone checked-in
  occupyStart = millis();   // Will be used later in loop() by elapsedOccupy
  occupyTimerActive = true; // time later - occupyStart = elapsedOccupy
  warningSent = false;      // elapsedOccupy time can then be compared...
}                           // ...with our global variables (15s and 30s)

void stopOccupyTimer() {     // Function to reset flags when room is free
  occupyTimerActive = false; // Needed for the logic in loop() to work
  warningSent = false;       // Reset warningSent in case 15s was reached
}                            // warningSent gets reset either way by start/stop

/* void onAccessGranted(String uid) {
  Serial.println("ACCESS GRANTED");
  allIndicatorsOff();
  digitalWrite(GREEN_LED, HIGH);
  startIndicatorTimer(2000);
  writeToSD("Check-in", uid);
}  */
// Function was split into 2 functions
// See both functions below

void onCheckIn(String uid) {  // Takes in the UID so we can print to SD
  statusByte |= BIT_OCCUPIED; // Sets Bit 0 to 1, as room is now occupied
  printStatusIfChanged();     // Print status byte, since it has changed
  currentOccupantUID = uid;   // Store UID (so the same card to check-out)
  startOccupyTimer();         // Start the timer, as the room is occupied
  Serial.println("CHECK-IN GRANTED");
  allIndicatorsOff();
  digitalWrite(GREEN_LED, HIGH);
  startIndicatorTimer(1000);
  writeToSD("Check-in", uid);
}

void onCheckOut(String uid) {  // Takes in the UID so we can print to SD
  statusByte &= ~BIT_OCCUPIED; // Clears Bit 0 to 0, as room is now free
  printStatusIfChanged();      // Print status byte, as it has changed
  currentOccupantUID = "";     // Clear currentUID, as the room is free
  stopOccupyTimer();           // Stop the timer, as the room is free
  Serial.println("CHECK-OUT COMPLETE");
  allIndicatorsOff();
  digitalWrite(GREEN_LED, HIGH);
  startIndicatorTimer(1000);
  writeToSD("Check-out", uid);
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