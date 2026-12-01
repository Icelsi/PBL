// Libraries
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BMP280.h>
#include <SPI.h>
#include <MFRC522.h>
#include <SD.h>
#define SDA_PIN 16
#define SCL_PIN 17
// Global variables

#define BUTTON_HELP 33
#define GREEN_LED 25
#define RED_LED 26
#define BUZZER 27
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
// BMP280
Adafruit_BMP280 bmp; // I2C
float temperature;
const int TEMPERATURE_SAMPLES = 10; 
float samples[TEMPERATURE_SAMPLES]; 
int sampleIndex = 0;
int sampleCount = 0;
float averageTemperature = 0.0;
unsigned long lastsensorreading = 0;
const unsigned long sensorreadinginterval = 2000; // 2 second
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

// Functions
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
// Function was plit into 2 functions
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

void onAutoCheckOut() {               // Automatic check-out (our Enhanced feature)
  String timedOutUID = currentOccupantUID; // Store last user's UID in new variable
  statusByte &= ~BIT_OCCUPIED;             // Clears Bit 0 to 0, as room is now free
  printStatusIfChanged();                  // Print status byte, as it has changed
  currentOccupantUID = ""; // Clear, as room is free (why we need the new variable)
  stopOccupyTimer();                       // Stop the timer, as the room is free
  Serial.println("AUTO CHECK-OUT: Time limit reached");
  allIndicatorsOff();
  digitalWrite(RED_LED, HIGH);
  digitalWrite(BUZZER, HIGH);
  startIndicatorTimer(1000);
  writeToSD("Auto check-out", timedOutUID); // Why we needed to save the last UID
}

void onAccessDenied(String uid) {
  Serial.println("ACCESS DENIED");
  allIndicatorsOff();
  digitalWrite(RED_LED, HIGH);
  digitalWrite(BUZZER, HIGH);
  startIndicatorTimer(1000);
  writeToSD("Access denied", uid);
} 

void onTimerExpired() {
  allIndicatorsOff();
  indicatorOn = false;
  Serial.println("Ready");
} 

void onCardScanned(String uid) {
  if (uid == lastUID && millis() - lastScanTime < 2000)
  {
    Serial.println("Repeat ignored");
    return;
  } 

  lastUID = uid;
  lastScanTime = millis();

  Serial.print("Card UID: ");
  Serial.println(uid);

  if (isAuthorized(uid) == false) {
    onAccessDenied(uid);
    return;
  }

  // Card is authorized: check if room is free or occupied
  if (isRoomBusy() == false) {
    onCheckIn(uid);
  }
  else {
    if (uid == currentOccupantUID) {
      onCheckOut(uid);
    }
    else {
      Serial.println("Room is already occupied by another student");
      onAccessDenied(uid);
    }
  }
}

void readTemperature() {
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

void whenTooHot() {
  if (isRoomTooHot() == true) {
    statusByte |= BIT_TOO_HOT;  // Sets Bit 1 to 1, as room is now too hot
    printStatusIfChanged();     // Print status byte, since it has changed
  }
  else {
    statusByte &= ~BIT_TOO_HOT;  // Clears Bit 1 to 0, as room is now NOT too hot
    printStatusIfChanged();      // Print status byte, since it has changed
  }
}

void setup() {
  Serial.begin(115200);

  // Inputs and Outputs
  pinMode(BUTTON_HELP, INPUT_PULLUP);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUZZER, OUTPUT);

  // Interrupts
  attachInterrupt(digitalPinToInterrupt(BUTTON_HELP), buttonHelp_ISR, FALLING);

  // Callbacks (no brackets here)
  buttonHelpCallback = onButtonHelpPressed; // button [33] toggles BUSY.

  // RFID code
  SPI.begin();
  Serial.println("Program Started");
  Serial.println("Initializing SD Card...");
  if(SD.begin(SD_CS)) {
  Serial.println("SD Card Found");
  }
  else {
  Serial.println("SD Card Not Found");
  }
  dataFile = SD.open("/Study_room_log.csv", FILE_WRITE);
  dataFile.println("Seconds,Event,Student ID");
  dataFile.close();

  // RFID code
  rfid.PCD_Init();
  delay(10);
  rfid.PCD_DumpVersionToSerial();
  Serial.println("Tap a card...");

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
}

void loop()
{
  // Card detection
  if (rfid.PICC_IsNewCardPresent() == true && rfid.PICC_ReadCardSerial() == true) {
    String uid = getUID();
    onCardScanned(uid);
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
  }

  // Timer
  if (indicatorOn == true && millis() - indicatorStart >= indicatorTime) {
    onTimerExpired();
  }

  // Help & Interrupt
  if (buttonHelpFlag == true) { // If the ISR raised the flag...
    buttonHelpFlag = false;     // lower flag first, so the press is handled once
    buttonHelpCallback();       // then call the handler
  }

  // Occupancy warning and auto sign-out timer
  if (isRoomBusy() == true && occupyTimerActive == true) {
    unsigned long elapsedOccupy = millis() - occupyStart;

    if (warningSent == false && elapsedOccupy >= WARNING_TIME) {
      warningSent = true;
      Serial.println("WARNING: 15 seconds elapsed, auto sign-out soon");
    }

    if (elapsedOccupy >= AUTO_SIGNOUT_TIME) { // elapsedOccupy = millis - occupyStart
      onAutoCheckOut();                       // elapsedOccupy = 15000 - 10000 = 5000
    }                                         // elapsedOccupy >= AUTO_SIGNOUT_TIME
  }                                           // 5'000 >= 30'000 (No, so keep going)

  // Read temperature every 2 seconds
  if (millis() - lastsensorreading >= sensorreadinginterval) {
    // If 2 seconds have passed since the last reading,...
    // ...take a new reading and update last reading time
    lastsensorreading = millis();
    readTemperature(); // Read temperature and update average
    whenTooHot();
  }
}
