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
#define FAN_PIN 32
#define POT_PIN 34
#define SDA_PIN 16
#define SCL_PIN 17
#define RED_LED 26
#define GREEN_LED 25
#define BUZZER 27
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
volatile bool buttonHelpFlag = false;         // Lab 10 as reference
volatile unsigned long lastInterruptHelp = 0; // Lab 10 as reference

// RFID
#define RFID_SS 5                          // [4] Taken as-in from Lab 9
#define RFID_RST 22                        // [4] Taken as-in from Lab 9
String authorizedUIDs[] = {"D0 25 AF 5F", "53 50 97 56"}; // [4] Taken as-in from Lab 9
int numAuthorized = 2;                     // [4] Taken as-in from Lab 9
// Used by onCardScanned()
String lastUID = "";                       // [4] Taken as-in from Lab 9
unsigned long lastScanTime = 0;            // [4] Taken as-in from Lab 9
// Create object for the RFID reader
MFRC522 rfid(RFID_SS, RFID_RST);           // [4] Taken as-in from Lab 9

// SD card
#define SD_CS 4
unsigned long timeValue = 0; // [1] Taken as-in from Lab 5
File dataFile;               // [1] Taken as-in from Lab 5

// Room state (Kyle)
String currentOccupantUID = ""; // Needed to know if same card (UID) taps again

// Automatic check-out with warning (our Enhanced feature) (Kyle)
unsigned long occupyStart = 0;                 // Needed to record when occupancy begins (for elapsed time calculation)
bool occupyTimerActive = false;                // Needed to record if the occupancy timer is active or not
bool warningSent = false;                      // Needed to record if the warning was sent or not
const unsigned long WARNING_TIME = 15000;      // 15s warning for testing
const unsigned long AUTO_SIGNOUT_TIME = 30000; // 30s limit for testing

// Non-blocking timer for LEDs and buzzer
unsigned long indicatorStart = 0; // [4] Taken as-in from Lab 9
unsigned long indicatorTime = 0;  // [4] Taken as-in from Lab 9
bool indicatorOn = false;         // [4] Taken as-in from Lab 9

// getUID() turns the card's UID bytes into text, for example "D0 25 AF 5F"
String getUID() {                                 // [4] Taken as-in from Lab 9
  String uid = "";                                // [4] Taken as-in from Lab 9
  for (byte i = 0; i < rfid.uid.size; i++)        // [4] Taken as-in from Lab 9
  {                                               // [4] Taken as-in from Lab 9
    if (rfid.uid.uidByte[i] < 0x10)               // [4] Taken as-in from Lab 9
    {                                             // [4] Taken as-in from Lab 9
      uid = uid + "0";                            // [4] Taken as-in from Lab 9
    }                                             // [4] Taken as-in from Lab 9
    uid = uid + String(rfid.uid.uidByte[i], HEX); // [4] Taken as-in from Lab 9
    if (i < rfid.uid.size - 1)                    // [4] Taken as-in from Lab 9
    {                                             // [4] Taken as-in from Lab 9
      uid = uid + " ";                            // [4] Taken as-in from Lab 9
    }                                             // [4] Taken as-in from Lab 9
  }                                               // [4] Taken as-in from Lab 9
  uid.toUpperCase();                              // [4] Taken as-in from Lab 9
  return uid;                                     // [4] Taken as-in from Lab 9
}                                                 // [4] Taken as-in from Lab 9

// BMP
Adafruit_BMP280 bmp; // [2] Lab 6: uses I2C
float temperature;
const int TEMPERATURE_SAMPLES = 10; 
float samples[TEMPERATURE_SAMPLES]; 
int sampleIndex = 0;
int sampleCount = 0;
float averageTemperature = 0.0;
unsigned long lastsensorreading = 0;
const unsigned long sensorreadinginterval = 2000; // 2 second

// OLED / [2] Lab 6
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &SPI, OLED_DC, OLED_RST, OLED_CS); // Object for the OLED, using hardware SPI 

// FAN [7] Lab 12
const int FAN_SPEED = 5000; // this is the PWM frequency for the fan
const int PWM_RES = 8; 
int DUTY_CYCLE = 0; 
float TEMP_THRESHOLD = 25.0; // Potentiometer threshold for fan control
const unsigned long FAN_UPDATE_INTERVAL = 2000; 
unsigned long LAST_FAN_UPDATE_TIME = 0;

// WIFI [3] Lab 7
const char* ssid = "Study Room Data";
const char* password = "12345678";
WebServer server(80); 


// Functions
  // Function for BMP temperature taking and sampling (Lab 6 [2] & 11 [6])
  void readTemperature(){
    temperature = bmp.readTemperature();
    samples[sampleIndex] = temperature; // store new sample in the array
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

bool isRoomBusy() { // Check if the room is occupised
  uint8_t occupiedBit = statusByte & BIT_OCCUPIED; // Apply the mask
  // With the mask applied (only looking at Bit 0), we expect 0 is free
  if (occupiedBit > 0) { // If bigger than 0, then the room is busy
    return true;
  }
  else {                 // Else (equals to 0), the room is free
    return false;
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

// Potentiometer & PWM
void adjustFanSpeed(){ // [7] Lab 12
  int potValue = analogRead(POT_PIN);
  TEMP_THRESHOLD = 15 + potValue *20 / 4095.0; // Convert our potentiometer values to the temperature range

  if (isRoomBusy() == true && averageTemperature > TEMP_THRESHOLD) {
    DUTY_CYCLE = (averageTemperature - TEMP_THRESHOLD) * 50; // The range is from 0-255, so we multiply by 50 to scale the temperature difference to the duty cycle range
    DUTY_CYCLE = constrain(DUTY_CYCLE, 0, 255); // Ensure the duty cycle is within the correct range (Claude AI helped me figure this out, see AI Use Log)
  }
  else{ 
    DUTY_CYCLE = 0; 
  }
  ledcWrite(FAN_PIN, DUTY_CYCLE);
}
  

void updateOLED (){ // Lab 6 [2]
  display.clearDisplay();
  display.setCursor(0, 0);
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  if (isRoomBusy() == true) {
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

  if (isHelpRequested() == true) {
  display.println("Help Requested");
  }
  display.display(); 
}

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



bool isRoomTooHot() {    // Check if the room is too hot
  if (temperature >= 30.00) { // If the temperature is >= 30 ...
    return true;         // ... return true (1), as the room is too hot
  }
  else {                 // Else (if temperature < 30) ...
    return false;        // ... return false (0), as the room is NOT too hot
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

bool isAuthorized(String uid) {           // [4] Taken as-is from Lab 9
  for (int i = 0; i < numAuthorized; i++) // [4] Taken as-is from Lab 9
  {                                       // [4] Taken as-is from Lab 9
    if (uid == authorizedUIDs[i])         // [4] Taken as-is from Lab 9
    {                                     // [4] Taken as-is from Lab 9
      return true;                        // [4] Taken as-is from Lab 9
    }                                     // [4] Taken as-is from Lab 9
  }                                       // [4] Taken as-is from Lab 9
  return false;                           // [4] Taken as-is from Lab 9
}                                         // [4] Taken as-is from Lab 9

void startIndicatorTimer(unsigned long duration) { // [4] Taken as-is from Lab 9
  indicatorStart = millis();                       // [4] Taken as-is from Lab 9
  indicatorTime = duration;                        // [4] Taken as-is from Lab 9
  indicatorOn = true;                              // [4] Taken as-is from Lab 9
} 

void allIndicatorsOff() {       // [4] Taken as-is from Lab 9
  digitalWrite(GREEN_LED, LOW); // [4] Taken as-is from Lab 9
  digitalWrite(RED_LED, LOW);   // [4] Taken as-is from Lab 9
  digitalWrite(BUZZER, LOW);    // [4] Taken as-is from Lab 9
} 

// Callbacks
typedef void (*Callback)();  // [5] Taken as-in from Lab 10
Callback buttonHelpCallback; // Lab 10 as reference

// Event handlers                    // Lab 10 as reference
void onButtonHelpPressed() {         // Lab 10 as reference
  if (isHelpRequested() == false) {  // If help has not yet been requested...
    statusByte |= BIT_HELP;          // ...set Bit 2 to 1 (call for help)
    printStatusIfChanged();          // Print status byte, as it has changed
    allIndicatorsOff();              // Lab 9 as reference
    digitalWrite(RED_LED, HIGH);     // Lab 9 as reference
    startIndicatorTimer(2500);       // Lab 9 as reference
    Serial.print("Help requested!");
    Serial.println();
    writeToSD("Help requested!", currentOccupantUID);
  }

  else {                             // If help has already been requested...
    statusByte &= ~BIT_HELP;         // ...clear Bit 2 to 0 (cancel help)
    printStatusIfChanged();          // Print status byte, since it changed
    allIndicatorsOff();              // Lab 9 as reference
    digitalWrite(RED_LED, HIGH);     // Lab 9 as reference
    startIndicatorTimer(2500);       // Lab 9 as reference
    Serial.print("Help cancelled!");
    Serial.println();
    writeToSD("Help cancelled!", currentOccupantUID);
  }
}

// Interrupt Service Routines (ISRs)
void IRAM_ATTR buttonHelp_ISR() {           // Lab 10 as reference
  if (millis() - lastInterruptHelp > 200) { // [5] Taken as-in from Lab 10
    lastInterruptHelp = millis();           // Lab 10 as reference
    buttonHelpFlag = true;                  // Lab 10 as reference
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

/* void onAccessGranted(String uid) { // [4] Taken as-is from Lab 9 (but added uid input)
  Serial.println("ACCESS GRANTED");   // [4] Taken as-is from Lab 9
  allIndicatorsOff();                 // [4] Taken as-is from Lab 9
  digitalWrite(GREEN_LED, HIGH);      // [4] Taken as-is from Lab 9
  startIndicatorTimer(2000);          // [4] Taken as-is from Lab 9
  writeToSD("Check-in", uid);         // Added by Kyle
}  */

// Function onAccessGranted() was plit into 2 functions
// See both functions (onCheckIn and onCheckOut) below

void onCheckIn(String uid) {          // Takes in the UID so we can print to SD
  statusByte |= BIT_OCCUPIED;         // Sets Bit 0 to 1, as room is now occupied
  printStatusIfChanged();             // Print status byte, since it has changed
  currentOccupantUID = uid;           // Store UID (so the same card to check-out)
  startOccupyTimer();                 // Start the timer, as the room is occupied
  Serial.println("CHECK-IN GRANTED"); // Lab 9 as reference
  allIndicatorsOff();                 // Lab 9 as reference
  digitalWrite(GREEN_LED, HIGH);      // Lab 9 as reference
  startIndicatorTimer(1000);          // Lab 9 as reference
  writeToSD("Check-in", uid);         // Added by Kyle
}

void onCheckOut(String uid) {           // Takes in the UID so we can print to SD
  statusByte &= ~BIT_OCCUPIED;          // Clears Bit 0 to 0, as room is now free
  statusByte &= ~BIT_HELP;              // Clears Bit 2 to 0, as student is done
  printStatusIfChanged();               // Print status byte, as it has changed
  currentOccupantUID = "";              // Clear currentUID, as the room is free
  stopOccupyTimer();                    // Stop the timer, as the room is free
  Serial.println("CHECK-OUT COMPLETE"); // Lab 9 as reference
  allIndicatorsOff();                   // Lab 9 as reference
  digitalWrite(GREEN_LED, HIGH);        // Lab 9 as reference
  startIndicatorTimer(1000);            // Lab 9 as reference
  writeToSD("Check-out", uid);          // Added by Kyle
}

void onAutoCheckOut() {                                 // Automatic check-out (our Enhanced feature)
  String timedOutUID = currentOccupantUID;              // Store last user's UID in new variable
  statusByte &= ~BIT_OCCUPIED;                          // Clears Bit 0 to 0, as room is now free
  statusByte &= ~BIT_HELP;                              // Clears Bit 2 to 0, as student is done
  printStatusIfChanged();                               // Print status byte, as it has changed
  currentOccupantUID = "";                              // Clear, as room is free (why we need the new variable)
  stopOccupyTimer();                                    // Stop the timer, as the room is free
  Serial.println("AUTO CHECK-OUT: Time limit reached"); // Lab 9 as reference
  allIndicatorsOff();                                   // Lab 9 as reference
  digitalWrite(RED_LED, HIGH);                          // Lab 9 as reference
  digitalWrite(BUZZER, HIGH);                           // Lab 9 as reference
  startIndicatorTimer(1000);                            // Lab 9 as reference
  writeToSD("Auto check-out", timedOutUID);             // Why we needed to save the last UID
}

void onAccessDenied(String uid) {  // [4] Taken as-is from Lab 9 (but added uid input)
  Serial.println("ACCESS DENIED"); // [4] Taken as-in from Lab 9
  allIndicatorsOff();              // [4] Taken as-in from Lab 9
  digitalWrite(RED_LED, HIGH);     // [4] Taken as-in from Lab 9
  digitalWrite(BUZZER, HIGH);      // [4] Taken as-in from Lab 9
  startIndicatorTimer(1000);       // [4] Taken as-in from Lab 9
  writeToSD("Access denied", uid); // Added by Kyle
}

void onTimerExpired() {    // [4] Taken as-in from Lab 9
  allIndicatorsOff();      // [4] Taken as-in from Lab 9
  indicatorOn = false;     // [4] Taken as-in from Lab 9
  Serial.println("Ready"); // [4] Taken as-in from Lab 9
}

void onCardScanned(String uid) {                        // [4] Taken as-in from Lab 9
  if (uid == lastUID && millis() - lastScanTime < 2000) // [4] Taken as-in from Lab 9
  {                                                     // [4] Taken as-in from Lab 9
    Serial.println("Repeat ignored");                   // [4] Taken as-in from Lab 9
    return;                                             // [4] Taken as-in from Lab 9
  }                                                     // [4] Taken as-in from Lab 9

  lastUID = uid;                                        // [4] Taken as-in from Lab 9
  lastScanTime = millis();                              // [4] Taken as-in from Lab 9

  Serial.print("Card UID: ");                           // [4] Taken as-in from Lab 9
  Serial.println(uid);                                  // [4] Taken as-in from Lab 9

  if (isAuthorized(uid) == false) {                     // Flipped logic from Lab 9
    onAccessDenied(uid);                                // Flipped logic from Lab 9
    return;                                             // Changed from Lab 9
  }

  // Card is authorized: check if room is free or occupied
  if (isRoomBusy() == false) { // If room is free
    onCheckIn(uid);            // Check student in
  }

  // Card is authorized: check if UIDs are the same
  else {
    if (uid == currentOccupantUID) { // If the UIDs are the same
      onCheckOut(uid);               // Check student out
    }
    else { // If it`s a different (new) UID, deny access
      Serial.println("Room is already occupied by another student");
      onAccessDenied(uid);
    }
  }
}

void whenTooHot() {
  if (isRoomTooHot() == true) { // If room temperature is above 30'C
    statusByte |= BIT_TOO_HOT;  // Sets Bit 1 to 1, as room is now too hot
    printStatusIfChanged();     // Print status byte, since it has changed
  }
  else {
    statusByte &= ~BIT_TOO_HOT;  // Clears Bit 1 to 0, as room is now NOT too hot
    printStatusIfChanged();      // Print status byte, since it has changed
  }
}


void JsonData() {  // Function to send JSON data to the web server, parts from Lab 7 [3] and Lab 8 [6], as well as an external source [8] for more compact code
  JsonDocument doc;
  if (isRoomBusy() == true) {
    doc["Room Status"] = "Busy";
  } else {
    doc["Room Status"] = "Free";
  }
  doc["Temperature"] = averageTemperature;
  doc["Fan Speed"] = DUTY_CYCLE * 100 / 255; 
  
  String statusBits = ""; // convert status byte to strings of bits, using a for loop to go through each position. Was helped by Claude, see AI Use Log
  for (int bitPosition = 7; bitPosition >= 0; bitPosition--) {
    statusBits = statusBits + String(bitRead(statusByte, bitPosition));
  }
  doc["Status Byte"] = statusBits; 

  String json;
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}


void setup() {
  Serial.begin(115200);

  // Inputs and Outputs
  pinMode(BUTTON_HELP, INPUT_PULLUP);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUZZER, OUTPUT);

  // Interrupts
  attachInterrupt(digitalPinToInterrupt(BUTTON_HELP), buttonHelp_ISR, FALLING); // Lab 10 as reference

  // Callbacks
  buttonHelpCallback = onButtonHelpPressed; // Lab 10 as reference

  //SD Card initialization 
  SPI.begin();
  Serial.println("Program Started");                     // [1] Taken as-in from Lab 5
  Serial.println("Initializing SD Card...");             // [1] Taken as-in from Lab 5
  if(SD.begin(SD_CS)) {                                  // [1] Taken as-in from Lab 5
  Serial.println("SD Card Found");                       // [1] Taken as-in from Lab 5
  }                                                      // [1] Taken as-in from Lab 5
  else {                                                 // [1] Taken as-in from Lab 5
  Serial.println("SD Card Not Found");                   // [1] Taken as-in from Lab 5
  }                                                      // [1] Taken as-in from Lab 5
  dataFile = SD.open("/Study_room_log.csv", FILE_WRITE); // Lab 5 as reference
  dataFile.println("Seconds,Event,Student ID");          // Lab 5 as reference
  dataFile.close();                                      // [1] Taken as-in from Lab 5

  // RFID Initialization
  rfid.PCD_Init();                 // [4] Taken as-in from Lab 9
  delay(10);                       // [4] Taken as-in from Lab 9
  rfid.PCD_DumpVersionToSerial();  // [4] Taken as-in from Lab 9
  Serial.println("Tap a card..."); // [4] Taken as-in from Lab 9

  //BMP280 (Lab 6) [2]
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

  // OLED (from Lab 6) [2]
  display.begin(SSD1306_SWITCHCAPVCC);
  Serial.println("OLED started");

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.display();

  // ADC and PWM for fan control (Lab 12) [7]
  analogReadResolution(12); // Set ADC resolution to 12 bits
  analogSetAttenuation(ADC_11db); // Set ADC attenuation to 11 dB for full range
  ledcAttach(FAN_PIN, FAN_SPEED, PWM_RES); // Set up PWM on the fan pin 

  // WIFI (Lab 7) [3]
  WiFi.softAP(ssid, password);
  Serial.println("IP Address: ");
  Serial.println(WiFi.softAPIP());
  server.on("/data", JsonData);
  server.begin();
  Serial.println("Server started");

  readTemperature(); // first temperature reading (not sure if necessary) 

}


void loop(){
  server.handleClient(); // Lab 7 [3]

  // Card detection
  if (rfid.PICC_IsNewCardPresent() == true && rfid.PICC_ReadCardSerial() == true) { // [4] Taken as-in from Lab 9
    String uid = getUID();                                                          // [4] Taken as-in from Lab 9
    onCardScanned(uid);                                                             // [4] Taken as-in from Lab 9
    rfid.PICC_HaltA();                                                              // [4] Taken as-in from Lab 9
    rfid.PCD_StopCrypto1();                                                         // [4] Taken as-in from Lab 9
  }                                                                                 // [4] Taken as-in from Lab 9

  // Timer
  if (indicatorOn == true && millis() - indicatorStart >= indicatorTime) { // [4] Taken as-in from Lab 9
    onTimerExpired();                                                      // [4] Taken as-in from Lab 9
  }                                                                        // [4] Taken as-in from Lab 9
  
  // Help & Interrupt
  if (buttonHelpFlag == true) { // Lab 10 as reference
    buttonHelpFlag = false;     // Lab 10 as reference
    buttonHelpCallback();       // Lab 10 as reference
  }

  // Occupancy warning and auto sign-out timer (Kyle)
  if (isRoomBusy() == true && occupyTimerActive == true) { // If room is busy
    unsigned long elapsedOccupy = millis() - occupyStart;  // Check elapsed time

    if (warningSent == false && elapsedOccupy >= WARNING_TIME) {         // If elapsed time > 15s
      warningSent = true;                                                // Send warning once
      Serial.println("WARNING: 15 seconds elapsed, auto sign-out soon"); // Print warning
    }

    if (elapsedOccupy >= AUTO_SIGNOUT_TIME) { // elapsedOccupy = millis - occupyStart
      onAutoCheckOut();                       // elapsedOccupy = 15000 - 10000 = 5000
    }                                         // elapsedOccupy >= AUTO_SIGNOUT_TIME
  }                                           // 5'000 >= 30'000 (No, so keep going)

  //Read temperature every 2 seconds 
  if (millis() - lastsensorreading >= sensorreadinginterval) { // If 2 seconds have passed since the last reading, take a new reading and update last reading time [4] Lab 9
    lastsensorreading = millis();
    readTemperature(); // Read temperature and update average
    whenTooHot(); // Check if the room is too hot and update status byte 
  }

  // Peripheral update for the fan, OLED and potentiometer. Kind of similar to the previous block of code
  if (millis() - LAST_FAN_UPDATE_TIME >= FAN_UPDATE_INTERVAL) { // Same logic here, If 2 seconds have passed since the last update, update fan speed and OLED display
    LAST_FAN_UPDATE_TIME = millis();
    adjustFanSpeed(); 
    updateOLED(); 
  }
}
