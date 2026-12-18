#include <ModbusMaster.h>
#include <SoftwareSerial.h>

// Setup SoftwareSerial to communicate with the Teyleten RS485 module
// Nano Pin 2 -> RX (Connects to Converter rXD)
// Nano Pin 3 -> TX (Connects to Converter tXD)
SoftwareSerial RS485Serial(2, 3); 

ModbusMaster node;
const uint16_t SLAVE_ID_REGISTER = 0x0101; // Decimal 257 (XY-MD02 Configuration Address)
bool writeSuccess = false;

void setup() {
  Serial.begin(9600);
  RS485Serial.begin(9600); // XY-MD02 default baud rate is 9600

  Serial.println(F("--- XY-MD02 Slave ID Changer ---"));
  
  // 1. Initializing communications with default Slave ID 1
  node.begin(1, RS485Serial);
  delay(1000);

  Serial.println(F("Sending command to change Slave ID from 1 to 2..."));
  
  // Write 2 to register 0x0101 using Modbus Function Code 0x06 (Write Single Register)
  uint8_t result = node.writeSingleRegister(SLAVE_ID_REGISTER, 2);

  if (result == node.ku8MBSuccess) {
    Serial.println(F("✅ Success: Write command acknowledged by Slave 1!"));
    writeSuccess = true;
  } else {
    Serial.print(F("❌ Error: Command failed. Modbus Error Code: 0x"));
    Serial.println(result, HEX);
    Serial.println(F("Check your wiring, power supply, and verify if the sensor is still on ID 1."));
  }

  if (writeSuccess) {
    Serial.println(F("\n⚠️ CRITICAL STEP REQUIRED:"));
    Serial.println(F("The XY-MD02 will NOT use the new ID until it reboots."));
    Serial.println(F("👉 UNPLUG THE SENSOR POWER (V+) NOW, WAIT 3 SECONDS, AND PLUG IT BACK IN."));
    Serial.println(F("The script will wait 15 seconds for you to do this before checking..."));
    
    // Countdown timer in Serial Monitor
    for (int i = 15; i > 0; i--) {
      Serial.print(i); Serial.print(F("... "));
      delay(1000);
    }
    Serial.println(F("\n\n--- Verification Phase ---"));

    // 2. Reconfigure node to target the NEW Slave ID 2
    node.begin(2, RS485Serial);
    
    Serial.println(F("Attempting to read parameters from Slave ID 2..."));
    // Try to read 1 register from 0x0101 using Function Code 0x03
    uint8_t readResult = node.readHoldingRegisters(SLAVE_ID_REGISTER, 1);

    if (readResult == node.ku8MBSuccess) {
      uint16_t confirmedID = node.getResponseBuffer(0);
      Serial.print(F("🎉 SUCCESS! Confirmed response from Slave ID: "));
      Serial.println(confirmedID);
    } else {
      Serial.print(F("🛑 Verification failed. No response on ID 2. Error Code: 0x"));
      Serial.println(readResult, HEX);
      Serial.println(F("Did you power-cycle the sensor? Trying a fallback read on original ID 1..."));
      
      // Fallback check: see if it's still stuck on ID 1
      node.begin(1, RS485Serial);
      if (node.readHoldingRegisters(SLAVE_ID_REGISTER, 1) == node.ku8MBSuccess) {
         Serial.println(F("⚠️ The sensor is still responding on Slave ID 1. The ID did not change."));
      }
    }
  }
}

void loop() {
  // Temporary sketch: actions only execute once in setup()
}