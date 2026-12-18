/*
*This sketch combines a arduino nano with a DS3231 clock module, two XY-MD02 temp/hum sensors, and a micro-sd card module
*It also allows as input the type of grain being dried (as reference to equations that estimate the equilibrium Moisture Content for a given air temp and rH) 
*And allows as input the latest measured MC as inputed with a potentiometer by the farmer
*The output is a relay that controls a blower on a plenum style grain drying bin.
*The program helps control and monitor grain drying
*Remember, to first set the day, time, and date on ds3231 use DS3231Serial_Easy_Lu or some other sketch that sets the day, time, and date
* check the pinout on your GrainBrain!  They could be different!
*/

//============================================================================BEGIN DECLARATIONS===========================================

#include <RTClib.h>  //includes the library for using the DS3231 Time module
RTC_DS3231 rtc;      // sets up the time module


#include <Wire.h>                           //needed for lcd
#include <hd44780.h>                        //lcd library
#include <hd44780ioClass/hd44780_I2Cexp.h>  // I2C expander i/o class header for library
hd44780_I2Cexp lcd;                         // Declare lcd object

//declarations for XY-MD02 sensors and RS485 communication
#include <ModbusMaster.h>
#include <SoftwareSerial.h>

#define RS485_RX_PIN 2 // Connects to TXD/TX of the RS485 module
#define RS485_TX_PIN 3 // Connects to RXD/RX of the RS485 module

SoftwareSerial rs485Serial(RS485_RX_PIN, RS485_TX_PIN);
ModbusMaster node;
float temperature;                                       //stores temperature from one of the sensors
float humidity;                                          //stores humidity from one of the sensors

#include <SPI.h>            //library for Serial Peripheral Interface communication
#include <SD.h>             //library for microSD card
const int chipSelect = 5;  // sets pin 5 for CS on the microSD module pinout
File myFile;                //creates a file for the micro SD card

int potPin = A1;      //declare the potentiometer pin A1
int potVolt = 0;      // will be the voltage of the dimmer (0-5 volts), read as a integer from 0-1023
float grainMCx2 = 0;  //a variable for the entering of the grain moisture content times two to avoid the integer math problem of the mapping function
float grainMC = 0;    //a varialble for entering the grain moisture content with resolution of 0.5%

int grainTypePotPin = A2;  //potentiometer to select grain type
int grainTypePotVolt = 0;  //variable that potentiometer voltage is read into
const int numberOfGrains = 8;
char *grainType[numberOfGrains] = { "Shelled Corn", "Cob Corn", "Oats", "Durum Wheat", "Red Wheat", "Sunflower", "Pinto Beans", "Black Beans" };  //this string array holds the different types of grain
int i = 0;                                                                                                                                        //i is the variable that stores the grain type, integer from 0 to (number of grains)


//variables for timer on for the microSD card write function
unsigned long writeInterval = 5000;
unsigned long runTime;
unsigned long startTime1 = 0;

//variables for the timer on the function to read the sensors
unsigned long readInterval = 3000;
unsigned long readTime;
unsigned long startTime2 = 0;

//variables used for the function that checks for the difference in water vapor pressure
float inletP;        //units are pressure: hectoPascals hPa
float outletP;       //units are pressure: hectoPascals hPa
float AHDifference;  //difference in pressure hPa
float inletSatP;     //pressure in hPa
float outletSatP;    //pressure in hPa
float ahThreshold;   //the threshold difference in humidity (as measured by h2o vapor pressure) at which blower shuts off
float newInletTemp;  //this is the temperature that gets sent to the sensor filter
float newInletHum;
float oldInletTemp;  //this is the last temperature that gets reused for the logic block if the new temperature fails the sensor filter
float oldInletHum;
float newOutletTemp;
float newOutletHum;
float oldOutletTemp;
float oldOutletHum;
int j = 0;  //counter variable for sensor filter

// global variables used in grain EMC calculator
float mcEq;

//global variables used in logicAndControl subroutine
int blowerOn;
unsigned long blowerTimer;
const int relayPin = 7;
unsigned long minVentilationTime;  //5 seconds for testing reset to 4 hours
unsigned long maxOffTime;          //20 seconds for testing reset to 4 hours



//============================================================END DECLARATIONS=======================================================


//=============================================================BEGIN SETUP==========================================================
void setup() {
  Serial.begin(9600);

  setupSD();  //Setup SD card logger

  delay(20);

  setupLCD();

  rtc.begin();  // Initialize the DS3231 realtimeclock object

  pinMode(potPin, INPUT);           //turn on potPin as input this will input the grain MC
  pinMode(grainTypePotPin, INPUT);  //turn on grainType potentiomenter as input

  //initialize the logicandControl variables
  pinMode(relayPin, OUTPUT);
  blowerTimer = millis();
  digitalWrite(relayPin, HIGH);  //turn on blower
  blowerOn = 1;                  //set blower state variable to true

  Serial.println("Initializing Multi-Sensor XY-MD02 SHT Modbus Client...");

  // Initialize Software Serial at the default 9600 baud rate of XY-MD02
  rs485Serial.begin(9600);

#ifdef RS485_CONTROL_PIN
  pinMode(RS485_CONTROL_PIN, OUTPUT);
  digitalWrite(RS485_CONTROL_PIN, LOW);
  node.preTransmission(preTransmission);
  node.postTransmission(postTransmission);
#endif
}
//====================================================================END SETUP============================================================



//=============================================================================MAIN LOOP================================================================
void loop() {

  readInterval = (1000 * 5);  //the read interval in milliseconds for the readSensors function
  readTime = (millis() - startTime2);
  if (readTime > readInterval) {
    readSensor(1);          //gets readings from sensor ID 1
    delay(200);             //short delay to empty buffer or something like that
    readSensor(2);          // gets temperature and humidity from sensor ID 2
    startTime2 = millis();  //resets the timer
  }

  readGrainType();  //reads potentiometer to detect selected grain type

  readGrainMC();  //farmer tests grian and inputs moisture content using potentiometer

  displayLCD();  //displays things on LCD (4x20)

  humidityDifference();  //calculates the differential of H20 vapor pressure. A positive difference indicates drying

  if (i >= 0 && i <= 4) {  //for the first 5 grain types use the following equation
    calculateEMCOswin();   //calculates the Equilibrium Moisture Content given the grain type, inlet air temp and rH using the Modified Oswin equation
  }

  if (i >= 5 && i <= 7) {  //for the last 3 grain types use the following equation
    calculateEMCHalsey();  //calculates the EMC given the grain type, inlet air temp, and rH using the Modified Halsey Equation
  }

  logicAndControl();  //controls the relay based on the conditions

  printToMonitor();  //prints data to Serial Monitor if a computer is connected with an active serial monitor


  //writeInterval = (1000 *5);  //writes every 5 seconds
  writeInterval = 900000;  //writes every 15 minutes
  runTime = (millis() - startTime1);
  if (runTime > writeInterval) {
    writeToSD();  //writes data to microSD card
    startTime1 = millis();
  }

  delay(100);
}
//==========================================================END MAIN LOOP=================================================================




//===========================================================BEGIN SUBROUTINES==============================================================


//=====================================================SUBROUTINE TO SET UP MICRO SD CARD=======================================
bool setupSD() { // Changed return type to bool to track success
  Serial.print(F("Initializing SD card...")); 
  
  if (!SD.begin(chipSelect)) { 
    Serial.println(F("initialization failed. Things to check:")); 
    Serial.println(F("1. is a card inserted?")); 
    Serial.println(F("2. is your wiring correct?")); 
    Serial.println(F("3. did you change the chipSelect pin to match your shield or module?")); 
    
    return false; // Return false instead of hanging forever
  } 
  
  Serial.println(F("SD initialization done.")); 
  return true; // Return true on success
}
//=================================================END MICRO SD CARD MODULE SET UP SUBROUTINE======================================

//=================================================BEGIN SUBROUTINE TO SET UP LCD===============================================
void setupLCD() {
  lcd.begin(20, 4);
  lcd.init();  // Initialize the lcd object, clear it, turn on the backlight, set the cursor (?)
  lcd.clear();
  lcd.backlight();
  lcd.setCursor(0, 0);
}
//==================================================END LCD SET UP SUBROUTINE=====================================================

//===========================================================BEGIN READ SENSOR SUBROUTINE=============================================

void readSensor(uint8_t slaveId) {
  uint8_t result;
  
  // Dynamically reassign the target Modbus Slave ID
  node.begin(slaveId, rs485Serial);
  
  // Read 2 registers: 0x0001 (Temperature) and 0x0002 (Humidity)
  result = node.readInputRegisters(0x0001, 2);
  
  Serial.print("--- Sensor ID [");
  Serial.print(slaveId);
  Serial.println("] ---");
  
  if (result == node.ku8MBSuccess) {
    // Read response buffers (values are returned scaled up by 10)
    int16_t rawTemperature = node.getResponseBuffer(0);
    uint16_t rawHumidity = node.getResponseBuffer(1);
    
    // Scale down by 10.0 to get actual floating point metrics
     temperature = rawTemperature / 10.0;
     humidity = rawHumidity / 10.0;
    
    // Print metrics to Serial Monitor
    Serial.print("Temperature: ");
    Serial.print(temperature);
    Serial.print(" °C | Humidity: ");
    Serial.print(humidity);
    Serial.println(" %");
  } else {
    // Print Modbus failure status codes (e.g., 0xE2 for timeout errors)
    Serial.print("Modbus Read Error! Status Code: 0x");
    Serial.println(result, HEX);
  }
  Serial.println(); // Extra line for cleaner visual formatting

  //send temperature and humidity readings to filtering subroutine:
  cleanSensorReading(slaveId, temperature, humidity);
}
//===================================================END READ SENSOR SUBROUTINE==================================


//===============================================SUBROUTINE TO FILTER SENSOR READINGS=============================================

void cleanSensorReading(uint8_t slaveId, float, float) {
  j = j + 1;                                               //increments counter
  if (j < 10) {                                            //for the first 9 sensor readings don't use sanity and spike filters
    if (slaveId == 2) {                                    //sensor slaveId=2 is Outlet
      newOutletTemp = ((temperature * 9.0) / 5.0 + 32.0);  //Fahrenheit
      newOutletHum = humidity;
      oldOutletTemp = newOutletTemp;
      oldOutletHum = newOutletHum;
    }
    if (slaveId == 1) {                                   //sensor with slaveId = 1 is Inlet temperature and humidity
      newInletTemp = ((temperature * 9.0) / 5.0 + 32.0);  //Fahrenheit!
      newInletHum = humidity;
      oldInletTemp = newInletTemp;
      oldInletHum = newInletHum;
    }
  }
  if (j >= 10) {                                           //once there are 9 readings ...
    if (slaveId == 2) {                                    // sensor with slaveId = 2 is Outlet
      newOutletTemp = ((temperature * 9.0) / 5.0 + 32.0);  //Fahrenheit
      newOutletHum = humidity;
      if (newOutletTemp > -30.0 && newOutletTemp < 150.0) {  //only keep the new temperature if it is within the "sanity" range
        if (abs(newOutletTemp - oldOutletTemp) < 10.0) {     //only keep the new temperature if the change in degF is less than 10 F."spike filter"
          oldOutletTemp = newOutletTemp;
        }
      } else {  //if the new reading fails the sanity and spike checks, then the value that goes to the logic control doesn't change, and the sensor reboots
        newOutletTemp = oldOutletTemp;
        Serial.println(F("Outlet sensor problem "));
      }
      if (newOutletHum >= 00.0 && newOutletHum <= 100.0) {  //only keep the new humidity if it is within the "sanity" range
        if (abs(newOutletHum - oldOutletHum) < 10.0) {      //only keep the new humidity if the change in % is less than 10 ."spike filter"
          oldOutletHum = newOutletHum;
        }
      } else {
        newOutletHum = oldOutletHum;  //throw out the new sensor reading by substituting in the old sensor reading
        Serial.println(F("Outlet sensor problem "));
      }
    }
    if (slaveId == 1) {                                   //sensor with slaveId=1 is the Inlet conditions sensor
      newInletTemp = ((temperature * 9.0) / 5.0 + 32.0);  //Fahrenheit!
      newInletHum = humidity;

      if (newInletTemp > -30.0 && newInletTemp < 150.0) {  //only keep the new temperature if it is within the "sanity" range
        if (abs(newInletTemp - oldInletTemp) < 10.0) {     //only keep the new temperature if the change in degF is less than 10 F."spike filter"
          oldInletTemp = newInletTemp;
        }
      } else {  //if the new reading fails the sanity and spike checks, then the value that goes to the logic control doesn't change, and the sensor reboots
        newInletTemp = oldInletTemp;
        Serial.println(F("Inlet sensor problem "));
      }
      if (newInletHum >= 00.0 && newInletHum <= 100.0) {  //only keep the new humidity if it is within the "sanity" range
        if (abs(newInletHum - oldInletHum) < 10.0) {      //only keep the new humidity if the change in % is less than 10 ."spike filter"
          oldInletHum = newInletHum;
        }
      } else {
        newInletHum = oldInletHum;
        Serial.println(F("Inlet sensor problem "));
      }
    }
  }
}
//=================================================END  CLEAN SENSOR READINGS SUBROUTINE===========================================================




//==================================================SUBROUTINE TO READ POTENTIOMETER FOR SELECTED GRAIN TYPE====================================
void readGrainType(void) {
  grainTypePotVolt = analogRead(grainTypePotPin);         // a simple analog read of the potentiometer which gets an integer between 0-1023
  i = map(grainTypePotVolt, 0, 1023, 0, numberOfGrains);  //maps the potentiometer read on to the number of possible grains to select
}
//===================================================END READ GRAIN TYPE SUBROUTINE=============================================================

void readGrainMC(void) {
  // ================================================SUBROUTINE TO READ POTENTIOMETER FOR LATEST GRAIN MC INPUT===============================================

  potVolt = analogRead(potPin);              //read the potentiometer voltage into the variable potVolt (0-1023), more resistance means lower voltage
  grainMCx2 = map(potVolt, 1023, 0, 0, 60);  //creates the grainMC variable from the pot input allows grianMC from 0%-30%
  grainMC = grainMCx2 / 2;                   //  to get the resolution to 0.5% it's necessary to change the integer (0-60) to a decimal (0-30 in increments of 0.5)
  // ========================================================END READ POTENTIOMETER SUBROUTINE===================================================
}

void displayLCD() {
  //==================================================SUBROUTINE TO DISPLAY INFO ON THE LCD SCREEN======================================================
  // Now display the temperature and humidity on the lcd, along with the selected grain type and the inputted MC and calculated EMC
  lcd.setCursor(0, 0);
  lcd.print(F("In: "));
  lcd.print(newInletTemp);
  lcd.print(F("F--"));
  lcd.print(newInletHum);
  lcd.print(F("%rH"));

  lcd.setCursor(0, 1);
  lcd.print(F("Out:"));
  lcd.print(newOutletTemp);
  lcd.print(F("F--"));
  lcd.print(newOutletHum);
  lcd.print(F("%rH"));

  lcd.setCursor(0, 2);
  lcd.print("                    ");  //erases previous characters from previous selected grain
  lcd.setCursor(0, 2);
  lcd.print(grainType[i]);

  lcd.setCursor(0, 3);
  lcd.print(F("MC:"));
  lcd.print(grainMC);
  lcd.print(F("  "));
  lcd.print(F("EMC:"));
  lcd.print(mcEq);

  delay(20);


  //===================================================END LCD SUBROUTINE================================================================================
}

void printToMonitor(void) {
  //=====================================================SUBROUTINE TO PRINT TO SERIAL MONITOR===========================================================

  // Send date to serial monitor
  DateTime now = rtc.now();
  Serial.print(now.timestamp(DateTime::TIMESTAMP_DATE));
  Serial.print(F(" -- "));
  // Send time to serial monitor
  Serial.println(now.timestamp(DateTime::TIMESTAMP_TIME));


  Serial.println(grainType[i]);

  Serial.print(F("humidity pressure difference:  "));
  Serial.println(AHDifference);

  //Serial.print(F("Grain EMC:  "));
  //Serial.println(mcEq);

  if (blowerOn == 1) {
    Serial.println(F("blower ON"));
  } else {
    Serial.println(F("blower OFF"));
  }

  Serial.print(F("min ventilation time: "));
  Serial.println(minVentilationTime);

  Serial.print(F("max off time: "));
  Serial.println(maxOffTime);


  Serial.print(F("blower timer = "));
  Serial.println(millis() - blowerTimer);




  delay(50);
  //=======================================================END SERIAL MONITOR SUBROUTINE===============================================
}

void writeToSD(void) {
  //=======================================================SUBROUTINE TO WRITE DATA TO MICROSD CARD=====================================
  //open file on micro-sd card and write data to file
  // open the file. note that only one file can be open at a time,
  // so you have to close this one before opening another.
  myFile = SD.open("TempRH.txt", FILE_WRITE);  //tempRH.txt is the file name, FILE_WRITE tells the computer that this is a write operation

  // if the file opened okay, write to it:
  if (myFile) {
    Serial.print(F("Writing to TempRH.txt..."));

    DateTime now = rtc.now();
    Serial.print(F("Writing to grnhs.txt..."));
    //with the file open, write the date, time, temp, and humidity separated by commas
    myFile.print(now.timestamp(DateTime::TIMESTAMP_DATE));
    myFile.print(F(","));
    myFile.print(now.timestamp(DateTime::TIMESTAMP_TIME));

    myFile.print(F(","));
    myFile.print(newInletTemp);
    myFile.print(F(","));
    myFile.print(newInletHum);

    myFile.print(F(","));
    myFile.print(newOutletTemp);
    myFile.print(F(","));
    myFile.print(newOutletHum);

    myFile.print(F(","));
    myFile.println(blowerOn);

    // close the file:
    myFile.close();
    Serial.println(F("done."));
  } else {
    // if the file didn't open, print an error:
    Serial.println(F("error opening test.txt"));
  }
  delay(100);
  //=======================================================END MICRO SD CARD SUBROUTINE=======================================================
}


//==========================================================BEGIN SUBROUTINE FOR WATER VAPOR PRESSURE DIFFERENCE================================
//This subroutine is thanks to Markus Weimar; visit his website: https://www.markusweimar.de/en/
void humidityDifference() {
  inletSatP = 6.11 * exp((17.62 * ((newInletTemp - 32.0) * 5.0 / 9.0)) / (243.12 + ((newInletTemp - 32.0) * 5.0 / 9.0)));     //use the Magnus equation to get the inlet Saturation pressure in hPa
  outletSatP = 6.11 * exp((17.62 * ((newOutletTemp - 32.0) * 5.0 / 9.0)) / (243.12 + ((newOutletTemp - 32.0) * 5.0 / 9.0)));  //use the Magnus equation to get the outlet Saturation pressure in hPa
  inletP = (newInletHum / 100) * inletSatP;                                                                                   //take the ratio of the inlet RH to saturation to get the inlet vapor pressure
  outletP = (newOutletHum / 100) * outletSatP;                                                                                //take the ratio of the inlet RH to saturation to get the outlet vapor pressure
  AHDifference = outletP - inletP;                                                                                            // subtract the inlet from the outlet; a positive number indicates drying
}
//============================================================END SUBROUTINE FOR WATER VAPOR PRESSURE DIFFERENCE=================================


//=============================================================BEGIN SUBROUTINE TO CALCULATE GRAIN MC OSWIN EQUATION==================================================
void calculateEMCOswin() {
  //this is the modified Oswin Equation
  float constants[8][3] = { { 15.303, -0.10184, 3.0358 }, { 15.306, -0.084674, 2.9764 }, { 12.412, -0.060707, 2.9397 }, { 13.101, -0.052626, 2.9987 }, { 15.868, -0.10378, 3.0842 }, { 3.2945, -0.0143, 1.8641 }, { 4.4181, -0.011875, 1.7571 }, { 5.2003, -0.022685, 1.9856 } };
  //the first 5 are the ABC constants for the Modified Oswin Equation, and the last 3 are the Modified Halsey Equation constants
  //the Modified Oswin Equation covers the following grains: "Shelled Corn", "Cob Corn", "Oats","Durum Wheat", "Red Wheat"
  //the Modified Halsey Equatin covers the following grains:  "Sunflower", "Pinto Beans", "Black Beans"


  float a = constants[i][0];  //these are the three constants for whatever grain type is selected
  float b = constants[i][1];
  float c = constants[i][2];
  float h = newInletHum / 100;  //the humidity in the equation is expressed as a decimal proportion

  float denominator = pow(((1 / h) - 1), 1 / c);  //the denominator is ((1/h)-1)^(1/c)
  mcEq = (a + (b * ((newInletTemp - 32.0) * 5.0 / 9.0))) / denominator;
}
//=================================================================END SUBROUTINE TO CALCULATE GRAIN EMC=============================================

//=============================================================BEGIN SUBROUTINE TO CALCULATE GRAIN MC HALSEY EQUATION==================================================
void calculateEMCHalsey() {
  //this is the modified Halsey Equation
  float constants[8][3] = {
    { 15.303, -0.10184, 3.0358 },
    { 15.306, -0.084674, 2.9764 },
    { 12.412, -0.060707, 2.9397 },
    { 13.101, -0.052626, 2.9987 },
    { 15.868, -0.10378, 3.0842 },
    { 3.2945, -0.0143, 1.8641 },
    { 4.4181, -0.011875, 1.7571 },
    { 5.2003, -0.022685, 1.9856 },
  };
  //the first 5 are the ABC constants for the Modified Oswin Equation, and the last three are the ABC constants for the Modified Halsey Equation
  //the Modified Oswin Equation covers the following grains: "Shelled Corn", "Cob Corn", "Oats","Durum Wheat", "Red Wheat"
  //the Modified Halsey Equatin covers the following grains:  "Sunflower", "Pinto Beans", "Black Beans"

  float a = constants[i][0];  //these are the three constants for whatever grain type is selected
  float b = constants[i][1];
  float c = constants[i][2];
  float h = newInletHum / 100;  //the humidity in the equation is expressed as a decimal proportion

  double denominator = log(h);  //the Modified Halsey equation has the ln(rH) in the denominator. it's a double because that's what log() asks for

  float numerator = -exp(a + (b * ((newInletTemp - 32.0) * 5.0 / 9.0)));  //this is the numerator expression for the modified Halsey equation

  mcEq = pow((numerator / denominator), 1 / c);  //the MC is the Cth root of the numerator divided by the denominator
}
//=================================================================END SUBROUTINE TO CALCULATE GRAIN EMC=============================================

//==============================================================BEGIN LOGIC AND CONTROL SUBROUTINE===================================================

void logicAndControl() {
  if (grainMC >= 17.0) {           //this checks if the grain is still moist, and...
    minVentilationTime = 3600000;  //lengthens the ventilation time (1 hour) and...
    maxOffTime = 21600000;         //shortens the time (6 hours) the blower is off when it is turned off
    ahThreshold = -0.25;           //when the grain is still pretty wet this larger difference keeps the blower running longer
  } else if (grainMC < 17.0) {     //this checks if the grain is drier, and...
    minVentilationTime = 900000;   //shortens the ventilation time (to 15 minutes) and...
    maxOffTime = 43200000;         //lengthens the time the blower is off (to 12 hours)
    ahThreshold = 0.0;             // if the grain is dryer then allow the blower to turn off at the first hint of too humid conditions
  }

  if (blowerOn == 1) {                                      //if the blower is running
    if ((millis() - blowerTimer) > (minVentilationTime)) {  //and it has run for the minimum ventilation time
      if (AHDifference < ahThreshold) {                     //and the difference in partial pressures indicates wetting of the grain instead of drying
        digitalWrite(relayPin, LOW);                        //then turn off the blower
        blowerOn = 0;                                       //change the blower state variable to off (zero)
        blowerTimer = millis();                             //reset the state of on or off timer for the blower
      }
    }
  }
  if (blowerOn == 0) {  //if the blower is off
    if (((millis() - blowerTimer) > maxOffTime) | (mcEq + 0.5 < grainMC)) {
      digitalWrite(relayPin, HIGH);
      blowerOn = 1;
      blowerTimer = millis();
    }
  }
}
//====================================================================END LOGIC AND CONTROL SUBROUTINE================================================

// END OF PROGRAM
