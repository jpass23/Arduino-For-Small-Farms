
/*The sketch below runs the RESIDENT, a greenhouse attendant 
INPUTS: 
* temperature and humidity from XY-MD02 (SHT40) --one for greehnouse and one for outside (ambient)
* soil moisture from an analog probe
* light from a photoresistor
*time and date from a DS3231 RTD module
*two potentiometers that allow user adjustment of target temperature and temperature delta 

OUTPUTS:
* micro SD card data log
* two 120 VAC relays for fans, auto-louvers
* two 24 VDC relays for reversing motors for roll up sides
* one 24 vdc relay for irrigation solenoid which is currently not in use
* possible wifi connection for warning messages
* LCD I2C display
*/
//this sketch adds some common sense filters (sanity filter and spike filter) to the temp/hum readings


//========================================================================BEGIN DECLARATIONS=========================================================
#include <RTClib.h>  //includes the library for using the DS3231 Time module
RTC_DS3231 rtc;      // sets up the time module

#include <Wire.h>                           //needed for lcd
#include <hd44780.h>                        //lcd library
#include <hd44780ioClass/hd44780_I2Cexp.h>  // I2C expander i/o class header for library
hd44780_I2Cexp lcd;                         // Declare lcd object


#include <ModbusMaster.h>    //library for XY-MD02 sensor
#include <SoftwareSerial.h>  //library for XY-MD02 sensor


#define targetTempPotPin A0
#define deltaTempPotPin A1

#define relayTwoPin A2  // two and three are the reversing motor relays for the roll up sides
#define relayThreePin A3

//A4 pin is shared (by necessity) between the rtd clock SDA and the digital display I2C SDA
//A5 pin is shared (by necessity) between the rtd clock SCL and the digital display I2C SCL

#define relayFourPin 4      //four is the relay for the irrigation solenoid--it uses DIGITAL PIN 4
#define insolationPin A6    //analog read for the light meter
#define soilMoisturePin A7  //analog read for the soil moisture probe
// Define SoftwareSerial pins for RS485 communication
#define RS485_RX_PIN 2  // Connects to TXD/TX of the RS485 module
#define RS485_TX_PIN 3  // Connects to RXD/RX of the RS485 module
#define speakerPin 7    // output to speaker to play before motion

#define relayZeroPin 8  // zero and one are the 120vac relays zero can be connected to a fan
#define relayOnePin 9 // one can be connected to a second fan or an automatic louvre

//digital pin 10 is the "CS" pin on the microSD card module this is chosen below where the SD library is included
//digital pin 11 is (by necessity) the microSD card module MOSI
//digital pin 12 is (by necessity) the micro SD card module MISO
// digital pin 13 is (by necessity) the micro SD card module SCK

SoftwareSerial rs485Serial(RS485_RX_PIN, RS485_TX_PIN);  //establishes rx and tx communication on pins 2 and 3
//==========================================================DATA STRUCTURES=======================================================================
struct Sensor {
  ModbusMaster module;
  uint8_t slaveID;
  float temperature;
  float humidity;
};

//==========================================================END DATA STRUCTURES=======================================================================

//these next six variables in the sensor struct are the addresses of the sensors, the temp, and hum.  
Sensor ambientSensor = {{}, 1, 0, 0};
Sensor greenhouseSensor = {{}, 2, 0, 0};

float grnhouseTargetTemp1 = 75.0;  //Fahrenheit! these are the variables for two target temperatures in the greehnouse and a delta, or hysteresis
float grnhouseTempDelta = 5.0;  //Fahrenheit!  This is the amount above and below the target temp the greehnouse drifts before the sides move
float grnhouseTargetTemp2 = grnhouseTargetTemp1 +  grnhouseTempDelta;  //this is the amount above the targetTemp before the fan comes on

int soilMoisture;             //this stores the soil moisture as a number 0-100
int soilTargetMoisture = 50;  //this is the moisture expressed on a 0-100 scale
int soilMoistureDelta = 10;   // this is the hysteresis for the soil moisture target

int stateOfSides = 1;  //this is a state variable that can either be 1 (sides DOWN), 2 (sides HALF WAY UP), or 3 (sides UP), start in the down position
bool fanOn = false;    // this variable stores the condition of the fan (1 means fan is ON, 0 means fan is OFF)
bool waterOn = false;  //this variable stores the condition of the irrigation solenoid (1 means ON, 0 means OFF)

int insolation;  //this variable stores the light level on a 0-100 scale

#include <SPI.h>            //library for Serial Peripheral Interface communication
#include <SD.h>             //library for microSD card
const int chipSelect = 10;  // sets pin 10 for CS on the microSD module pinout
char* fileName = "grnhs.txt";                //specifies what file arduino will be writing to

//variables for timer on for the microSD card write function
unsigned long writeInterval = 5000;//in the main loop this can be set to 5 seconds or 15 minutes
unsigned long writeTime;
unsigned long startTime1 = 0;

//variables for the timer on the function to read the sensors
unsigned long readInterval = 3000;
unsigned long readTime;
unsigned long startTime2 = 0;

//variables used for timer when roll up motor is in state 2 (half way up)
unsigned long halfWayDuration = (15.0 * 60.0 * 1000.0);  //the time to wait in the half-way position before re-checking temperatures ie 15 minutes
unsigned long halfWayTime;                         //the time elapsed since the roll up sides reached half way
unsigned long startTime3 = 0.0;                      //the millis time when the roll up sides reached state 2 (half way)


int i = 0;  //i is a counter integer for the sensor filter

//====================================begin declarations for tone melody subroutines================================
#include "pitches.h"  //gets library of tones
#define REST 0        //defines rest as zero tones
int tempo;            //stores the tempo of the songs
//=======end declarations for tone melody subroutines=============

//==========================================================END DECLARATIONS======================================================================

//==============================================================BEGIN SET UP======================================================================

void setup() {

  Serial.begin(9600);  //begine serial communication
  //unsigned long start = millis();  // Wait up to 3 seconds for serial, then move on
  //while (!Serial && (millis() - start < 3000)) {
  // Wait up to 3 seconds for serial, then move on
  // }
  setupSD();  //Setup SD card logger

  delay(20);

  rtc.begin();  // Initialize the DS3231 realtimeclock object

  setupLCD();

  initializePins();  //set up pins as input or output and write the pins high for turning on the temp/hum sensors


  Serial.println("Initializing Multi-Sensor XY-MD02 SHT Modbus Client...");

  // Initialize Software Serial at the default 9600 baud rate of XY-MD02
  rs485Serial.begin(9600);


#ifdef RS485_CONTROL_PIN
  pinMode(RS485_CONTROL_PIN, OUTPUT);
  digitalWrite(RS485_CONTROL_PIN, LOW);
  sensor.preTransmission(preTransmission);
  sensor.postTransmission(postTransmission);
#endif
}

//==============================================================END SET UP=======================================================================

//===============================================================BEGIN MAIN LOOP==================================================================

void loop() {
  readInterval = (1000 * 5);  //the read interval in milliseconds for the readSensors function which gets the temperatures and humidities
  readTime = (millis() - startTime2);
  if (readTime > readInterval) {
    readSensors(ambientSensor);          //gets readings from sensor ID 1
    delay(200);             //short delay to empty buffer or something like that
    readSensors(greenhouseSensor);          // gets temperature and humidity from sensor ID 2
    readSoilMoisture();
    readInsolation();
    startTime2 = millis();  //resets the timer
  }
  readPotentiometers(grnhouseTargetTemp1, grnhouseTargetTemp2, grnhouseTempDelta);
  displayLCD();  //displays things on LCD (4x20)

  if (i >= 10) {        //only call the logic and control if the sensor readings are mature and being properly filtered
    logicAndControl();  //controls the relay based on the conditions
  } else {
    Serial.print(F("i = "));
    Serial.print(i);
    Serial.println(F("    Sensor readings are stabilizing"));
  }
  printToMonitor();  //prints data to Serial Monitor if a computer is connected with an active serial monitor


  //writeInterval = (1000 * 15);  //writes every 15 seconds
  writeInterval = 900000;  //writes every 15 minutes
  writeTime = (millis() - startTime1);
  if (writeTime > writeInterval) {
    writeToSD(fileName, greenhouseSensor, ambientSensor, stateOfSides);  //writes data to microSD card
    startTime1 = millis();
  }

  delay(100);
}

//==========================================================END MAIN LOOP=======================================================

//===========================================================BEGIN SUBROUTINES==============================================================

//===========================================================SETUP SUBROUTINES================================================================
/*void setupSD() {
  Serial.print(F("Initializing SD card..."));

  if (!SD.begin(chipSelect)) {
    Serial.println(F("initialization failed. Things to check:"));
    Serial.println(F("1. is a card inserted?"));
    Serial.println(F("2. is your wiring correct?"));
    Serial.println(F("3. did you change the chipSelect pin to match your shield or module?"));
    Serial.println(F("Note: press reset button on the board and reopen this Serial Monitor after fixing your issue!"));
    while (true)
      ;
  }
  Serial.println(F("SD initialization done."));
}
*/
//========================================================

bool setupSD() {  // Changed return type to bool to track success
  Serial.print(F("Initializing SD card..."));

  if (!SD.begin(chipSelect)) {
    Serial.println(F("initialization failed. Things to check:"));
    Serial.println(F("1. is a card inserted?"));
    Serial.println(F("2. is your wiring correct?"));
    Serial.println(F("3. did you change the chipSelect pin to match your shield or module?"));

    return false;  // Return false instead of hanging forever
  }

  Serial.println(F("SD initialization done."));
  return true;  // Return true on success
}





//================================================================

void setupLCD() {
  lcd.begin(20, 4);
  lcd.init();  // Initialize the lcd object, clear it, turn on the backlight, set the cursor (?)
  lcd.clear();
  lcd.backlight();
  lcd.setCursor(0, 0);
}
//==================================================================

void initializePins() {
  pinMode(targetTempPotPin, INPUT);
  pinMode(deltaTempPotPin, INPUT);

  pinMode(relayZeroPin, OUTPUT);
  pinMode(relayOnePin, OUTPUT);
  pinMode(relayTwoPin, OUTPUT);
  pinMode(relayThreePin, OUTPUT);
  pinMode(relayFourPin, OUTPUT);
  pinMode(insolationPin, INPUT);
  pinMode(soilMoisturePin, INPUT);
  pinMode(speakerPin, OUTPUT);

  digitalWrite(relayZeroPin, LOW);   //turn off relay that controls fan
  digitalWrite(relayOnePin, LOW);    //turn off relay for 120vac output (louver motor)
  digitalWrite(relayTwoPin, LOW);    //turn off relays that control roll-up motor
  digitalWrite(relayThreePin, LOW);  //turn off relays that control roll-up motor
  digitalWrite(relayFourPin, LOW);   //turn off relay that controls irrigation solenoid
}

//=============================================================END SETUP SUBROUTINES===============================================================

//===========================================================BEGIN READ SENSOR SUBROUTINE=============================================
void readSoilMoisture(){
  soilMoisture = map(analogRead(soilMoisturePin), 0, 1023, 100, 0);
}
void readInsolation(){
  insolation = map(analogRead(insolationPin), 0, 1023, 0, 100);
}

void readSensors(Sensor &sensor) {
  uint8_t result;
  float incomingTemp;
  float incomingHum;

  sensor.module.begin(sensor.slaveID, rs485Serial);  
  result = sensor.module.readInputRegisters(0x0001, 2); // Read 2 registers: 0x0001 (Temperature) and 0x0002 (Humidity)

  Serial.print("--- Sensor ID [");
  Serial.print(sensor.slaveID);
  Serial.println("] ---");

  if (result == sensor.module.ku8MBSuccess) {
    // Read response buffers (values are returned scaled up by 10)
    int16_t rawTemperature = sensor.module.getResponseBuffer(0);
    uint16_t rawHumidity = sensor.module.getResponseBuffer(1);

    // Scale down by 10.0 to get actual floating point metrics
    incomingTemp = rawTemperature / 10.0; 
    incomingTemp = ((incomingTemp * 9.0) / 5.0 + 32.0); //converts to farenheit
    incomingHum = rawHumidity / 10.0;

    // Print metrics to Serial Monitor
    Serial.print("Temperature: ");
    Serial.print(incomingTemp);
    Serial.print(" °F | Humidity: ");
    Serial.print(incomingHum);
    Serial.println(" %");
  } else {
    // Print Modbus failure status codes (e.g., 0xE2 for timeout errors)
    Serial.print("Modbus Read Error! Status Code: 0x");
    Serial.println(result, HEX);
  }
  Serial.println();  // Extra line for cleaner visual formatting
  //send temperature and humidity readings to filtering subroutine:
  cleanSensorReading(sensor, incomingTemp, incomingHum);
}

//===================================================END READ SENSOR SUBROUTINE==================================



//===============================================SUBROUTINE TO FILTER SENSOR READINGS=============================================

void cleanSensorReading(Sensor &sensor, float incomingTemp, float incomingHum) {
  if (i < 10) {                                              //for the first 9 sensor readings don't use sanity and spike filters
    i = i + 1;                                                 //increments counter
    sensor.temperature = incomingTemp;
    sensor.humidity = incomingHum;
  }

  if (i >= 10) {                                             //once there are 9 readings ...
    if (incomingTemp > -30.0 && incomingTemp < 150.0) {  //only keep the new temperature if it is within the "sanity" range
      if (abs(incomingTemp - sensor.temperature) < 10.0) {     //only keep the new temperature if the change in degF is less than 10 F."spike filter"
        sensor.temperature = incomingTemp;                    //reading passes filters! Let it through
      }
    } else {  //if the new reading fails the sanity and spike checks, then the value that goes to the logic control doesn't change
      Serial.println(F("Greenhouse sensor problem "));
    }
    if (incomingHum >= 00.0 && incomingHum <= 100.0) {  //only keep the new humidity if it is within the "sanity" range
      if (abs(incomingHum - sensor.humidity) < 10.0) {      //only keep the new humidity if the change in % is less than 10 ."spike filter"
        sensor.humidity = incomingHum;                    //reading passes filters! Let it through
      }
    } else {    //if the new reading fails the sanity and spike checks, then the value that goes to the logic control doesn't change
      Serial.println(F("Greenhouse sensor problem "));
    }
  }
}
//=================================================END  CLEAN SENSOR READINGS SUBROUTINE===========================================================

//==========================================================FUNCTION TO READ POTENTIOMETERS========================================
void readPotentiometers(float &target, float &target2, float &delta) {
  int rawTarget = analogRead(targetTempPotPin);
  int rawDelta = analogRead(deltaTempPotPin);
  target = map(rawTarget, 0, 1023, 55.0, 85.0);
  delta = map(rawDelta, 0, 1023, 5.0, 15.0);
  target2 = target + delta;  
}
//=======================================================END FUNCTION TO READ POTENTIOMETERS==========================================

void displayLCD() {
  //==================================================SUBROUTINE TO DISPLAY INFO ON THE LCD SCREEN======================================================
  // Now display the greehnouse and ampbient temperature and humidity on the lcd
  lcd.setCursor(0, 0);
  lcd.print(F("GH: "));
  lcd.print(greenhouseSensor.temperature);
  lcd.print(F("F--"));
  lcd.print(greenhouseSensor.humidity);
  lcd.print(F("%rH"));

  lcd.setCursor(0, 1);
  lcd.print(F("AMB:"));
  lcd.print(ambientSensor.temperature);
  lcd.print(F("F--"));
  lcd.print(ambientSensor.humidity);
  lcd.print(F("%rH"));


  lcd.setCursor(0, 2);
  lcd.print(F("SUNLITE:"));
  lcd.print(insolation);
  lcd.print(F(" %"));

  lcd.setCursor(0, 3);
  lcd.print(F("TARG:"));
  lcd.print(int(grnhouseTargetTemp1));
  lcd.print(F("F,"));
  lcd.print(F(" DELTA:"));
  lcd.print(int(grnhouseTempDelta));
  lcd.print(F("F"));

  delay(20);


  //===================================================END LCD SUBROUTINE================================================================================
}
void printToMonitor() {
  //=====================================================SUBROUTINE TO PRINT TO SERIAL MONITOR===========================================================
  // Send date to serial monitor
  DateTime now = rtc.now();
  Serial.print(now.timestamp(DateTime::TIMESTAMP_DATE));
  Serial.print(F(" -- "));
  // Send time to serial monitor
  Serial.println(now.timestamp(DateTime::TIMESTAMP_TIME));

  // Printing the temperature and humidity on the serial monitor

  Serial.print(F("Greenhouse Temperature F:  "));
  Serial.println(greenhouseSensor.temperature);
  Serial.print(F("Greenhouse Humidity:  "));
  Serial.println(greenhouseSensor.humidity);

  Serial.print(F("ambient Temperature F:  "));
  Serial.println(ambientSensor.temperature);
  Serial.print(F("ambient Humidity:  "));
  Serial.println(ambientSensor.humidity);


  Serial.print(F("Soil Moisture:  "));
  Serial.println(soilMoisture);

  Serial.print(F("Sunlight Insolation:  "));
  Serial.println(insolation);

  Serial.print(F("Target Temp:  "));
  Serial.println(grnhouseTargetTemp1);

  Serial.print(F("Temp Delta:  "));
  Serial.println(grnhouseTempDelta);

  if (stateOfSides == 3) {
    Serial.println(F("motor is UP"));
  }
  if (stateOfSides == 2){
    Serial.println(F("motor is HALFWAY"));
   }
  if (stateOfSides ==1){
    Serial.println(F("motor is DOWN"));
    }
  

  if (fanOn == true) {
    Serial.println(F("fan is ON"));
  } else {
    Serial.println(F("fan is OFF"));
  }
  if (waterOn == true) {
    Serial.println(F("water is ON"));
  } else {
    Serial.println(F("water is OFF"));
  }


  delay(50);
  //=======================================================END SERIAL MONITOR SUBROUTINE===============================================
}

void writeToSD(char* fileName, Sensor greenhouseSensor, Sensor ambientSensor, int stateOfSides) {
  //=======================================================SUBROUTINE TO WRITE DATA TO MICROSD CARD=====================================
  //open file on micro-sd card and write data to file
  // open the file. note that only one file can be open at a time,
  // so you have to close this one before opening another.
  File myFile = SD.open(fileName, FILE_WRITE);  //greenhouse.txt is the file name, FILE_WRITE tells the computer that this is a write operation

  // if the file opened okay, write to it:
  if (myFile) {
    DateTime now = rtc.now();
    Serial.print(F("Writing to grnhs.txt..."));
    //with the file open, write the date, time, temp, and humidity separated by commas
    myFile.print(now.timestamp(DateTime::TIMESTAMP_DATE));
    myFile.print(F(","));
    myFile.print(now.timestamp(DateTime::TIMESTAMP_TIME));

    myFile.print(F(","));
    myFile.print(greenhouseSensor.temperature);
    myFile.print(F(","));
    myFile.print(greenhouseSensor.humidity);

    myFile.print(F(","));
    myFile.print(ambientSensor.temperature);
    myFile.print(F(","));
    myFile.print(ambientSensor.humidity);

    myFile.print(F(","));
    myFile.println(stateOfSides);

    // close the file:
    myFile.close();
    Serial.println(F("done."));
  } else {
    // if the file didn't open, print an error:
    Serial.println(F("error opening grnhs.txt"));
  }
  delay(100);
  //=======================================================END MICRO SD CARD SUBROUTINE=======================================================
}

//==============================================================BEGIN LOGIC AND CONTROL SUBROUTINE===================================================

void logicAndControl() {
  //this logic toggles the state of the Greenhouse roll up sides between 3 possible states: 1; all the way DOWN, 2: half way UP, 3;all the way UP

  if (stateOfSides == 1) {                                                  //if the roll up sides are down
    if (greenhouseSensor.temperature >= (grnhouseTargetTemp1 + grnhouseTempDelta)) {  //and inside the greehnouse is warmer than target + delta
      if (ambientSensor.temperature >= (grnhouseTargetTemp1 - grnhouseTempDelta)) {      //and if the outside temperature is warmer than target-deltaT
        tone_melody_beethoven();                                           //play the about-to-open song
        digitalWrite(relayTwoPin, HIGH);                                   //this activates the 24 vdc relay scheme to open the roll-up sides
        delay(200.0 * 1000.0);                                                  //wait 90 seconds for roll-up motor to do its thing
        digitalWrite(relayTwoPin, LOW);                                    //this turns off the relay
        stateOfSides = 3;                                                  //changes the state of sides to 3: all the way UP
      }
      if (ambientSensor.temperature < (grnhouseTargetTemp1 - grnhouseTempDelta)) {       //and if the outside temperature is colder than target-deltaT
        tone_melody_beethoven();                                           //play the about-to-open song
        digitalWrite(relayTwoPin, HIGH);                                   //this activates the 24 vdc relay scheme to open the roll-up sides
        delay(45.0 * 1000.0);                                                  //wait 45 seconds for roll-up motor to do its thing
        digitalWrite(relayTwoPin, LOW);                                    //this turns off the relay and stops the sides half way up
        stateOfSides = 2;                                                  //changes the state of side to 2: half way UP
        startTime3 = millis();                                             //starts the timer for state 2
      }
    }
  }

  if (stateOfSides == 2) {                                                  //if the roll up sides are half way up...
    halfWayTime = millis() - startTime3;                                   //re-calculate how long the sides have been at halfway
    Serial.print(F("seconds remaining at half way:  "));
    Serial.println((halfWayDuration - halfWayTime)/1000.0);

    if (halfWayTime > halfWayDuration) {                                   //if it's been more than the duration time then...
      if (greenhouseSensor.temperature > (grnhouseTargetTemp1 + grnhouseTempDelta)) {  //and inside the greehnouse is warmer than the high temp (target + delta)
        tone_melody_beethoven();                                           //play the about-to-open song
        digitalWrite(relayTwoPin, HIGH);                                   //this activates the 24 vdc relay scheme to open the roll-up sides
        delay(200.0 * 1000.0);                                                  //wait 200 seconds for roll-up motor to do its thing
        digitalWrite(relayTwoPin, LOW);                                    //this turns off the relay
        stateOfSides = 3;                                                  //changes the state of sides to 3: all the way UP
      }
      else if (greenhouseSensor.temperature < (grnhouseTargetTemp1 - grnhouseTempDelta)) {  //and inside the greehnouse is cooler than low temp (target - delta)
        tone_melody_brahms();                                             //play the about-to-close song
        digitalWrite(relayThreePin, HIGH);                                //this activates the 24 vdc relay scheme to close the roll up sides
        delay(200.0 * 1000.0);                                                 //wait 200 seconds for roll-up sides to close all the way
        digitalWrite(relayThreePin, LOW);                                 //this turns off the relay
        stateOfSides = 1;                                                 //changes the state of side to 1; all the way down
      } 
      else {                                                            //if the temperature is still within deltaT of the target temperature
        stateOfSides = 2;                                                 //then leave the state unchanged
        startTime3 = millis();                                            //and re-start the timer for another duration time at half way up
      }
    }
  }

  if (stateOfSides == 3) {                                                 //if the roll up sides are Up
    if (greenhouseSensor.temperature < (grnhouseTargetTemp1 - grnhouseTempDelta)) {  //and inside the greehnouse is cooler than 65-5 = 60F
      if (ambientSensor.temperature >= 50.0) {                                         //and if the outside temperature is warmer than 50 F
        tone_melody_brahms();                                             //play the about-to-close song
        digitalWrite(relayThreePin, HIGH);                                //this activates the 24 vdc relay scheme to close the roll up sides
        delay(50.0 * 1000.0);                                                 //wait 50 seconds for roll-up sides to close half way
        digitalWrite(relayThreePin, LOW);                                 //this turns off the relay
        stateOfSides = 2;                                                 //changes the state of sides to 2: half way up
        startTime3 = millis();
      }
      if (ambientSensor.temperature < 50.0) {                                          //and if the outside temperature is colder than 50F
        tone_melody_brahms();                                             //play the about-to-close song
        digitalWrite(relayThreePin, HIGH);                                //this activates the 24 vdc relay scheme to close the roll up sides
        delay(200.0 * 1000.0);                                                 //wait 200 seconds for roll-up sides to close all the way
        digitalWrite(relayThreePin, LOW);                                 //this turns off the relay
        stateOfSides = 1;                                                 //changes the state of side to 1; all the way DOWN
      }
    }
  }

  if (fanOn == false) {                                                  //if the fan is off...
    if (greenhouseSensor.temperature >= (grnhouseTargetTemp2 + grnhouseTempDelta)) {  //and if the greenhouse is hotter than the target...
      //open the louver
      digitalWrite(relayZeroPin, HIGH);  //this activates the 120 vac relay for the fan
      digitalWrite(relayOnePin, HIGH);   //this activates the 120 vac relay for the louver
      fanOn = true;                      //changes the state of the fanOn variable to true which indicates the fan is running
    }
  }

  if (fanOn == true) {                                                   //if the sides
    if (greenhouseSensor.temperature <= (grnhouseTargetTemp2 - grnhouseTempDelta)) {  //this checks if the greenhouse is colder than the target, and...
      digitalWrite(relayZeroPin, LOW);                                   //this opens the relay and turns off the fan
      digitalWrite(relayOnePin, LOW);                                    //this opens the relay and turns off the fan
      //close the louver
      fanOn = false;  //changes the state of the fanOn variable to false which indicates the fan is not running
    }
  }

  /*irrigation control is temporarily disabled
  if (waterOn == false) {                                            //if the irrigation is off...
    if (soilMoisture <= (soilTargetMoisture - soilMoistureDelta)) {  //and if the soil is dryer than the target...
      digitalWrite(relayFourPin, HIGH);                              //this opens the relay for the irrigation solenoid
      waterOn = true;                                                //changes the state of the waterOn variable to indicate the irrigation is on
    }
  }

  if (waterOn == true) {                                             //if the irrigation is on...
    if (soilMoisture >= (soilTargetMoisture + soilMoistureDelta)) {  //and if the soil is wetter than the target...
      digitalWrite(relayFourPin, LOW);                               //this closes the relay for the irrigation solenoid
      waterOn = false;                                               //changes the state of the waterOn variable to indicate the irrigation is off
    }
  }
  */
}

//====================================================================END LOGIC AND CONTROL SUBROUTINE================================================

//==================================================================SUBROUTINE TO PLAY BEETHOVEN========================================================
void tone_melody_beethoven() {
  // notes of the moledy followed by the duration.
  // a 4 means a quarter note, 8 an eighteenth , 16 sixteenth, so on
  // !!negative numbers are used to represent dotted notes,
  // so -4 means a dotted quarter note, that is, a quarter plus an eighteenth!!
  int melody[] = {


    NOTE_E4,
    4,
    NOTE_E4,
    4,
    NOTE_F4,
    4,
    NOTE_G4,
    4,  //1
    NOTE_G4,
    4,
    NOTE_F4,
    4,
    NOTE_E4,
    4,
    NOTE_D4,
    4,
    NOTE_C4,
    4,
    NOTE_C4,
    4,
    NOTE_D4,
    4,
    NOTE_E4,
    4,
    NOTE_E4,
    -4,
    NOTE_D4,
    8,
    NOTE_D4,
    2,

    NOTE_E4,
    4,
    NOTE_E4,
    4,
    NOTE_F4,
    4,
    NOTE_G4,
    4,  //4
    NOTE_G4,
    4,
    NOTE_F4,
    4,
    NOTE_E4,
    4,
    NOTE_D4,
    4,
    NOTE_C4,
    4,
    NOTE_C4,
    4,
    NOTE_D4,
    4,
    NOTE_E4,
    4,
    NOTE_D4,
    -4,
    NOTE_C4,
    8,
    NOTE_C4,
    2,
  };
  tempo = 114;

  // sizeof giv/es the number of bytes, each int valsmaue is composed of two bytes (16 bits)
  // there are two values per note (pitch and duration), so for each note there are four bytes
  int notes = sizeof(melody) / sizeof(melody[0]) / 2;

  // this calculates the duration of a whole note in ms
  int wholenote = (60000 * 4) / tempo;

  int divider = 0, noteDuration = 0;

  // iterate over the notes of the melody.
  // Remember, the array is twice the number of notes (notes + durations)
  for (int thisNote = 0; thisNote < notes * 2; thisNote = thisNote + 2) {

    // calculates the duration of each note
    divider = melody[thisNote + 1];
    if (divider > 0) {
      // regular note, just proceed
      noteDuration = (wholenote) / divider;
    } else if (divider < 0) {
      // dotted notes are represented with negative durations!!
      noteDuration = (wholenote) / abs(divider);
      noteDuration *= 1.5;  // increases the duration in half for dotted notes
    }

    // we only play the note for 90% of the duration, leaving 10% as a pause
    tone(speakerPin, melody[thisNote], noteDuration * 0.9);

    // Wait for the specief duration before playing the next note.
    delay(noteDuration);

    // stop the waveform generation before the next note.
    noTone(speakerPin);
  }
}


//==============================END SUBROUTINE TO PLAY BEETHOVEN====================================================

//=======================================BEGIN SUBROUTINE TO PLAY BRAHMS =================================================

void tone_melody_brahms() {
  // notes of the moledy followed by the duration.
  // a 4 means a quarter note, 8 an eighteenth , 16 sixteenth, so on
  // !!negative numbers are used to represent dotted notes,
  // so -4 means a dotted quarter note, that is, a quarter plus an eighteenth!!
  int melody[] = {

    // Wiegenlied (Brahms' Lullaby)
    // Score available at https://www.flutetunes.com/tunes.php?id=54

    NOTE_G4,
    4,
    NOTE_G4,
    4,  //1
    NOTE_AS4,
    -4,
    NOTE_G4,
    8,
    NOTE_G4,
    4,
    NOTE_AS4,
    4,
    REST,
    4,
    NOTE_G4,
    8,
    NOTE_AS4,
    8,
    NOTE_DS5,
    4,
    NOTE_D5,
    -4,
    NOTE_C5,
    8,
    NOTE_C5,
    4,
    NOTE_AS4,
    4,
    NOTE_F4,
    8,
    NOTE_G4,
    8,
    NOTE_GS4,
    4,
    NOTE_F4,
    4,
    NOTE_F4,
    8,
    NOTE_G4,
    8,
    NOTE_GS4,
    4,
    REST,
    4,
    NOTE_F4,
    8,
    NOTE_GS4,
    8,
    NOTE_D5,
    8,
    NOTE_C5,
    8,
    NOTE_AS4,
    4,
    NOTE_D5,
    4,
    NOTE_DS5,
    8,


  };
  tempo = 85;
  // sizeof giv/es the number of bytes, each int valsmaue is composed of two bytes (16 bits)
  // there are two values per note (pitch and duration), so for each note there are four bytes
  int notes = sizeof(melody) / sizeof(melody[0]) / 2;

  // this calculates the duration of a whole note in ms
  int wholenote = (60000 * 4) / tempo;

  int divider = 0, noteDuration = 0;

  // iterate over the notes of the melody.
  // Remember, the array is twice the number of notes (notes + durations)
  for (int thisNote = 0; thisNote < notes * 2; thisNote = thisNote + 2) {

    // calculates the duration of each note
    divider = melody[thisNote + 1];
    if (divider > 0) {
      // regular note, just proceed
      noteDuration = (wholenote) / divider;
    } else if (divider < 0) {
      // dotted notes are represented with negative durations!!
      noteDuration = (wholenote) / abs(divider);
      noteDuration *= 1.5;  // increases the duration in half for dotted notes
    }

    // we only play the note for 90% of the duration, leaving 10% as a pause
    tone(speakerPin, melody[thisNote], noteDuration * 0.9);

    // Wait for the specief duration before playing the next note.
    delay(noteDuration);

    // stop the waveform generation before the next note.
    noTone(speakerPin);
  }
}
//==========================================================END OF SUBROUTINE TO PLAY BRAHMS=======================================================



//=====================================================================END OF PROGRAM==================================================================
