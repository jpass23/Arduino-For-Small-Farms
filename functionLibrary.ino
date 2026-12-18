#include <ModbusMaster.h>    //library for XY-MD02 sensor
#include <SoftwareSerial.h>  //library for XY-MD02 sensor
#include <Wire.h>                           //needed for lcd
#include <hd44780.h>                        //lcd library
#include <hd44780ioClass/hd44780_I2Cexp.h>  // I2C expander i/o class header for library
#include <RTClib.h>  //includes the library for using the DS3231 Time module
#include <SPI.h>            //library for Serial Peripheral Interface communication
#include <SD.h>             //library for microSD card

int i = 0;

//==========================================================DATA STRUCTURES=======================================================================
struct Sensor {
  ModbusMaster module;
  uint8_t slaveID;
  float temperature;
  float humidity;
};

//==========================================================END DATA STRUCTURES=======================================================================

//========================================================== BEGIN SUBRUTINES ======================================

void setupLCD(hd44780_I2Cexp &lcd) {
  lcd.begin(20, 4);
  lcd.init();  // Initialize the lcd object, clear it, turn on the backlight, set the cursor (?)
  lcd.clear();
  lcd.backlight();
  lcd.setCursor(0, 0);
}


void readSensors(Sensor &sensor, SoftwareSerial port) {
  uint8_t result;
  float incomingTemp;
  float incomingHum;

  sensor.module.begin(sensor.slaveID, port);  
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
//NOTE: THIS FUNCTION REQUIRES THE EXISTANCE OF A GLOBAL VARIABLE i INITIALIZED TO 0 AT THE TOP OF THE PROGRAM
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

void readPotentiometers(float &target, float &target2, float &delta, int targetTempPotPin, int deltaTempPotPin) {
  int rawTarget = analogRead(targetTempPotPin);
  int rawDelta = analogRead(deltaTempPotPin);
  target = map(rawTarget, 0, 1023, 60.0, 80.0);
  delta = map(rawDelta, 0, 1023, 5.0, 20.0);
  target2 = target + delta;  
}

void displayLCD(hd44780_I2Cexp &lcd, Sensor &greenhouseSensor, Sensor &ambientSensor, int insolation, float grnhouseTargetTemp1, float grnhouseTempDelta) {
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

void writeToSD(char* fileName, Sensor greenhouseSensor, Sensor ambientSensor, int stateOfSides, RTC_DS3231 rtc) {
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