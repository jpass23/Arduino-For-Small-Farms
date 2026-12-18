# Arduino For Small Farms

This material is based upon work supported by the National Institute of Food and Agriculture, U.S. Department of Agriculture, through the Northeast Sustainable Agriculture Research and Education program under subaward number SARE ONE-24-466 , Arduino For Small Farms.
Any opinions, findings, conclusions, or recommendations expressed in this publication are those of the author(s) and should not be construed to represent any official USDA or U.S. Government determination or policy.

## The two projects contained in this repository are outlined below: 
### 1. The Grainbrain (`GrainBrain.ino`):   

The Grainbrain helps the farm dry grain by monitoring the airflow into and out of the plenum dryer and automatically turning on and off the blower to maximize drying the grain and minimize electricity use.  The Grainbrain uses a micro-controller (Arduino Nano Every), two temperature/humidity sensors, and computer code.  It also has a data logger feature that logs the activity of the blower and the inlet and outlet airstreams.  And, it has an input knob that allows the farmer to select the type of grain being dried, and to periodically input the moisture content (MC) of the grain as tested by the farmer during the drying process.  The Grainbrain can be configured to control additional blowers if multiple bins of the same grain are being dried.  The farmer can use the open-source feature of the computer code to adjust the various parameters of the program for custom drying projects.

### 2.The Resident (`Resident.ino`):

The Resident runs on an Arduino Nano Every and uses the following:

**INPUTS:**
* time and date
* indoor temperature/humidity
* outdoor (ambient) temperature/humidity
* light level
* soil moisture
* 2 potentiometers so the target temperature and temperature difference (hysteresis) can be easily set in the greenhouse

 **OUTPUTS:**
* 120VAC relay for vent fan
* 120VAC relay for automatic louvre
* reversing 24 volt dc relays for raising and lowering greenhouse sides
* 24 volt dc relay for irrigation solenoid
* log of time, date, and any data
* display for current data

## Additional Files
In addition to `GrainBrain.ino` and `Resident.ino`, you will also need the one-time-use files `slaveIDchange.ino` and `DS3231_Serial_Easy.ino`. 

* `slaveIDchange.ino` to change the SlaveID number on one of the two temperature humidity sensors--from 1 to 2.
* `DS3231_Serial_Easy.ino` to initially set the date and time on your clock module 

## Other Notes
For both projects, the included `pitches.h` file must be included in the same folder as the respective `.ino` file for the code to compile. 

For a complete parts list for these two projects please visit Farmhack.org:

* [Grainbrain](https://farmhack.org/tools/grainbrain)

* [Resident](https://farmhack.org/tools/resident-greenhouse-monitor-and-control)

Both the Grainbrain and the Resident are modular projects.  One effective way to build them is to wire one peripheral (ie, sensors, clock module, data logger...) at a time and add the code function(s) for that peripheral so that both the electronics and the code can be run, de-bugged, and integrated into the sketch together, one module at a time.  This modular style makes debugging and troubleshooting much easier.  

We have also included `functionLibrary.ino`, a library of functions for arduinists who wish to build their own sketch up from the modular building blocks. Some are stand-alone and others call each other. Because of this, it is recommended that even if you only use a few, you import the entire library anyway. Please note that the functions are all void and return no new data. Instead, they are written to take parameters by reference and modify them inline.

___
*WARNING:  Please be careful with electricity.  Using long extension cords around greenhouses is a fire hazard.  Making electrical connections standing on wet ground is an electrocution risk.  Make sure extension cord junctions are wrapped in electrical tape and are inside metal or plastic cans to stay dry and safe and away from flammable material..  Check the connections and the wires for heat build up and replace them if they get hot.  Make sure the extension cords are grounded and properly sized for the load.  Make sure the breaker protecting the extension cords is working and adequately sized.  Do all work on wires with the power OFF.  If there is doubt, then get help.*
