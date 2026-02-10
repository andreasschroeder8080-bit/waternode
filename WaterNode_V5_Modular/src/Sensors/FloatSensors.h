#ifndef FLOAT_SENSORS_H
#define FLOAT_SENSORS_H

#include <Arduino.h>
#include "../Config/Types.h"
#include "../Config/Pins.h"
#include "../Config/Config.h"

class FloatSensors {
public:
    FloatSensors();
    
    // Initialization
    bool begin();
    
    // Update
    void update();
    
    // Status
    FloatState getLevel() const;
    FloatState getCurrentLevel() const { return currentState.currentLevel; }  // Alias
    FloatSensorData getState() const;  // Returns full sensor data
    
    // Level checks
    bool isLow() const;
    bool isEmpty() const;
    bool isFull() const;
    
    // Timing
    uint32_t getTimeSinceChange() const;
    
    // Utilities
    float getPercentage() const;
    void printStatus() const;
    
private:
    FloatSensorData currentState;
    uint32_t lastChangeTime;
};

#endif // FLOAT_SENSORS_H